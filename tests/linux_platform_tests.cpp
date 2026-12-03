#include "platform/linux_devices.h"
#include "platform/pendant_backend.h"
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <unistd.h>
#include <fcntl.h>

namespace fs = std::filesystem;
using namespace tpl::platform::device;
static int failures = 0;
static void check(bool ok, const char* message) {
    if (!ok) { std::fprintf(stderr,"FAIL: %s\n",message); ++failures; }
}
static void attribute(const fs::path& directory, const char* name, const char* value) {
    fs::create_directories(directory);
    std::ofstream(directory / name) << value << '\n';
}
static void usb(const fs::path& path, const char* vendor, const char* product) {
    attribute(path,"idVendor",vendor);
    attribute(path,"idProduct",product);
}
static void class_device(const fs::path& sys, const char* kind, const char* name, const fs::path& usb_path) {
    const auto node = sys / "class" / kind / name;
    fs::create_directories(node);
    fs::create_directory_symlink(usb_path,node / "device");
}
int main() {
    char temporary[] = "/tmp/neomic2-platform-XXXXXX";
    const auto* created = mkdtemp(temporary);
    if (!created) return 1;
    const fs::path sys = created;
    check(linux_devices(sys).serial.empty(),"absent sysfs is handled");
    fs::create_directories(sys / "bus/usb/devices");
    const auto hub = sys / "devices/hub";
    usb(hub,"0424","2514");
    const auto controller = hub / "controller";
    usb(controller,"093c","0601");
    attribute(controller,"serial","MIC-A");
    fs::create_directory_symlink(controller,sys / "bus/usb/devices/controller");
    auto found = linux_devices(sys);
    check(found.serial == "MIC-A" && found.port.empty() && found.card.empty(),"pendant works without GPS or audio");
    usb(hub / "gps","1546","01a6");
    usb(hub / "audio","08bb","2912");
    fs::create_directories(hub / "gps/interface");
    fs::create_directories(hub / "audio/interface");
    class_device(sys,"tty","ttyACM7",hub / "gps/interface");
    class_device(sys,"sound","card3",hub / "audio/interface");
    found = linux_devices(sys);
    check(found.port == "/dev/ttyACM7" && found.card == "3","interfaces paired through the MIC hub");
    usb(sys / "devices/unrelated","1546","01a6");
    class_device(sys,"tty","ttyACM9",sys / "devices/unrelated");
    fs::remove_all(sys / "class/tty/ttyACM7");
    check(linux_devices(sys).port.empty(),"unrelated GPS is never paired");
    usb(hub,"0000","0000");
    check(linux_devices(sys).serial.empty(),"ValueCAN outside MIC hub is ignored");
    usb(hub,"0424","2514");
    const auto other = sys / "devices/other";
    usb(other,"0424","2514");
    usb(other / "controller","093c","0601");
    attribute(other / "controller","serial","MIC-B");
    fs::create_directory_symlink(other / "controller",sys / "bus/usb/devices/other");
    found = linux_devices(sys);
    check(found.serial.empty() && !found.error.empty(),"multiple pendants are rejected without mixing interfaces");
    fs::remove_all(other);
    check(linux_devices(sys).serial == "MIC-A","disconnected sysfs links are tolerated");
    fs::remove_all(sys);

    // Exercise the actual termios backend with a pseudo-terminal, including
    // idle reads, exclusive ownership and unplug behavior.
    const int master = posix_openpt(O_RDWR | O_NOCTTY | O_CLOEXEC);
    if (master < 0 || grantpt(master) != 0 || unlockpt(master) != 0) return 1;
    std::string error;
    const auto gps = open_gps(ptsname(master),error);
    check(gps >= 0,"GPS terminal opens");
    if (gps >= 0) {
        const auto second = open_gps(ptsname(master),error);
        check(second == -1,"another process cannot open the same GPS through this backend");
        if (second >= 0) close_gps(second);
        char data[128]{};
        check(read_gps(gps,data,sizeof(data)) == 0,"idle GPS reads are nonblocking");
        constexpr char sentence[] = "$GPGGA,example*00\r\n";
        check(write(master,sentence,sizeof(sentence)-1) == sizeof(sentence)-1,"GPS fixture writes");
        int count = 0;
        for (int i = 0; i < 100 && count == 0; ++i) { usleep(1000); count = read_gps(gps,data,sizeof(data)); }
        check(count == sizeof(sentence)-1 && std::string(data,count) == sentence,"GPS bytes and line endings preserved");
        close(master);
        check(read_gps(gps,data,sizeof(data)) == -1,"GPS unplug is detected");
        close_gps(gps);
    } else close(master);
    std::printf("Linux discovery and serial tests: %d failures\n",failures);
    return failures ? 1 : 0;
}
