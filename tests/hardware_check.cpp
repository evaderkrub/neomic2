// Opt-in integration check for a physical pendant (GPS required by default).
#include "platform/pendant.h"
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <algorithm>
#include <utility>

int main(int argc, char** argv) {
    using namespace tpl;
    const bool require_gps = !(argc == 2 && std::strcmp(argv[1],"--no-gps") == 0);
    if (argc > 1 && require_gps) {
        std::fprintf(stderr,"Usage: hardware_check [--no-gps]\n");
        return 2;
    }
    if (!SDL_Init(SDL_INIT_AUDIO)) { std::fprintf(stderr,"%s\n",SDL_GetError()); return 1; }
    app::AppState s;
    platform::Pendant device;
    auto& c = s.capture;
    const auto end = SDL_GetTicks()+12000;
    bool started = false, lamp = false, early_beep = false, initial_lamp = false;
    s.settings.seconds = 1;
    while (SDL_GetTicks() < end) {
        device.update(s);
        if (!started && c.audio && c.io && c.received > 1000 && (!require_gps || c.nav.sentences)) {
            c.record_request = c.lamp_request = true;
            initial_lamp = c.led;
            started = true;
        }
        lamp |= started && c.led != initial_lamp;
        early_beep |= c.buzz;
        if (c.pending_save && lamp) break;
        SDL_Delay(10);
    }
    const bool ready = c.audio && c.io && (!require_gps || c.nav.sentences) && c.pending_save &&
                       c.clip.size() == app::sample_rate && lamp && !early_beep;
    std::printf("Pendant %s | %s | GPIO %s | button %s | GPS %s | NMEA %u | fix %d | satellites %d | audio frames %llu | clip %zu | lamp %d | early beep %d\n",
        c.serial.c_str(),c.audio_status.c_str(),c.io_status.c_str(),c.pressed ? "down" : "up",c.gps_port.c_str(),
        c.nav.sentences,c.nav.fix,c.nav.used,static_cast<unsigned long long>(c.received),c.clip.size(),lamp,early_beep);
    if (!require_gps) std::printf("GPS requirement explicitly skipped (--no-gps)\n");
    if (c.gps_port.empty()) std::printf("GPS status: %s\n",c.gps_status.c_str());
    bool disk_ok = false, heard_pulse = false, pulse_ended = false;
    if (ready) {
        const auto dir = std::filesystem::temp_directory_path()/"mic2-studio-hardware-check";
        std::string error;
        const auto expected = c.clip;
        auto compressed_take = c;
        if (platform::store_annotation(c,dir,error)) {
            device.annotation_saved(c);
            const auto deadline = SDL_GetTicks() + 500;
            while (SDL_GetTicks() < deadline && !pulse_ended) {
                device.update(s);
                heard_pulse |= c.io && c.buzz;
                pulse_ended = heard_pulse && c.io && !c.buzz;
                SDL_Delay(5);
            }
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
        std::printf("Completion buzzer pin: on %d, returned off %d\n",heard_pulse,pulse_ended);
        for (const auto format : {app::RecordingFormat::Mp3,app::RecordingFormat::Ogg}) {
            compressed_take.clip = expected;
            compressed_take.clip_format = format;
            bool ok = platform::store_annotation(compressed_take,dir,error);
            if (ok) {
                const auto path = dir / compressed_take.saved_files.back().name;
                SDL_AudioSpec spec{};
                std::vector<int16_t> decoded;
                ok = platform::read_recording(path,spec,decoded,error) && spec.channels == 1 &&
                     spec.freq == app::sample_rate && decoded.size() == expected.size();
                if (std::ranges::any_of(expected,[](auto v){ return v > 100 || v < -100; }))
                    ok = ok && std::ranges::any_of(decoded,[](auto v){ return v != 0; });
                std::error_code ec;
                std::filesystem::remove(path,ec);
            }
            std::printf("%s microphone round-trip: %s %s\n",app::format_choice(format).label,ok ? "passed" : "failed",error.c_str());
            disk_ok = disk_ok && ok;
        }
    }
    device.close(s);
    SDL_Quit();
    return ready && disk_ok && pulse_ended ? 0 : 1;
}

