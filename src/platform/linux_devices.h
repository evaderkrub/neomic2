#pragma once
#include <filesystem>
#include <string>

namespace tpl::platform::device {
struct LinuxDevices {
    std::string serial, port, card, error;
};
// Kept separate from opening hardware so topology can be checked with fixtures.
LinuxDevices linux_devices(const std::filesystem::path& sysfs = "/sys");
}
