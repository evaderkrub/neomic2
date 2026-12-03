#pragma once
#include <cstdint>
#include <format>
#include <string>
#include <string_view>

namespace tpl::platform::device {
bool microphone_authorized(std::string& error);
// Apple's USB audio UID format (TN3190) remains available on macOS 26,
// where the old IOAudioEngine registry services no longer exist.
inline std::string usb_audio_uid_prefix(std::string vendor, std::string product,
                                        const std::string& serial, uint32_t location) {
    if (serial.empty() && !location) return {};
    if (vendor.empty()) vendor = "Unknown Manufacturer";
    if (product.empty()) product = "Unknown USB Audio Device";
    return "AppleUSBAudioEngine:" + vendor + ":" + product + ":" +
           (serial.empty() ? std::format("{:x}", location) : serial) + ":";
}
inline bool matches_usb_audio_uid(std::string_view uid, std::string_view prefix) {
    return !prefix.empty() && uid.starts_with(prefix) && uid.size() > prefix.size();
}
}
