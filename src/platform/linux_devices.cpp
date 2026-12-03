#include "platform/linux_devices.h"
#include <fstream>
#include <vector>

namespace tpl::platform::device {
namespace {
std::string attribute(const std::filesystem::path& path) {
    std::ifstream file(path);
    std::string value;
    std::getline(file,value);
    return value;
}
bool usb_id(const std::filesystem::path& path, const char* vendor, const char* product) {
    return attribute(path / "idVendor") == vendor && attribute(path / "idProduct") == product;
}
std::vector<std::filesystem::path> entries(const std::filesystem::path& directory) {
    std::vector<std::filesystem::path> paths;
    std::error_code ec;
    for (std::filesystem::directory_iterator it(directory,ec),end; !ec && it != end; it.increment(ec))
        paths.push_back(it->path());
    return paths;
}
std::filesystem::path usb_parent(std::filesystem::path path) {
    std::error_code ec;
    path = std::filesystem::canonical(path,ec);
    if (ec) return {};
    while (path.has_relative_path()) {
        if (!attribute(path / "idVendor").empty()) return path;
        path = path.parent_path();
    }
    return {};
}
}
LinuxDevices linux_devices(const std::filesystem::path& sysfs) {
    LinuxDevices result;
    std::filesystem::path hub;
    for (const auto& path : entries(sysfs / "bus/usb/devices")) {
        if (!usb_id(path,"093c","0601")) continue;
        const auto usb = usb_parent(path);
        if (usb.empty() || !usb_id(usb.parent_path(),"0424","2514")) continue;
        if (!hub.empty()) return {{},{},{},"Multiple MIC 2 pendants found; connect only one"};
        hub = usb.parent_path();
        result.serial = attribute(usb / "serial");
    }
    if (hub.empty() || result.serial.empty()) return result;
    for (const auto& path : entries(sysfs / "class/tty")) {
        const auto usb = usb_parent(path / "device");
        if (usb.parent_path() == hub && attribute(usb / "idVendor") == "1546" &&
            attribute(usb / "idProduct").starts_with("01a"))
            result.port = "/dev/" + path.filename().string();
    }
    for (const auto& path : entries(sysfs / "class/sound")) {
        const auto name = path.filename().string();
        if (!name.starts_with("card")) continue;
        const auto usb = usb_parent(path / "device");
        if (usb.parent_path() == hub && usb_id(usb,"08bb","2912")) result.card = name.substr(4);
    }
    return result;
}
}
