#include "platform/pendant_backend.h"
#include "platform/linux_devices.h"
#include <SDL3/SDL.h>
#include <libftdi1/ftdi.h>
#include <pulse/pulseaudio.h>
#include <alsa/asoundlib.h>
#include <cerrno>
#include <cstring>
#include <fcntl.h>
#include <sys/file.h>
#include <termios.h>
#include <unistd.h>

namespace tpl::platform::device {
namespace {
struct Source { std::string card, name; int matches = 0; };
std::string pulse_source(const std::string& card) {
    Source source{card,{},0};
    auto* loop = pa_mainloop_new();
    if (!loop) return {};
    auto* context = pa_context_new(pa_mainloop_get_api(loop),"MIC 2 Studio discovery");
    if (!context) { pa_mainloop_free(loop); return {}; }
    const auto deadline = SDL_GetTicks() + 500;
    if (pa_context_connect(context,nullptr,PA_CONTEXT_NOAUTOSPAWN,nullptr) == 0) {
        while (PA_CONTEXT_IS_GOOD(pa_context_get_state(context)) &&
               pa_context_get_state(context) != PA_CONTEXT_READY && SDL_GetTicks() < deadline) {
            pa_mainloop_iterate(loop,0,nullptr);
            SDL_Delay(1);
        }
        if (pa_context_get_state(context) == PA_CONTEXT_READY) {
            auto* operation = pa_context_get_source_info_list(context,[](pa_context*, const pa_source_info* info, int end, void* data) {
                if (end || !info || info->monitor_of_sink != PA_INVALID_INDEX) return;
                auto& found = *static_cast<Source*>(data);
                const char* card_id = pa_proplist_gets(info->proplist,"alsa.card");
                if (card_id && found.card == card_id && info->description) {
                    found.name = info->description;
                    ++found.matches;
                }
            },&source);
            if (operation) {
                while (pa_operation_get_state(operation) == PA_OPERATION_RUNNING && SDL_GetTicks() < deadline) {
                    pa_mainloop_iterate(loop,0,nullptr);
                    SDL_Delay(1);
                }
                if (pa_operation_get_state(operation) != PA_OPERATION_DONE) {
                    pa_operation_cancel(operation);
                    source.matches = 0;
                }
                pa_operation_unref(operation);
            }
        }
    }
    pa_context_disconnect(context);
    pa_context_unref(context);
    pa_mainloop_free(loop);
    return source.matches == 1 ? source.name : std::string{};
}
std::string alsa_source(const std::string& card) {
    snd_ctl_t* ctl = nullptr;
    if (snd_ctl_open(&ctl,("hw:" + card).c_str(),SND_CTL_NONBLOCK) < 0) return {};
    snd_ctl_card_info_t* info;
    snd_ctl_card_info_alloca(&info);
    snd_pcm_info_t* pcm;
    snd_pcm_info_alloca(&pcm);
    snd_pcm_info_set_device(pcm,0);
    snd_pcm_info_set_stream(pcm,SND_PCM_STREAM_CAPTURE);
    std::string name;
    if (snd_ctl_card_info(ctl,info) >= 0 && snd_ctl_pcm_info(ctl,pcm) >= 0)
        name = std::string(snd_ctl_card_info_get_name(info)) + ":" + snd_pcm_info_get_name(pcm);
    snd_ctl_close(ctl);
    return name;
}
}
Interfaces interfaces() {
    const auto devices = linux_devices();
    Interfaces found{devices.serial,devices.port,{},devices.error};
    if (!devices.card.empty()) {
        const char* driver = SDL_GetCurrentAudioDriver();
        if (driver && std::strcmp(driver,"pulseaudio") == 0) found.microphone = pulse_source(devices.card);
        else if (driver && std::strcmp(driver,"alsa") == 0) found.microphone = alsa_source(devices.card);
        if (found.microphone.empty()) found.audio_error = "MIC 2 input unavailable; enable its input in system sound settings";
    }
    return found;
}
void* open_controller(const std::string& serial, std::string& error) {
    auto* controller = ftdi_new();
    if (!controller) { error = "Could not allocate the USB controller"; return nullptr; }
    // Detach only this controller's ftdi_sio interface; restore it on close.
    controller->module_detach_mode = AUTO_DETACH_REATACH_SIO_MODULE;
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
