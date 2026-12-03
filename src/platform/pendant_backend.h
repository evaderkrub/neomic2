#pragma once
#include <cstdint>
#include <string>

namespace tpl::platform::device {
struct Interfaces { std::string serial, port, microphone, audio_error; };
Interfaces interfaces();
void* open_controller(const std::string& serial, std::string& error);
bool set_outputs(void* controller, unsigned char value);
bool read_pins(void* controller, unsigned char& pins);
void close_controller(void* controller);
// -1 is closed; a read returns zero for no data and -1 on disconnection.
std::intptr_t open_gps(const std::string& port, std::string& error);
int read_gps(std::intptr_t gps, char* buffer, int size);
void close_gps(std::intptr_t gps);
}
