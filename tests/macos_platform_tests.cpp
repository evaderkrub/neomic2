#include "platform/pendant_backend.h"
#include "platform/macos_audio.h"
#include <cstdio>
#include <cstdlib>
#include <fcntl.h>
#include <unistd.h>

int main() {
    using namespace tpl::platform::device;
    int failures = 0;
    const auto check = [&](bool ok, const char* message) {
        if (!ok) { std::fprintf(stderr, "FAIL: %s\n", message); ++failures; }
    };
    const auto prefix = usb_audio_uid_prefix("Burr-Brown from TI", "USB audio CODEC", "", 0x00114330);
    check(matches_usb_audio_uid("AppleUSBAudioEngine:Burr-Brown from TI:USB audio CODEC:114330:2", prefix),
          "macOS 26 microphone matches its physical USB location");
    check(!matches_usb_audio_uid("AppleUSBAudioEngine:Burr-Brown from TI:USB audio CODEC:114340:2", prefix),
          "identically named codec on another USB port is rejected");
    check(!matches_usb_audio_uid("AppleUSBAudioEngine:Burr-Brown from TI:USB audio CODEC:1143300:2", prefix),
          "USB location match respects the field boundary");
    check(!matches_usb_audio_uid("BuiltInMicrophoneDevice", prefix), "built-in microphone is rejected");
    const auto serial = usb_audio_uid_prefix("Vendor", "Codec", "SERIAL-1", 0x00114330);
    check(matches_usb_audio_uid("AppleUSBAudioEngine:Vendor:Codec:SERIAL-1:1,2", serial),
          "serial-number identity takes precedence over USB location");
    check(!matches_usb_audio_uid("unrelated", usb_audio_uid_prefix("Vendor", "Codec", "", 0)),
          "missing USB identity never matches");
    std::string missing_error;
    check(open_gps("/dev/mic2-nonexistent", missing_error) == -1 && !missing_error.empty(),
          "missing GPS reports an error");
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
    std::printf("macOS serial tests: %d failures\n",failures);
    return failures ? 1 : 0;
}
