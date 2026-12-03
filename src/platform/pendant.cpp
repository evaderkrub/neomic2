#include "platform/pendant.h"
#include "platform/pendant_backend.h"
#include <algorithm>
#include <array>
#include <utility>

namespace tpl::platform {
void Pendant::discover(app::Capture& c) {
    const auto found = device::interfaces();
    if (!c.serial.empty() && found.serial != c.serial) {
        disconnect_audio(c);
        disconnect_io(c);
        disconnect_gps(c);
    }
    if (!stream && !found.audio_error.empty()) c.audio_status = found.audio_error;
    c.serial = found.serial;
    if (!controller && !found.serial.empty()) {
        // The PID is also used by ValueCAN. Open only the serial under the MIC hub.
        controller = device::open_controller(found.serial,c.io_status);
        if (controller) {
            c.io = true;
            first_button = true;
            last_output = -1;
        }
    }
    if (!controller && found.serial.empty()) c.io_status = "Waiting for USB";
    if (!stream && !found.microphone.empty()) {
        int count = 0, matches = 0;
        SDL_AudioDeviceID candidate = 0;
        auto ids = SDL_GetAudioRecordingDevices(&count);
        for (int i = 0; i < count; ++i) {
            const char* name = SDL_GetAudioDeviceName(ids[i]);
            if (name && found.microphone == name) { candidate = ids[i]; ++matches; }
        }
        SDL_free(ids);
        SDL_AudioSpec format{SDL_AUDIO_S16,1,app::sample_rate};
        if (matches == 1) stream = SDL_OpenAudioDeviceStream(candidate,&format,nullptr,nullptr);
        if (stream && SDL_ResumeAudioStreamDevice(stream)) {
            input_device = candidate;
            last_audio = SDL_GetTicks();
            c.audio = true;
            c.audio_status = found.microphone;
        } else {
            disconnect_audio(c);
            c.audio_status = matches == 1 ? SDL_GetError() : "Matching audio input unavailable or ambiguous";
        }
    }
    if (gps == -1 && !found.port.empty()) {
        gps = device::open_gps(found.port,c.gps_status);
        if (gps != -1) { c.gps_port = found.port; c.gps_status.clear(); }
    }
}
void Pendant::audio_removed(SDL_AudioDeviceID id, app::Capture& c) {
    if (id == input_device && stream) disconnect_audio(c);
}
void Pendant::disconnect_audio(app::Capture& c) {
    input_device = 0;
    if (stream) SDL_DestroyAudioStream(stream);
    stream = nullptr;
    c.audio = false;
    c.peak = c.rms = 0;
    c.audio_status = "Waiting for microphone";
    c.finish();
}
void Pendant::disconnect_io(app::Capture& c) {
    if (controller) {
        device::set_outputs(controller,0x50);
        device::close_controller(controller);
    }
    controller = nullptr;
    beep_end = 0;
    c.io = c.pressed = c.led = c.buzz = false;
    c.io_status = "Waiting for controller";
}
void Pendant::disconnect_gps(app::Capture& c) {
    if (gps != -1) device::close_gps(gps);
    gps = -1;
    c.gps_port.clear();
    c.gps_status = "Waiting for GPS";
    c.nav = {};
    line.clear();
}
void Pendant::read_gps(app::Capture& c, Uint64 now) {
    if (gps == -1) return;
    char buffer[4096];
    const int count = device::read_gps(gps,buffer,sizeof(buffer));
    if (count < 0) { disconnect_gps(c); return; }
    const auto previous = c.nav.positions;
    for (int i = 0; i < count; ++i) {
        char v = buffer[i];
        if (v == '$') line = "$";
        else if (v == '\n') { c.nav.receive(line); line.clear(); }
        else if (!line.empty() && line.size() < 256) line += v;
        else line.clear();
    }
    if (c.nav.positions != previous) last_position = now;
    if (now - last_position > 3500) c.nav.fix = false;
}
void Pendant::update(app::AppState& s) {
    auto& c = s.capture;
    const Uint64 now = SDL_GetTicks();
    if (now >= next_scan && (!controller || !stream || gps == -1)) {
        discover(c);
        next_scan = now + 3000;
    }
    read_gps(c,now);
    if (stream) {
        std::array<int16_t,4096> buffer;
        int bytes = 0;
        do {
            bytes = SDL_GetAudioStreamData(stream,buffer.data(),sizeof(buffer));
            if (bytes > 0) {
                c.ingest({buffer.data(),static_cast<size_t>(bytes)/2});
                last_audio = now;
            }
        } while (bytes == sizeof(buffer));
        if (bytes < 0 || (now >= last_audio && now - last_audio > 2500)) disconnect_audio(c);
    }
    if (std::exchange(c.record_request,false)) c.begin(s.settings.seconds,"Studio",s.settings.recording_format);
    if (!controller) return;
    if (std::exchange(c.lamp_request,false)) { lamp_test_level = !c.nav.fix; lamp_end = now+1200; }
    if (std::exchange(c.beep_request,false)) beep_end = now+120;
    // CBUS0 and CBUS2 are outputs. CBUS1 remains an input in every write.
    const auto output = [&]() { return 0x50 | ((now < lamp_end ? lamp_test_level : c.nav.fix) ? 4 : 0) | (now < beep_end ? 1 : 0); };
    const int desired = output();
    if (desired != last_output && !device::set_outputs(controller,static_cast<unsigned char>(desired))) {
        disconnect_io(c); return;
    }
    last_output = desired;
    unsigned char pins = 0;
    if (!device::read_pins(controller,pins)) { disconnect_io(c); return; }
    c.led = (pins & 4) != 0;
    c.buzz = (pins & 1) != 0;
    const bool down = (pins & 2) != 0;
    if (first_button) { c.pressed = down; first_button = false; }
    c.button(down,s.settings.seconds,s.settings.recording_format);
    c.io_status = down ? "Pressed" : "Ready";
}
void Pendant::annotation_saved(app::Capture& c) {
    if (!controller || last_output < 0) return;
    const int desired = last_output | 1;
    if (!device::set_outputs(controller,static_cast<unsigned char>(desired))) {
        disconnect_io(c);
        return;
    }
    last_output = desired;
    beep_end = SDL_GetTicks() + 120;
}
void Pendant::close(app::AppState& s) {
    // A take saved by closing the window still gets its whole confirmation pulse.
    const auto now = SDL_GetTicks();
    if (controller && beep_end > now) SDL_Delay(static_cast<Uint32>(beep_end-now));
    disconnect_audio(s.capture);
    disconnect_io(s.capture);
    disconnect_gps(s.capture);
}
}

