#pragma once
#include <array>
#include <cstdint>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace tpl::app {

constexpr int sample_rate = 48000;
struct Satellite { int id, elevation, azimuth, signal; };
struct Navigation {
    bool fix = false;
    double latitude = 0, longitude = 0, altitude = 0;
    int used = 0, in_view = 0;
    std::string utc;
    std::vector<Satellite> sky;
    unsigned sentences = 0;
    unsigned positions = 0;
    bool receive(std::string_view line);
};

struct Envelope { float low = 0, high = 0; };
struct Capture {
    // One point spans five milliseconds, so each transient survives decimation.
    std::array<Envelope, 600> scope{};
    static constexpr int bands = 24, fft_size = 512;
    std::array<std::array<uint8_t,bands>,600> spectrum{};
    std::array<float,fft_size> signal{};
    size_t write_position = 0;
    void analyze();
    size_t cursor = 0;
    int partial = 0;
    Envelope bucket{};
    float peak = 0, rms = 0;
    uint64_t received = 0;
    bool audio = false, io = false, pressed = false, led = false, buzz = false;
    bool record_request = false, lamp_request = false, beep_request = false, folder_request = false;
    std::string serial, gps_port, audio_status = "Looking for microphone", io_status = "Looking for pendant";
    Navigation nav, clip_nav;
    std::string trigger;
    size_t target = 0;
    std::vector<int16_t> clip;
    struct Annotation { std::string name, source; float seconds = 0; std::string map_url; };
    std::vector<Annotation> saved_files;
    std::string play_request;
    std::string map_request;
    bool pending_save = false;
    bool retry_save = false;
    bool recording() const { return target > 0 && !pending_save; }
    bool rec_light_on() const {
        return recording() && (clip.size() / (sample_rate / 2)) % 2 == 0;
    }
    bool begin(int seconds, std::string_view source);
    void ingest(std::span<const int16_t> samples);
    void finish();
    void button(bool down, int seconds);
};
std::string encode_wav(const Capture& capture);
std::string google_maps_url(double latitude, double longitude);
std::string annotation_comment(const Capture& capture);
void read_annotation_comment(std::string_view comment, Capture::Annotation& take);
}

