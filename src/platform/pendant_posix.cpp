#include "platform/pendant_backend.h"
#include <ftdi.h>
#include <cerrno>
#include <cstring>
#include <fcntl.h>
#include <sys/file.h>
#include <termios.h>
#include <unistd.h>

namespace tpl::platform::device {
void* open_controller(const std::string& serial, std::string& error) {
    auto* controller = ftdi_new();
    if (!controller) { error = "Could not allocate the USB controller"; return nullptr; }
#ifdef __linux__
    // Detach only this controller's ftdi_sio interface; restore it on close.
    controller->module_detach_mode = AUTO_DETACH_REATACH_SIO_MODULE;
#endif
    controller->usb_read_timeout = controller->usb_write_timeout = 100;
    if (ftdi_usb_open_desc(controller,0x093c,0x0601,nullptr,serial.c_str()) == 0) return controller;
    error = "Controller: " + std::string(ftdi_get_error_string(controller)) + ". Check USB permissions and other MIC 2 apps.";
    ftdi_free(controller);
    return nullptr;
}
bool set_outputs(void* controller, unsigned char value) {
    return ftdi_set_bitmode(static_cast<ftdi_context*>(controller),value,BITMODE_CBUS) == 0;
}
bool read_pins(void* controller, unsigned char& pins) {
    return ftdi_read_pins(static_cast<ftdi_context*>(controller),&pins) == 0;
}
void close_controller(void* controller) {
    auto* context = static_cast<ftdi_context*>(controller);
    ftdi_usb_close(context);
    ftdi_free(context);
}
std::intptr_t open_gps(const std::string& port, std::string& error) {
    const int fd = open(port.c_str(),O_RDWR | O_NOCTTY | O_NONBLOCK | O_CLOEXEC);
    if (fd < 0) { error = port + ": " + std::strerror(errno); return -1; }
    termios config{};
    if (flock(fd,LOCK_EX | LOCK_NB) == 0 && tcgetattr(fd,&config) == 0) {
        cfmakeraw(&config);
        cfsetispeed(&config,B9600);
        cfsetospeed(&config,B9600);
        config.c_cflag &= ~(CSTOPB | CRTSCTS);
        config.c_cflag |= CLOCAL | CREAD;
        config.c_cc[VMIN] = 1;
        config.c_cc[VTIME] = 0;
        if (tcsetattr(fd,TCSANOW,&config) == 0) return fd;
    }
    error = port + ": " + std::strerror(errno);
    close(fd);
    return -1;
}
int read_gps(std::intptr_t gps, char* buffer, int size) {
    const auto count = read(static_cast<int>(gps),buffer,static_cast<size_t>(size));
    if (count < 0 && (errno == EAGAIN || errno == EWOULDBLOCK || errno == EINTR)) return 0;
    return count > 0 ? static_cast<int>(count) : -1;
}
void close_gps(std::intptr_t gps) { close(static_cast<int>(gps)); }
}
