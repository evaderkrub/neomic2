#include "platform/pendant_backend.h"
#include "platform/macos_audio.h"
#include <CoreAudio/CoreAudio.h>
#include <CoreFoundation/CoreFoundation.h>
#include <IOKit/IOKitLib.h>
#include <vector>

namespace tpl::platform::device {
namespace {
std::string utf8(CFStringRef value) {
    if (!value) return {};
    const auto size = CFStringGetMaximumSizeForEncoding(CFStringGetLength(value), kCFStringEncodingUTF8) + 1;
    std::vector<char> bytes(static_cast<size_t>(size));
    return CFStringGetCString(value, bytes.data(), size, kCFStringEncodingUTF8) ? bytes.data() : "";
}
std::string text_property(io_registry_entry_t entry, CFStringRef key) {
    auto value = IORegistryEntryCreateCFProperty(entry, key, kCFAllocatorDefault, 0);
    std::string result;
    if (value && CFGetTypeID(value) == CFStringGetTypeID()) result = utf8(static_cast<CFStringRef>(value));
    if (value) CFRelease(value);
    return result;
}
int number_property(io_registry_entry_t entry, CFStringRef key) {
    auto value = IORegistryEntryCreateCFProperty(entry, key, kCFAllocatorDefault, 0);
    int result = 0;
    if (value && CFGetTypeID(value) == CFNumberGetTypeID())
        CFNumberGetValue(static_cast<CFNumberRef>(value), kCFNumberIntType, &result);
    if (value) CFRelease(value);
    return result;
}
bool usb_id(io_registry_entry_t entry, int vendor, int product) {
    return number_property(entry, CFSTR("idVendor")) == vendor &&
           number_property(entry, CFSTR("idProduct")) == product;
}
// Return a retained nearest USB ancestor, skipping interfaces and drivers.
io_registry_entry_t usb_parent(io_registry_entry_t entry) {
    IOObjectRetain(entry);
    io_registry_entry_t parent = 0;
    while (IORegistryEntryGetParentEntry(entry, kIOServicePlane, &parent) == KERN_SUCCESS) {
        IOObjectRelease(entry);
        if (IOObjectConformsTo(parent, "IOUSBHostDevice")) return parent;
        entry = parent;
    }
    IOObjectRelease(entry);
    return 0;
}
uint64_t registry_id(io_registry_entry_t entry) {
    uint64_t result = 0;
    if (entry) IORegistryEntryGetRegistryEntryID(entry, &result);
    return result;
}
template<class F> void each_service(const char* type, F fn) {
    io_iterator_t iterator = 0;
    if (IOServiceGetMatchingServices(kIOMainPortDefault, IOServiceMatching(type), &iterator) != KERN_SUCCESS) return;
    while (auto entry = IOIteratorNext(iterator)) {
        fn(entry);
        IOObjectRelease(entry);
    }
    IOObjectRelease(iterator);
}
std::string audio_string(AudioDeviceID device, AudioObjectPropertySelector selector,
                         AudioObjectPropertyScope scope = kAudioObjectPropertyScopeGlobal) {
    AudioObjectPropertyAddress address{selector, scope, kAudioObjectPropertyElementMain};
    CFStringRef value = nullptr;
    UInt32 size = sizeof(value);
    if (AudioObjectGetPropertyData(device, &address, 0, nullptr, &size, &value) != noErr) return {};
    auto result = utf8(value);
    if (value) CFRelease(value);
    return result;
}
std::string input_name(const std::vector<std::string>& uids) {
    if (uids.empty()) return {};
    AudioObjectPropertyAddress address{kAudioHardwarePropertyDevices, kAudioObjectPropertyScopeGlobal, kAudioObjectPropertyElementMain};
    UInt32 size = 0;
    if (AudioObjectGetPropertyDataSize(kAudioObjectSystemObject, &address, 0, nullptr, &size) != noErr) return {};
    std::vector<AudioDeviceID> devices(size / sizeof(AudioDeviceID));
    if (AudioObjectGetPropertyData(kAudioObjectSystemObject, &address, 0, nullptr, &size, devices.data()) != noErr) return {};
    std::string result;
    int matches = 0;
    for (auto device : devices) {
        const auto uid = audio_string(device, kAudioDevicePropertyDeviceUID);
        bool paired = false;
        for (const auto& expected : uids) paired |= matches_usb_audio_uid(uid, expected);
        if (!paired) continue;
        AudioObjectPropertyAddress input{kAudioDevicePropertyStreams, kAudioObjectPropertyScopeInput, kAudioObjectPropertyElementMain};
        UInt32 bytes = 0;
        if (AudioObjectGetPropertyDataSize(device, &input, 0, nullptr, &bytes) != noErr || !bytes) continue;
        result = audio_string(device, kAudioObjectPropertyName, kAudioObjectPropertyScopeInput);
        // Match SDL's Core Audio endpoint names, which trim trailing spaces.
        while (!result.empty() && result.back() == ' ') result.pop_back();
        ++matches;
    }
    return matches == 1 ? result : std::string{};
}
}

Interfaces interfaces() {
    Interfaces found;
    uint64_t hub = 0;
    int pendants = 0;
    each_service("IOUSBHostDevice", [&](io_registry_entry_t entry) {
        if (!usb_id(entry, 0x093c, 0x0601)) return;
        auto parent = usb_parent(entry);
        if (parent && usb_id(parent, 0x0424, 0x2514)) {
            ++pendants;
            hub = registry_id(parent);
            found.serial = text_property(entry, CFSTR("USB Serial Number"));
        }
        if (parent) IOObjectRelease(parent);
    });
    if (pendants > 1) return {{}, {}, {}, "Multiple MIC 2 pendants found; connect only one"};
    if (!hub || found.serial.empty()) return found;
    each_service("IOSerialBSDClient", [&](io_registry_entry_t entry) {
        auto usb = usb_parent(entry);
        if (!usb) return;
        auto parent = usb_parent(usb);
        if (registry_id(parent) == hub && number_property(usb, CFSTR("idVendor")) == 0x1546 &&
            (number_property(usb, CFSTR("idProduct")) & 0xfff0) == 0x01a0)
            found.port = text_property(entry, CFSTR("IOCalloutDevice"));
        if (parent) IOObjectRelease(parent);
        IOObjectRelease(usb);
    });
    std::vector<std::string> uids;
    each_service("IOUSBHostDevice", [&](io_registry_entry_t entry) {
        if (!usb_id(entry, 0x08bb, 0x2912)) return;
        auto parent = usb_parent(entry);
        if (registry_id(parent) == hub) {
            auto uid = usb_audio_uid_prefix(text_property(entry, CFSTR("USB Vendor Name")),
                text_property(entry, CFSTR("USB Product Name")),
                text_property(entry, CFSTR("USB Serial Number")),
                static_cast<uint32_t>(number_property(entry, CFSTR("locationID"))));
            if (!uid.empty()) uids.push_back(uid);
        }
        if (parent) IOObjectRelease(parent);
    });
    found.microphone = input_name(uids);
    if (found.microphone.empty()) found.audio_error = "MIC 2 input unavailable; check the pendant in System Settings > Sound";
    else if (!microphone_authorized(found.audio_error)) found.microphone.clear();
    return found;
}
}
