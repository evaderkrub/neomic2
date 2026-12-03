#include "platform/pendant.h"
#include <cfgmgr32.h>
#include <setupapi.h>
#include <devguid.h>
#include <ftd2xx.h>
#include <algorithm>
#include <array>
#include <utility>

namespace tpl::platform {
namespace {
struct Interfaces { std::string serial, port, microphone; };
std::string device_id(DEVINST dev) {
    char id[MAX_DEVICE_ID_LEN]{};
    CM_Get_Device_IDA(dev,id,MAX_DEVICE_ID_LEN,0);
    return id;
}
struct Devices {
    HDEVINFO list;
    explicit Devices(const GUID* cls, const char* enumerator = nullptr)
        : list(SetupDiGetClassDevsA(cls,enumerator,nullptr,DIGCF_PRESENT | (cls ? 0 : DIGCF_ALLCLASSES))) {}
    ~Devices() { if (list != INVALID_HANDLE_VALUE) SetupDiDestroyDeviceInfoList(list); }
    template<class F> void each(F fn) {
        SP_DEVINFO_DATA data{sizeof(data), {}, 0, 0};
        for (DWORD i = 0; SetupDiEnumDeviceInfo(list,i,&data); ++i) fn(data);
    }
};
std::string utf8(const wchar_t* name) {
    const int size = WideCharToMultiByte(CP_UTF8,0,name,-1,nullptr,0,nullptr,nullptr);
    if (size < 1) return {};
    std::string result(size,'\0');
    WideCharToMultiByte(CP_UTF8,0,name,-1,result.data(),size,nullptr,nullptr);
    result.pop_back();
    return result;
}
Interfaces interfaces() {
    Interfaces found;
    DEVINST hub = 0;
    Devices usb(nullptr,"USB");
    usb.each([&](const SP_DEVINFO_DATA& dev) {
        const auto id = device_id(dev.DevInst);
        DEVINST parent{};
        if (!hub && id.starts_with("USB\\VID_093C&PID_0601\\") &&
            CM_Get_Parent(&parent,dev.DevInst,0) == CR_SUCCESS &&
            device_id(parent).starts_with("USB\\VID_0424&PID_2514\\")) {
            hub = parent;
            found.serial = id.substr(id.rfind('\\')+1);
        }
    });
    if (!hub) return found;
    Devices ports(&GUID_DEVCLASS_PORTS);
    ports.each([&](SP_DEVINFO_DATA& dev) {
        DEVINST parent{};
        auto id = device_id(dev.DevInst);
        if (!id.starts_with("USB\\VID_1546&PID_01A") || CM_Get_Parent(&parent,dev.DevInst,0) != CR_SUCCESS || parent != hub) return;
        auto key = SetupDiOpenDevRegKey(ports.list,&dev,DICS_FLAG_GLOBAL,0,DIREG_DEV,KEY_QUERY_VALUE);
        if (key == INVALID_HANDLE_VALUE) return;
        char value[64]{};
        DWORD size = sizeof(value);
        if (RegGetValueA(key,nullptr,"PortName",RRF_RT_REG_SZ,nullptr,value,&size) == ERROR_SUCCESS) found.port = value;
        RegCloseKey(key);
    });
    const GUID endpoints{0xc166523c,0xfe0c,0x4a94,{0xa5,0x86,0xf1,0xa8,0x0c,0xfb,0xbf,0x3e}};
    Devices audio(&endpoints);
    audio.each([&](SP_DEVINFO_DATA& dev) {
        if (device_id(dev.DevInst).find("MMDEVAPI\\{0.0.1.") == std::string::npos) return;
        DEVINST ancestor = dev.DevInst;
        bool codec = false;
        while (CM_Get_Parent(&ancestor,ancestor,0) == CR_SUCCESS) {
            if (device_id(ancestor).starts_with("USB\\VID_08BB&PID_2912")) codec = true;
            if (ancestor != hub) continue;
            wchar_t name[512]{};
            if (codec && SetupDiGetDeviceRegistryPropertyW(audio.list,&dev,SPDRP_FRIENDLYNAME,nullptr,
                reinterpret_cast<BYTE*>(name),sizeof(name),nullptr)) found.microphone = utf8(name);
            break;
        }
    });
    return found;
}
}
void Pendant::discover(app::Capture& c) {
    const auto found = interfaces();
    c.serial = found.serial;
    if (!controller && !found.serial.empty()) {
        // The PID is also used by ValueCAN. Open only the serial under the MIC hub.
        DWORD count = 0;
        FT_CreateDeviceInfoList(&count);
        if (FT_OpenEx(const_cast<char*>(found.serial.c_str()),FT_OPEN_BY_SERIAL_NUMBER,&controller) == FT_OK) {
            c.io = true;
            first_button = true;
            last_output = -1;
        } else { controller = nullptr; c.io_status = "Controller busy or driver unavailable"; }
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
    if (gps == INVALID_HANDLE_VALUE && !found.port.empty()) {
        gps = CreateFileA(("\\\\.\\"+found.port).c_str(),GENERIC_READ|GENERIC_WRITE,0,nullptr,OPEN_EXISTING,0,nullptr);
        if (gps != INVALID_HANDLE_VALUE) {
            DCB config{};
            config.DCBlength = sizeof(config);
            COMMTIMEOUTS timeouts{MAXDWORD,0,0,0,0};
            bool ok = GetCommState(gps,&config) != FALSE;
            config.BaudRate = 9600; config.ByteSize = 8; config.Parity = NOPARITY; config.StopBits = ONESTOPBIT;
            if (ok && SetCommState(gps,&config) && SetCommTimeouts(gps,&timeouts)) c.gps_port = found.port;
            else disconnect_gps(c);
        }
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
        FT_SetBitMode(controller,0x50,0x20);
        FT_Close(controller);
    }
    controller = nullptr;
    beep_end = 0;
    c.io = c.pressed = c.led = c.buzz = false;
    c.io_status = "Waiting for controller";
}
void Pendant::disconnect_gps(app::Capture& c) {
    if (gps != INVALID_HANDLE_VALUE) CloseHandle(gps);
    gps = INVALID_HANDLE_VALUE;
    c.gps_port.clear();
    c.nav = {};
    line.clear();
}
void Pendant::read_gps(app::Capture& c, Uint64 now) {
    if (gps == INVALID_HANDLE_VALUE) return;
    char buffer[4096];
    DWORD count = 0;
    if (!ReadFile(gps,buffer,sizeof(buffer),&count,nullptr)) { disconnect_gps(c); return; }
    const auto previous = c.nav.positions;
    for (DWORD i = 0; i < count; ++i) {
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
    if (now >= next_scan && (!controller || !stream || gps == INVALID_HANDLE_VALUE)) {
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
    if (desired != last_output && FT_SetBitMode(controller,static_cast<UCHAR>(desired),0x20) != FT_OK) {
        disconnect_io(c); return;
    }
    last_output = desired;
    UCHAR pins = 0;
    if (FT_GetBitMode(controller,&pins) != FT_OK) { disconnect_io(c); return; }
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
    if (FT_SetBitMode(controller,static_cast<UCHAR>(desired),0x20) != FT_OK) {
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

