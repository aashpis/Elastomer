/**
 * @file bench.cpp
 * @brief Measures how much of one CPU core the engine needs. Run it before and after changing anything in src/dsp.
 */
#include "core/FlushDenormals.hpp"
#include "core/Presets.hpp"
#include "dsp/Engine.hpp"
#include <chrono>
#include <cstdio>
#include <vector>

using namespace elasto;

namespace {

constexpr int kRate = 48000, kBlock = 256;

/// Percent of one core for `seconds` of audio.
double measure(Engine& engine, double seconds) {
    std::vector<float> left(kBlock), right(kBlock);
    const auto start = std::chrono::steady_clock::now();
    const int blocks = static_cast<int>(seconds * kRate / kBlock);
    for (int i = 0; i < blocks; ++i)
        engine.process(left.data(), right.data(), kBlock, {});
    return std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count() / seconds * 100;
}

void load(Engine& engine, const FactoryPreset& preset) {
    ParamSet params;
    params.apply(preset.params);
    for (int p = 0; p < kNumParams; ++p)
        engine.setParam(p, params[p]);
    engine.setPattern(0, std::make_unique<Pattern>(Pattern::parse(preset.pattern)));
    measure(engine, 0.05);
}

} // namespace

int main() {
    const ScopedFlushDenormals flush;
    double sum = 0;
    for (const FactoryPreset& preset : factoryPresets()) {
        Engine engine;
        engine.prepare(kRate);
        load(engine, preset);
        const bool poly = engine.getParam(p_voice) > 1.5f;
        for (int interval : poly ? std::vector<int>{0, 7, 12, 16} : std::vector<int>{0})
            engine.noteOn(preset.note + interval, 100);
        const double percent = measure(engine, 5);
        sum += percent;
        std::printf("%-24s %5.2f %%\n", preset.name, percent);
    }
    std::printf("%-24s %5.2f %%\n", "Average", sum / static_cast<double>(factoryPresets().size()));

    Engine engine;
    engine.prepare(kRate);
    load(engine, factoryPresets()[static_cast<size_t>(findFactoryPreset("Cold Pool"))]);
    for (int i = 0; i < Engine::kVoices; ++i)
        engine.noteOn(48 + 3 * i, 100);
    std::printf("%-24s %5.2f %%\n", "Cold Pool, 8 notes", measure(engine, 5));
    engine.reset();
    measure(engine, 6);
    std::printf("%-24s %5.3f %%\n", "Silence", measure(engine, 60));
}
