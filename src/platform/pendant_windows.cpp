#include "platform/pendant_backend.h"
#include <windows.h>
#include <cfgmgr32.h>
#include <setupapi.h>
#include <devguid.h>
#include <ftd2xx.h>

namespace tpl::platform::device {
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
void* open_controller(const std::string& serial, std::string& error) {
    DWORD count = 0;
    FT_CreateDeviceInfoList(&count);
    void* handle = nullptr;
    if (FT_OpenEx(const_cast<char*>(serial.c_str()),FT_OPEN_BY_SERIAL_NUMBER,&handle) == FT_OK) return handle;
    error = "Controller busy or driver unavailable";
    return nullptr;
}
bool set_outputs(void* controller, unsigned char value) { return FT_SetBitMode(controller,value,0x20) == FT_OK; }
bool read_pins(void* controller, unsigned char& pins) { return FT_GetBitMode(controller,&pins) == FT_OK; }
void close_controller(void* controller) { FT_Close(controller); }
std::intptr_t open_gps(const std::string& port, std::string& error) {
    const HANDLE handle = CreateFileA(("\\\\.\\"+port).c_str(),GENERIC_READ|GENERIC_WRITE,0,nullptr,OPEN_EXISTING,0,nullptr);
    if (handle != INVALID_HANDLE_VALUE) {
        DCB config{};
        config.DCBlength = sizeof(config);
        COMMTIMEOUTS timeouts{MAXDWORD,0,0,0,0};
        const bool ok = GetCommState(handle,&config) != FALSE;
        config.BaudRate = 9600; config.ByteSize = 8; config.Parity = NOPARITY; config.StopBits = ONESTOPBIT;
        if (ok && SetCommState(handle,&config) && SetCommTimeouts(handle,&timeouts))
            return reinterpret_cast<std::intptr_t>(handle);
        CloseHandle(handle);
    }
    error = "GPS busy or driver unavailable";
    return -1;
}
int read_gps(std::intptr_t gps, char* buffer, int size) {
    DWORD count = 0;
    if (!ReadFile(reinterpret_cast<HANDLE>(gps),buffer,static_cast<DWORD>(size),&count,nullptr)) return -1;
    return static_cast<int>(count);
}
void close_gps(std::intptr_t gps) { CloseHandle(reinterpret_cast<HANDLE>(gps)); }
}
