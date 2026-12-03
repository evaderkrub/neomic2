// Opt-in integration check for a physical GPS-equipped pendant.
#include "platform/pendant.h"
#include <cstdio>
#include <filesystem>
#include <utility>

int main() {
    using namespace tpl;
    if (!SDL_Init(SDL_INIT_AUDIO)) { std::fprintf(stderr,"%s\n",SDL_GetError()); return 1; }
    app::AppState s;
    platform::Pendant device;
    auto& c = s.capture;
    const auto end = SDL_GetTicks()+12000;
    bool started = false, lamp = false, buzzer = false;
    s.settings.seconds = 1;
    while (SDL_GetTicks() < end) {
        device.update(s);
        if (!started && c.audio && c.io && c.received > 1000 && c.nav.sentences) {
            c.record_request = c.lamp_request = c.beep_request = true;
            started = true;
        }
        lamp |= c.led;
        buzzer |= c.buzz;
        if (c.pending_save && lamp && buzzer) break;
        SDL_Delay(10);
    }
    const bool ready = c.audio && c.io && c.nav.sentences && c.pending_save &&
                       c.clip.size() == app::sample_rate && lamp && buzzer;
    std::printf("Pendant %s | %s | GPIO %s | button %s | GPS %s | NMEA %u | fix %d | satellites %d | audio frames %llu | clip %zu | lamp %d | buzzer %d\n",
        c.serial.c_str(),c.audio_status.c_str(),c.io_status.c_str(),c.pressed ? "down" : "up",c.gps_port.c_str(),
        c.nav.sentences,c.nav.fix,c.nav.used,static_cast<unsigned long long>(c.received),c.clip.size(),lamp,buzzer);
    device.close(s);
    SDL_Quit();
    return ready ? 0 : 1;
}

