// Opt-in integration check for a physical GPS-equipped pendant.
#include "platform/pendant.h"
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <utility>

int main() {
    using namespace tpl;
    if (!SDL_Init(SDL_INIT_AUDIO)) { std::fprintf(stderr,"%s\n",SDL_GetError()); return 1; }
    app::AppState s;
    platform::Pendant device;
    auto& c = s.capture;
    const auto end = SDL_GetTicks()+12000;
    bool started = false, lamp = false, buzzer = false, initial_lamp = false;
    s.settings.seconds = 1;
    while (SDL_GetTicks() < end) {
        device.update(s);
        if (!started && c.audio && c.io && c.received > 1000 && c.nav.sentences) {
            c.record_request = c.lamp_request = c.beep_request = true;
            initial_lamp = c.led;
            started = true;
        }
        lamp |= started && c.led != initial_lamp;
        buzzer |= c.buzz;
        if (c.pending_save && lamp && buzzer) break;
        SDL_Delay(10);
    }
    const bool ready = c.audio && c.io && c.nav.sentences && c.pending_save &&
                       c.clip.size() == app::sample_rate && lamp && buzzer;
    std::printf("Pendant %s | %s | GPIO %s | button %s | GPS %s | NMEA %u | fix %d | satellites %d | audio frames %llu | clip %zu | lamp %d | buzzer %d\n",
        c.serial.c_str(),c.audio_status.c_str(),c.io_status.c_str(),c.pressed ? "down" : "up",c.gps_port.c_str(),
        c.nav.sentences,c.nav.fix,c.nav.used,static_cast<unsigned long long>(c.received),c.clip.size(),lamp,buzzer);
    bool disk_ok = false;
    if (ready) {
        const auto dir = std::filesystem::temp_directory_path()/"mic2-studio-hardware-check";
        std::string error;
        const auto expected = c.clip;
        if (platform::store_annotation(c,dir,error)) {
            const auto file = dir / c.saved_files.back().name;
            SDL_AudioSpec spec{};
            Uint8* bytes = nullptr;
            Uint32 size = 0;
            const auto filename = file.u8string();
            disk_ok = SDL_LoadWAV(reinterpret_cast<const char*>(filename.c_str()),&spec,&bytes,&size) &&
                spec.channels == 1 && spec.freq == app::sample_rate && spec.format == SDL_AUDIO_S16LE &&
                size == expected.size()*2 && std::memcmp(bytes,expected.data(),size)==0;
            SDL_free(bytes);
            std::error_code ec;
            std::filesystem::remove(file,ec);
        }
        std::printf("WAV file round-trip: %s %s\n",disk_ok ? "passed" : "failed",error.c_str());
    }
    device.close(s);
    SDL_Quit();
    return ready && disk_ok ? 0 : 1;
}

