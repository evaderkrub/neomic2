#pragma once
#include "app/state.h"
#include <SDL3/SDL.h>
#include <filesystem>

namespace tpl::platform {
class Playback {
public:
    void refresh(app::AppState& s);
    void update(app::AppState& s, const std::filesystem::path& directory);
    void stop(app::AppState& s);
private:
    bool start(app::AppState& s, SDL_AudioDeviceID output, const SDL_AudioSpec& format,
               const void* samples, int bytes, const std::string& title);
    SDL_AudioStream* stream = nullptr;
    SDL_AudioDeviceID selected_id = 0;
    std::string selected_name;
    int volume = -1;
    Uint64 drained_at = 0;
};
}
