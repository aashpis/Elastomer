/**
 * @file render.cpp
 * @brief Plays every factory preset and writes the result as 16-bit WAV files. Usage: elastomer_render <folder>
 * [preset]
 */
#include "core/FlushDenormals.hpp"
#include "core/Presets.hpp"
#include "dsp/Engine.hpp"
#include <cstdio>
#include <memory>
#include <string>
#include <vector>

using namespace elasto;

namespace {

constexpr int kRate = 48000;
constexpr double kBeat = 60 / 130.0;

struct Event {
    double time;
    int note;
    bool on;
};

/// A short phrase that suits the kind of sound.
std::vector<Event> phraseFor(const FactoryPreset& preset, bool poly, double& length) {
    std::vector<Event> events;
    const auto play = [&](double beat, double beats, int note) {
        events.push_back({beat * kBeat, preset.note + note, true});
        events.push_back({(beat + beats) * kBeat, preset.note + note, false});
    };
    if (*preset.pattern != '\0') {
        play(0, 8, 0);
        length = 8 * kBeat + 1.2;
    } else if (poly) {
        for (int chord : {0, 1})
            for (int note : chord == 0 ? std::vector<int>{0, 7, 15, 22} : std::vector<int>{-4, 8, 12, 19})
                play(chord * 4, 3.8, note);
        length = 8 * kBeat + 1.8;
    } else {
        constexpr int kNotes[] = {0, 0, 12, 3, 0, 7, -2, 10};
        constexpr double kStarts[] = {0, 1.5, 2, 3, 4, 5.5, 6, 7}, kLengths[] = {1.4, .45, .9, .9, 1.4, .45, .9, 1.8};
        for (int i = 0; i < 8; ++i)
            play(kStarts[i], kLengths[i], kNotes[i]);
        length = 9 * kBeat + 1;
    }
    std::stable_sort(events.begin(), events.end(), [](const Event& a, const Event& b) { return a.time < b.time; });
    return events;
}

bool writeWav(const std::string& path, const std::vector<float>& left, const std::vector<float>& right) {
    std::unique_ptr<std::FILE, int (*)(std::FILE*)> file(std::fopen(path.c_str(), "wb"), std::fclose);
    if (!file)
        return false;
    const auto put = [&](uint32_t value, size_t bytes) {
        std::fwrite(&value, 1, bytes, file.get());
    }; // little-endian machines only
    const auto size = static_cast<uint32_t>(left.size() * 4);
    std::fputs("RIFF", file.get());
    put(36 + size, 4);
    std::fputs("WAVEfmt ", file.get());
    put(16, 4), put(1, 2), put(2, 2), put(kRate, 4), put(kRate * 4, 4), put(4, 2), put(16, 2);
    std::fputs("data", file.get());
    put(size, 4);
    for (size_t i = 0; i < left.size(); ++i)
        for (float x : {left[i], right[i]})
            put(static_cast<uint16_t>(static_cast<int16_t>(std::clamp(x, -1.0f, 1.0f) * 32767)), 2);
    return true;
}

} // namespace

int main(int argc, char** argv) {
    if (argc < 2) {
        std::puts("Usage: elastomer_render <folder> [preset name]");
        return 2;
    }
    const ScopedFlushDenormals flush;
    int number = 0;
    for (const FactoryPreset& preset : factoryPresets()) {
        const int index = number++;
        if (argc > 2 && std::string(argv[2]) != preset.name)
            continue;
        Engine engine;
        engine.prepare(kRate);
        ParamSet params;
        params.apply(preset.params);
        for (int p = 0; p < kNumParams; ++p)
            engine.setParam(p, params[p]);
        engine.setPattern(0, std::make_unique<Pattern>(Pattern::parse(preset.pattern)));

        double length = 0;
        const auto events = phraseFor(preset, params[p_voice] > 1.5f, length);
        const auto total = static_cast<size_t>(length * kRate);
        std::vector<float> left(total), right(total), warmUp(kRate / 10);
        engine.process(warmUp.data(), warmUp.data(), static_cast<int>(warmUp.size()), {});
        size_t at = 0, next = 0;
        while (at < total) {
            for (; next < events.size() && static_cast<size_t>(events[next].time * kRate) <= at; ++next)
                events[next].on ? engine.noteOn(events[next].note, 105) : engine.noteOff(events[next].note);
            const size_t event = next < events.size() ? static_cast<size_t>(events[next].time * kRate) : total;
            const size_t end = std::min({total, event, at + 512});
            engine.process(&left[at], &right[at], static_cast<int>(end - at), {});
            at = end;
        }
        std::string name = preset.name;
        std::replace(name.begin(), name.end(), ' ', '_');
        char prefix[16];
        std::snprintf(prefix, sizeof prefix, "%02d_", index);
        const std::string path = std::string(argv[1]) + "/" + prefix + name + ".wav";
        if (!writeWav(path, left, right)) {
            std::fprintf(stderr, "Cannot write %s\n", path.c_str());
            return 1;
        }
        std::printf("%s\n", path.c_str());
    }
    return 0;
}
