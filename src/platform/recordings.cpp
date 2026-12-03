#include "platform/pendant.h"
#include <shellapi.h>
#include <chrono>
#include <cstdio>
#include <fstream>

namespace tpl::platform {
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

