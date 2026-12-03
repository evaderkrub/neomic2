#pragma once
#include <array>
#include <cstdint>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace tpl::app {

constexpr int sample_rate = 48000;
enum class RecordingFormat { Wav, Mp3, Ogg };
struct FormatChoice { RecordingFormat format; const char* label; const char* extension; };
inline constexpr FormatChoice recording_formats[] = {
    {RecordingFormat::Wav,"WAV",".wav"}, {RecordingFormat::Mp3,"MP3",".mp3"}, {RecordingFormat::Ogg,"Ogg Vorbis",".ogg"}
};
constexpr const FormatChoice& format_choice(RecordingFormat format) {
    return recording_formats[static_cast<size_t>(format)];
}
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
    std::string gps_status = "Waiting for GPS";
    std::string serial, gps_port, audio_status = "Looking for microphone", io_status = "Looking for pendant";
    Navigation nav, clip_nav;
    RecordingFormat clip_format = RecordingFormat::Wav;
    std::string trigger;
    size_t target = 0;
    std::vector<int16_t> clip;
    struct Annotation { std::string name, source; float seconds = 0; std::string map_url; };
    std::vector<Annotation> saved_files;
    std::string play_request;
    bool pending_save = false;
    bool retry_save = false;
    bool recording() const { return target > 0 && !pending_save; }
    bool rec_light_on() const {
        return recording() && (clip.size() / (sample_rate / 2)) % 2 == 0;
    }
    bool begin(int seconds, std::string_view source, RecordingFormat format = RecordingFormat::Wav);
    void ingest(std::span<const int16_t> samples);
    void finish();
    void button(bool down, int seconds, RecordingFormat format = RecordingFormat::Wav);
};
std::string google_maps_url(double latitude, double longitude);
std::string annotation_comment(const Capture& capture);
void read_annotation_comment(std::string_view comment, Capture::Annotation& take);
}

