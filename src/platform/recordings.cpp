#include "platform/pendant.h"
#include "platform/platform.h"
#include <shellapi.h>
#include <chrono>
#include <cstdio>
#include <sndfile.h>
#include <fcntl.h>
#include <io.h>
#include <share.h>
#include <sys/stat.h>
#include <memory>
#include <limits>
#include <algorithm>
#include <cstring>

namespace tpl::platform {
namespace {
using SoundFile = std::unique_ptr<SNDFILE,decltype(&sf_close)>;

bool read_annotation(const std::filesystem::directory_entry& entry, app::Capture::Annotation& take) {
    SF_INFO info{};
    SoundFile file(sf_wchar_open(entry.path().c_str(),SFM_READ,&info),sf_close);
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
    SoundFile file(sf_wchar_open(path.c_str(),SFM_READ,&info),sf_close);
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
    SYSTEMTIME time{};
    GetLocalTime(&time);
    char filename[96]{};
    std::snprintf(filename,sizeof(filename),"MIC2_%04u%02u%02u_%02u%02u%02u_%03u",
        time.wYear,time.wMonth,time.wDay,time.wHour,time.wMinute,time.wSecond,time.wMilliseconds);
    const auto& format = app::format_choice(c.clip_format);
    // Separate processes can finish in the same millisecond. Reserve the draft exclusively,
    // then publish it with a non-replacing rename after every sample has been written.
    for (int i = 0; i < 1000; ++i) {
        const auto name = std::string(filename) + (i ? "_" + std::to_string(i) : "") + format.extension;
        const auto path = directory / name;
        auto draft = path;
        draft += ".part";
        int fd = -1;
        const auto opened = _wsopen_s(&fd,draft.c_str(),_O_CREAT | _O_EXCL | _O_BINARY | _O_RDWR,
                                      _SH_DENYRW,_S_IREAD | _S_IWRITE);
        if (opened == EEXIST) continue;
        if (opened != 0) break;
        std::string detail;
        const bool encoded = encode_annotation(fd,c,detail);
        const bool closed = _close(fd) == 0;
        if (!encoded || !closed) {
            DeleteFileW(draft.c_str());
            error = std::string("Could not finish the ") + format.label + " file. " + detail;
            return false;
        }
        if (MoveFileW(draft.c_str(),path.c_str())) {
            c.saved_files.push_back({name,c.trigger,static_cast<float>(c.clip.size()) / app::sample_rate,
                c.clip_nav.fix ? app::google_maps_url(c.clip_nav.latitude,c.clip_nav.longitude) : ""});
            c.pending_save = false;
            c.target = 0;
            c.clip.clear();
            return true;
        }
        const auto cause = GetLastError();
        DeleteFileW(draft.c_str());
        if (cause != ERROR_ALREADY_EXISTS && cause != ERROR_FILE_EXISTS) break;
    }
    error = "Could not save the recording. Check available space and write access, then retry.";
    return false;
}
bool show_recordings(const std::filesystem::path& directory, std::string& error) {
    std::error_code ec;
    std::filesystem::create_directories(directory,ec);
    if (!ec && reinterpret_cast<INT_PTR>(ShellExecuteW(nullptr,L"open",directory.c_str(),nullptr,nullptr,SW_SHOWNORMAL)) > 32) return true;
    error = "Could not open the recordings folder.";
    return false;
}
}

