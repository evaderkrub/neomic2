#include "platform/pendant.h"
#include "platform/platform.h"
#ifdef _WIN32
#include <windows.h>
#include <shellapi.h>
#include <io.h>
#include <share.h>
#else
#include <unistd.h>
#endif
#include <chrono>
#include <cstdio>
#include <sndfile.h>
#include <fcntl.h>
#include <sys/stat.h>
#include <ctime>
#include <cerrno>
#include <memory>
#include <limits>
#include <algorithm>
#include <cstring>

namespace tpl::platform {
namespace {
using SoundFile = std::unique_ptr<SNDFILE,decltype(&sf_close)>;
SNDFILE* open_sound(const std::filesystem::path& path, SF_INFO& info) {
#ifdef _WIN32
    return sf_wchar_open(path.c_str(),SFM_READ,&info);
#else
    return sf_open(path.c_str(),SFM_READ,&info);
#endif
}
int reserve_draft(const std::filesystem::path& path, int& fd) {
#ifdef _WIN32
    return _wsopen_s(&fd,path.c_str(),_O_CREAT | _O_EXCL | _O_BINARY | _O_RDWR,
                    _SH_DENYRW,_S_IREAD | _S_IWRITE);
#else
    fd = open(path.c_str(),O_CREAT | O_EXCL | O_RDWR | O_CLOEXEC,0600);
    return fd < 0 ? errno : 0;
#endif
}
bool close_draft(int fd) {
#ifdef _WIN32
    return _close(fd) == 0;
#else
    return close(fd) == 0;
#endif
}
// Return EEXIST on collisions without replacing another process's recording.
int publish_draft(const std::filesystem::path& draft, const std::filesystem::path& path) {
#ifdef _WIN32
    if (MoveFileW(draft.c_str(),path.c_str())) return 0;
    const auto cause = GetLastError();
    return cause == ERROR_ALREADY_EXISTS || cause == ERROR_FILE_EXISTS ? EEXIST : EIO;
#elif defined(__APPLE__)
    return renamex_np(draft.c_str(),path.c_str(),RENAME_EXCL) == 0 ? 0 : errno;
#else
    return renameat2(AT_FDCWD,draft.c_str(),AT_FDCWD,path.c_str(),RENAME_NOREPLACE) == 0 ? 0 : errno;
#endif
}

bool read_annotation(const std::filesystem::directory_entry& entry, app::Capture::Annotation& take) {
    SF_INFO info{};
    SoundFile file(open_sound(entry.path(),info),sf_close);
    if (!file || info.samplerate <= 0 || info.frames <= 0) return false;
    take.seconds = static_cast<float>(info.frames) / static_cast<float>(info.samplerate);
    if (const char* note = sf_get_string(file.get(),SF_STR_COMMENT))
        app::read_annotation_comment(note,take);
    return true;
}

bool encode_annotation(int fd, const app::Capture& c, std::string& error) {
    SF_INFO info{};
    info.channels = 1;
    info.samplerate = app::sample_rate;
    switch (c.clip_format) {
    case app::RecordingFormat::Wav: info.format = SF_FORMAT_WAV | SF_FORMAT_PCM_16; break;
    case app::RecordingFormat::Mp3: info.format = SF_FORMAT_MPEG | SF_FORMAT_MPEG_LAYER_III; break;
    case app::RecordingFormat::Ogg: info.format = SF_FORMAT_OGG | SF_FORMAT_VORBIS; break;
    }
    SoundFile file(sf_open_fd(fd,SFM_WRITE,&info,SF_FALSE),sf_close);
    if (!file) { error = sf_strerror(nullptr); return false; }
    const auto frames = static_cast<sf_count_t>(c.clip.size());
    if (sf_set_string(file.get(),SF_STR_COMMENT,app::annotation_comment(c).c_str()) != SF_ERR_NO_ERROR ||
        sf_writef_short(file.get(),c.clip.data(),frames) != frames || sf_error(file.get()) != SF_ERR_NO_ERROR) {
        error = sf_strerror(file.get());
        return false;
    }
    const int result = sf_close(file.release());
    if (result != SF_ERR_NO_ERROR) { error = sf_error_number(result); return false; }
    return true;
}
}

bool read_recording(const std::filesystem::path& path, SDL_AudioSpec& format,
                    std::vector<int16_t>& samples, std::string& error) {
    SF_INFO info{};
    SoundFile file(open_sound(path,info),sf_close);
    if (!file) { error = sf_strerror(nullptr); return false; }
    constexpr int max_samples = 64 * 1024 * 1024;
    if (info.frames <= 0 || info.channels < 1 || info.channels > 8 || info.samplerate <= 0 ||
        info.frames > max_samples / info.channels) {
        error = "Invalid or oversized recording.";
        return false;
    }
    samples.resize(static_cast<size_t>(info.frames) * info.channels);
    const auto frames = sf_readf_short(file.get(),samples.data(),info.frames);
    if (frames <= 0 || sf_error(file.get()) != SF_ERR_NO_ERROR) {
        error = "Could not decode audio. " + std::string(sf_strerror(file.get()));
        return false;
    }
    samples.resize(static_cast<size_t>(frames) * info.channels);
    format = {SDL_AUDIO_S16,info.channels,info.samplerate};
    return true;
}

void load_annotations(app::Capture& c, const std::filesystem::path& directory) {
    std::error_code ec;
    std::vector<app::Capture::Annotation> takes;
    for (std::filesystem::directory_iterator it(directory,ec),end; !ec && it != end; it.increment(ec)) {
        const auto filename = it->path().filename().u8string();
        if (!filename.starts_with(u8"MIC2_")) continue;
        const auto ext = it->path().extension();
        if (std::ranges::none_of(app::recording_formats,[&](const auto& f){ return ext == f.extension; })) continue;
        app::Capture::Annotation take{std::string(filename.begin(),filename.end()),"Unknown",0,{}};
        if (it->is_regular_file(ec) && read_annotation(*it,take)) takes.push_back(std::move(take));
    }
    std::ranges::sort(takes,{},&app::Capture::Annotation::name);
    c.saved_files = std::move(takes);
}

bool store_annotation(app::Capture& c, const std::filesystem::path& directory, std::string& error) {
    std::error_code ec;
    std::filesystem::create_directories(directory,ec);
    if (ec) { error = "Could not create the recordings folder. " + ec.message(); return false; }
    const auto now = std::chrono::system_clock::now();
    const auto stamp = std::chrono::system_clock::to_time_t(now);
    std::tm local{};
#ifdef _WIN32
    localtime_s(&local,&stamp);
#else
    localtime_r(&stamp,&local);
#endif
    const auto ms = std::chrono::duration_cast<std::chrono::milliseconds>(now.time_since_epoch()).count() % 1000;
    char filename[96]{};
    std::snprintf(filename,sizeof(filename),"MIC2_%04d%02d%02d_%02d%02d%02d_%03d",
        local.tm_year+1900,local.tm_mon+1,local.tm_mday,local.tm_hour,local.tm_min,local.tm_sec,static_cast<int>(ms));
    const auto& format = app::format_choice(c.clip_format);
    // Separate processes can finish in the same millisecond. Reserve the draft exclusively,
    // then publish it with a non-replacing rename after every sample has been written.
    for (int i = 0; i < 1000; ++i) {
        const auto name = std::string(filename) + (i ? "_" + std::to_string(i) : "") + format.extension;
        const auto path = directory / name;
        auto draft = path;
        draft += ".part";
        int fd = -1;
        const auto opened = reserve_draft(draft,fd);
        if (opened == EEXIST) continue;
        if (opened != 0) break;
        std::string detail;
        const bool encoded = encode_annotation(fd,c,detail);
        const bool closed = close_draft(fd);
        if (!encoded || !closed) {
            std::filesystem::remove(draft,ec);
            error = std::string("Could not finish the ") + format.label + " file. " + detail;
            return false;
        }
        const int cause = publish_draft(draft,path);
        if (cause == 0) {
            c.saved_files.push_back({name,c.trigger,static_cast<float>(c.clip.size()) / app::sample_rate,
                c.clip_nav.fix ? app::google_maps_url(c.clip_nav.latitude,c.clip_nav.longitude) : ""});
            c.pending_save = false;
            c.target = 0;
            c.clip.clear();
            return true;
        }
        std::filesystem::remove(draft,ec);
        if (cause != EEXIST) break;
    }
    error = "Could not save the recording. Check available space and write access, then retry.";
    return false;
}
bool show_recordings(const std::filesystem::path& directory, std::string& error) {
    std::error_code ec;
    std::filesystem::create_directories(directory,ec);
    if (ec) { error = "Could not create the recordings folder. " + ec.message(); return false; }
#ifdef _WIN32
    if (reinterpret_cast<INT_PTR>(ShellExecuteW(nullptr,L"open",directory.c_str(),nullptr,nullptr,SW_SHOWNORMAL)) > 32) return true;
#else
    const auto path = std::filesystem::absolute(directory,ec);
    if (ec) { error = ec.message(); return false; }
    std::string uri = "file://";
    constexpr char hex[] = "0123456789ABCDEF";
    for (unsigned char ch : path.native()) {
        if ((ch >= 'a' && ch <= 'z') || (ch >= 'A' && ch <= 'Z') ||
            (ch >= '0' && ch <= '9') || ch == '/' || ch == '-' || ch == '_' || ch == '.' || ch == '~') uri += ch;
        else { uri += '%'; uri += hex[ch >> 4]; uri += hex[ch & 15]; }
    }
    if (SDL_OpenURL(uri.c_str())) return true;
#endif
    error = "Could not open the recordings folder.";
    return false;
}
}

