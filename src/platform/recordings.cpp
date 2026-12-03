#include "platform/pendant.h"
#include "platform/platform.h"
#include <shellapi.h>
#include <chrono>
#include <cstdio>
#include <fstream>
#include <algorithm>
#include <cstring>

namespace tpl::platform {
namespace {
bool read_annotation(const std::filesystem::directory_entry& entry, app::Capture::Annotation& take) {
    // Read RIFF headers and the short comment only. Audio stays on disk until Play.
    std::ifstream file(entry.path(), std::ios::binary | std::ios::ate);
    const auto length = file.tellg();
    file.seekg(0);
    char header[12];
    if (!file.read(header,12) || std::memcmp(header,"RIFF",4) || std::memcmp(header+8,"WAVE",4)) return false;
    uint32_t byte_rate = 0, audio_size = 0;
    char tag[4];
    uint32_t size = 0;
    while (file.read(tag,4) && file.read(reinterpret_cast<char*>(&size),4)) {
        const auto start = file.tellg();
        if (size > length - start) return false;
        if (!std::memcmp(tag,"fmt ",4) && size >= 16) {
            file.seekg(8,std::ios::cur);
            file.read(reinterpret_cast<char*>(&byte_rate),4);
        } else if (!std::memcmp(tag,"LIST",4) && size >= 12 && size <= 1024) {
            std::string info(size,'\0');
            file.read(info.data(),size);
            if (info.starts_with("INFOICMT")) {
                const auto divider = info.find(" | ",12);
                if (divider != info.npos) {
                    take.source = info.substr(12,divider-12);
                    take.fix = info.compare(divider+3,4,"GPS ") == 0;
                }
            }
        } else if (!std::memcmp(tag,"data",4)) audio_size = size;
        file.seekg(start + static_cast<std::streamoff>(size) + static_cast<std::streamoff>(size & 1));
    }
    if (!audio_size || !byte_rate) return false;
    take.seconds = static_cast<float>(audio_size) / byte_rate;
    return true;
}
}

void load_annotations(app::Capture& c, const std::filesystem::path& directory) {
    std::error_code ec;
    std::vector<app::Capture::Annotation> takes;
    for (std::filesystem::directory_iterator it(directory,ec),end; !ec && it != end; it.increment(ec)) {
        const auto filename = it->path().filename().u8string();
        if (!filename.starts_with(u8"MIC2_") || !filename.ends_with(u8".wav")) continue;
        app::Capture::Annotation take{std::string(filename.begin(),filename.end()),"Unknown",0,false};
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
    const auto content = app::encode_wav(c);
    // Separate processes can finish in the same millisecond. Reserve the draft exclusively,
    // then publish it with a non-replacing rename after every sample has been written.
    for (int i = 0; i < 1000; ++i) {
        const auto name = std::string(filename) + (i ? "_" + std::to_string(i) : "") + ".wav";
        const auto path = directory / name;
        auto draft = path;
        draft += ".part";
        HANDLE file = CreateFileW(draft.c_str(),GENERIC_WRITE,0,nullptr,CREATE_NEW,FILE_ATTRIBUTE_NORMAL,nullptr);
        if (file == INVALID_HANDLE_VALUE) {
            if (GetLastError() == ERROR_FILE_EXISTS) continue;
            break;
        }
        DWORD written = 0;
        const bool ok = WriteFile(file,content.data(),static_cast<DWORD>(content.size()),&written,nullptr) && written == content.size();
        const bool closed = CloseHandle(file) != FALSE;
        if (ok && closed && MoveFileW(draft.c_str(),path.c_str())) {
            c.saved_files.push_back({name,c.trigger,static_cast<float>(c.clip.size()) / app::sample_rate,c.clip_nav.fix});
            c.pending_save = false;
            c.target = 0;
            c.clip.clear();
            return true;
        }
        const auto cause = GetLastError();
        DeleteFileW(draft.c_str());
        if (!ok || !closed || (cause != ERROR_ALREADY_EXISTS && cause != ERROR_FILE_EXISTS)) break;
    }
    error = "Could not save the WAV. Check available space and write access, then retry.";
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

