#include "platform/pendant.h"
#include "platform/platform.h"
#include <algorithm>
#include <chrono>
#include <cstdio>
#include <fstream>
#include <latch>
#include <thread>

namespace fs = std::filesystem;
using namespace tpl;
static int failures = 0;
static void check(bool ok, const char* message) {
    if (!ok) { std::fprintf(stderr,"FAIL: %s\n",message); ++failures; }
}
static app::Capture take(app::RecordingFormat format, int16_t value = 1234) {
    app::Capture capture;
    capture.clip_format = format;
    capture.clip.assign(app::sample_rate,value);
    capture.pending_save = true;
    capture.trigger = "Pendant";
    capture.clip_nav.fix = true;
    capture.clip_nav.latitude = 48.1173;
    capture.clip_nav.longitude = 11.5166667;
    return capture;
}
int main() {
    const auto dir = fs::temp_directory_path() / ("neomic2-recordings-" +
        std::to_string(std::chrono::steady_clock::now().time_since_epoch().count())) / fs::path(u8"voice café #1");
    std::string error;
    for (const auto& choice : app::recording_formats) {
        auto c = take(choice.format);
        check(platform::store_annotation(c,dir,error),"save all codecs in a Unicode path");
        if (c.saved_files.empty()) { std::fprintf(stderr,"%s\n",error.c_str()); continue; }
        check(!c.pending_save && c.clip.empty(),"successful write releases pending audio");
        SDL_AudioSpec spec{};
        std::vector<int16_t> samples;
        check(platform::read_recording(dir / c.saved_files.back().name,spec,samples,error),"decode saved recording");
        check(spec.channels == 1 && spec.freq == app::sample_rate && samples.size() == app::sample_rate,"sample count and format preserved");
        if (choice.format == app::RecordingFormat::Wav)
            check(std::ranges::all_of(samples,[](auto v){ return v == 1234; }),"WAV preserves every PCM sample");
    }
    app::Capture reloaded;
    platform::load_annotations(reloaded,dir);
    check(reloaded.saved_files.size() == std::size(app::recording_formats),"all formats are rediscovered");
    for (const auto& saved : reloaded.saved_files)
        check(saved.source == "Pendant" && !saved.map_url.empty(),"trigger and GPS metadata round-trip");
    const auto blocked = dir / "not-a-directory";
    std::ofstream(blocked) << "existing data";
    auto pending = take(app::RecordingFormat::Wav);
    check(!platform::store_annotation(pending,blocked,error),"write failure is reported");
    check(pending.pending_save && pending.clip.size() == app::sample_rate,"failed save retains the entire take for retry");
    check(platform::store_annotation(pending,dir,error),"retained take can be retried");

    // Concurrent writers exercise exclusive draft creation and publication.
    // Each writer's distinct PCM must survive without overwriting another take.
    constexpr int writers = 16;
    std::latch start(writers);
    std::vector<std::thread> threads;
    std::array<bool,writers> success{};
    const auto concurrent = dir / "concurrent";
    for (int i = 0; i < writers; ++i) threads.emplace_back([&,i] {
        auto c = take(app::RecordingFormat::Wav,static_cast<int16_t>(i+1));
        std::string detail;
        start.arrive_and_wait();
        success[i] = platform::store_annotation(c,concurrent,detail);
    });
    for (auto& thread : threads) thread.join();
    check(std::ranges::all_of(success,[](bool ok){ return ok; }),"all concurrent writers succeed");
    platform::load_annotations(reloaded,concurrent);
    check(reloaded.saved_files.size() == writers,"concurrent takes have unique filenames");
    std::array<bool,writers> preserved{};
    for (const auto& saved : reloaded.saved_files) {
        SDL_AudioSpec spec{};
        std::vector<int16_t> samples;
        if (platform::read_recording(concurrent / saved.name,spec,samples,error) && !samples.empty() &&
            samples.front() >= 1 && samples.front() <= writers) preserved[samples.front()-1] = true;
    }
    check(std::ranges::all_of(preserved,[](bool ok){ return ok; }),"no concurrent take overwrites another");
    for (const auto& entry : fs::recursive_directory_iterator(dir))
        check(entry.path().extension() != ".part","no draft files remain after saves");
    fs::remove_all(dir.parent_path());
    std::printf("Recording storage tests: %d failures\n",failures);
    return failures ? 1 : 0;
}
