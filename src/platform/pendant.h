#pragma once
#include "app/state.h"
#include <SDL3/SDL.h>
#include <filesystem>
#include <windows.h>

namespace tpl::platform {
class Pendant {
public:
    void update(app::AppState& state);
    void close(app::AppState& state);
private:
    void discover(app::Capture& c);
    void disconnect_audio(app::Capture& c);
    void disconnect_io(app::Capture& c);
    void disconnect_gps(app::Capture& c);
    void read_gps(app::Capture& c, Uint64 now);
    SDL_AudioStream* stream = nullptr;
    SDL_AudioDeviceID audio_device = 0;
    void* controller = nullptr;
    HANDLE gps = INVALID_HANDLE_VALUE;
    std::string line;
    Uint64 next_scan = 0, last_audio = 0, last_position = 0, beep_end = 0, lamp_end = 0;
    int last_output = -1;
    bool first_button = true;
};
bool store_annotation(app::Capture& c, const std::filesystem::path& directory, std::string& error);
bool show_recordings(const std::filesystem::path& directory, std::string& error);
}

