#include "app/capture.h"
#include <algorithm>
#include <charconv>
#include <cmath>
#include <cstdio>

namespace tpl::app {
namespace {
template<class T> bool number(std::string_view s, T& v) {
    if (s.empty()) return false;
    const auto result = std::from_chars(s.data(), s.data() + s.size(), v);
    return result.ec == std::errc{} && result.ptr == s.data() + s.size();
}
bool coordinate(std::string_view s, std::string_view side, bool latitude, double& out) {
    double degrees_minutes = 0;
    if (!number(s, degrees_minutes) || !std::isfinite(degrees_minutes) || degrees_minutes < 0) return false;
    const double degrees = std::floor(degrees_minutes / 100);
    const double minutes = degrees_minutes - 100 * degrees;
    if (minutes >= 60 || (side != (latitude ? "N" : "E") && side != (latitude ? "S" : "W"))) return false;
    out = degrees + minutes / 60;
    if (out > (latitude ? 90 : 180)) return false;
    if (side == "S" || side == "W") out = -out;
    return true;
}
}

bool Navigation::receive(std::string_view line) {
    while (!line.empty() && (line.back() == '\r' || line.back() == '\n')) line.remove_suffix(1);
    const auto star = line.find('*');
    if (!line.starts_with('$') || star == line.npos || star + 3 != line.size()) return false;
    unsigned check = 0, given = 0;
    for (char c : line.substr(1, star - 1)) check ^= static_cast<unsigned char>(c);
    auto hex = std::from_chars(line.data()+star+1, line.data()+line.size(), given, 16);
    if (hex.ec != std::errc{} || hex.ptr != line.data()+line.size() || given != check) return false;
    std::array<std::string_view, 24> f{};
    size_t count = 0;
    auto body = line.substr(1, star-1);
    while (count < f.size()) {
        const auto end = body.find(',');
        f[count++] = body.substr(0,end);
        if (end == body.npos) break;
        body.remove_prefix(end+1);
    }
    ++sentences;
    if (f[0].ends_with("GGA") && count >= 10) {
        int quality = 0;
        used = 0;
        number(f[7], used);
        fix = number(f[6], quality) && quality > 0 && coordinate(f[2], f[3], true, latitude)
              && coordinate(f[4], f[5], false, longitude);
        altitude = 0;
        number(f[9], altitude);
        ++positions;
        utc = f[1].size() >= 6 ? std::string(f[1].substr(0,2)) + ":" + std::string(f[1].substr(2,2)) + ":" + std::string(f[1].substr(4,2)) : "";
    } else if (f[0].ends_with("GSV") && count >= 4) {
        number(f[3], in_view);
        if (f[2] == "1") sky.clear();
        for (size_t i = 4; i + 3 < count && sky.size() < 64; i += 4) {
            Satellite sat{};
            if (!number(f[i],sat.id) || !number(f[i+1],sat.elevation) || !number(f[i+2],sat.azimuth)) continue;
            number(f[i+3],sat.signal);
            sky.push_back(sat);
        }
    }
    return true;
}

bool Capture::begin(int seconds, std::string_view source) {
    if (!audio || pending_save || recording() || seconds < 1 || seconds > 120) return false;
    target = static_cast<size_t>(seconds) * sample_rate;
    clip.clear();
    clip.reserve(target);
    clip_nav = nav;
    trigger = source;
    return true;
}
void Capture::button(bool down, int seconds) {
    if (down && !pressed) begin(seconds, "Pendant");
    pressed = down;
}
void Capture::finish() {
    if (recording()) {
        pending_save = !clip.empty();
        if (!pending_save) target = 0;
    }
}
void Capture::ingest(std::span<const int16_t> samples) {
    if (samples.empty()) return;
    float maximum = 0;
    double energy = 0;
    for (int16_t sample : samples) {
        const float value = sample / 32768.0f;
        bucket.low = std::min(bucket.low,value);
        bucket.high = std::max(bucket.high,value);
        maximum = std::max(maximum,std::abs(value));
        energy += value * value;
        if (++partial == sample_rate / 200) {
            scope[cursor] = bucket;
            cursor = (cursor+1) % scope.size();
            bucket = {};
            partial = 0;
        }
    }
    peak = maximum;
    rms = static_cast<float>(std::sqrt(energy / static_cast<double>(samples.size())));
    received += samples.size();
    if (recording()) {
        const size_t take = std::min(target - clip.size(), samples.size());
        clip.insert(clip.end(), samples.begin(), samples.begin() + static_cast<ptrdiff_t>(take));
        if (clip.size() == target) finish();
    }
}

std::string encode_wav(const Capture& c) {
    std::string out;
    auto word = [&](uint32_t value, int bytes) {
        for (int i = 0; i < bytes; ++i) out.push_back(static_cast<char>((value >> (8*i)) & 255));
    };
    char location[160] = "No GPS fix";
    if (c.clip_nav.fix) std::snprintf(location,sizeof(location),"GPS %.7f, %.7f; altitude %.1f m; UTC %s",
        c.clip_nav.latitude,c.clip_nav.longitude,c.clip_nav.altitude,c.clip_nav.utc.c_str());
    const std::string note = c.trigger + " | " + location;
    const auto note_bytes = static_cast<uint32_t>(note.size()+1);
    const auto padded = note_bytes + (note_bytes & 1);
    const auto bytes = static_cast<uint32_t>(c.clip.size()*2);
    out.reserve(64 + padded + bytes);
    out += "RIFF"; word(56+padded+bytes,4); out += "WAVEfmt "; word(16,4);
    word(1,2); word(1,2); word(sample_rate,4); word(sample_rate*2,4); word(2,2); word(16,2);
    out += "LIST"; word(12+padded,4); out += "INFOICMT"; word(note_bytes,4);
    out += note; out.append(padded-note.size(),'\0');
    out += "data"; word(bytes,4);
    for (int16_t sample : c.clip) word(static_cast<uint16_t>(sample),2);
    return out;
}
}

