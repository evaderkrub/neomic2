#include "platform/playback.h"
#include "platform/platform.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <limits>
#include <numbers>
#include <utility>

namespace tpl::platform {
void Playback::refresh(app::AppState& s) {
    auto& outputs = s.playback.outputs;
    outputs.clear();
    int count = 0;
    auto* ids = SDL_GetAudioPlaybackDevices(&count);
    for (int i = 0; i < count; ++i) {
        const char* name = SDL_GetAudioDeviceName(ids[i]);
        if (!name) continue;
        std::string label = name;
        for (int suffix = 2; std::ranges::any_of(outputs,[&](const auto& d){ return d.name == label; }); ++suffix)
            label = std::string(name) + " (" + std::to_string(suffix) + ")";
        outputs.push_back({ids[i],std::move(label)});
    }
    SDL_free(ids);
    if (stream && selected_id != SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK &&
        std::ranges::none_of(outputs,[&](const auto& d){ return d.id == selected_id; })) {
        stop(s);
        s.status = "Playback output disconnected";
    }
}

void Playback::stop(app::AppState& s) {
    if (stream) SDL_DestroyAudioStream(stream);
    stream = nullptr;
    s.playback.playing.clear();
    s.playback.routed_to.clear();
    drained_at = 0;
}

bool Playback::start(app::AppState& s, SDL_AudioDeviceID output, const SDL_AudioSpec& format,
                     const void* samples, int bytes, const std::string& title) {
    stream = SDL_OpenAudioDeviceStream(output,&format,nullptr,nullptr);
    volume = s.settings.playback_volume;
    if (!stream || !SDL_SetAudioStreamGain(stream,volume / 100.0f) ||
        !SDL_PutAudioStreamData(stream,samples,bytes) || !SDL_FlushAudioStream(stream) ||
        !SDL_ResumeAudioStreamDevice(stream)) {
        s.error = "Could not play through " + (s.settings.output_device.empty() ? "the system default output" : s.settings.output_device)
            + ". " + SDL_GetError();
        stop(s);
        return false;
    }
    selected_name = s.settings.output_device;
    selected_id = output;
    const char* route = SDL_GetAudioDeviceName(SDL_GetAudioStreamDevice(stream));
    s.playback.routed_to = route ? route : "System default";
    s.playback.playing = title;
    s.status = "Playing on " + s.playback.routed_to;
    return true;
}

void Playback::update(app::AppState& s, const std::filesystem::path& directory) {
    auto& player = s.playback;
    if (std::exchange(player.stop_requested,false) || (stream && s.settings.output_device != selected_name)) {
        stop(s);
        s.status = "Playback stopped";
    }
    const bool tone = std::exchange(player.test_requested,false);
    const auto file = std::exchange(s.capture.play_request,{});
    if (tone || !file.empty()) {
        stop(s);
        SDL_AudioDeviceID device = SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK;
        if (!s.settings.output_device.empty()) {
            const auto found = std::ranges::find(player.outputs,s.settings.output_device,&app::AppState::Playback::Output::name);
            if (found == player.outputs.end()) {
                s.error = "The selected playback output is unavailable. Choose a connected speaker in Audio output.";
                return;
            }
            device = found->id;
        }
        if (tone) {
            constexpr int rate = 48000;
            std::array<float,rate / 2> samples{};
            for (int i = 0; i < static_cast<int>(samples.size()); ++i) {
                const float ramp = std::min({1.0f,i / 480.0f,(static_cast<int>(samples.size()) - i) / 480.0f});
                samples[i] = 0.12f * ramp * std::sin(i * (2.0f * std::numbers::pi_v<float> * 440.0f / rate));
            }
            start(s,device,{SDL_AUDIO_F32,1,rate},samples.data(),sizeof(samples),"Test tone");
        } else {
            const auto path = path_to_utf8(directory / path_from_utf8(file));
            SDL_AudioSpec format{};
            Uint8* samples = nullptr;
            Uint32 bytes = 0;
            if (!SDL_LoadWAV(path.c_str(),&format,&samples,&bytes))
                s.error = "Could not read " + file + ". " + SDL_GetError();
            else if (!bytes || bytes > static_cast<Uint32>(std::numeric_limits<int>::max())) s.error = "The recording is empty or too large to play.";
            else start(s,device,format,samples,static_cast<int>(bytes),file);
            SDL_free(samples);
        }
    }
    if (!stream) return;
    if (volume != s.settings.playback_volume) {
        volume = s.settings.playback_volume;
        if (!SDL_SetAudioStreamGain(stream,volume / 100.0f)) s.error = SDL_GetError();
    }
    // Let the backend render its final buffered samples before closing the device.
    if (SDL_GetAudioStreamQueued(stream) == 0 && SDL_GetAudioStreamAvailable(stream) == 0) {
        const auto now = SDL_GetTicks();
        if (!drained_at) drained_at = now;
        if (now - drained_at >= 250) {
            stop(s);
            s.status = "Playback finished";
        }
    }
}
}
