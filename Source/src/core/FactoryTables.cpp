/**
 * @file FactoryTables.cpp
 * @brief Formulas for the built-in wavetables. One function per table, `t` is the position in the table (0..1).
 *
 * All tables are computed, none are sampled. To add one: write a function, append it to kGenerators, raise
 * kFactoryTables, and add a name in Params.cpp *before* the user tables (see the developer manual for the
 * consequences).
 */
#include "Fft.hpp"
#include "Math.hpp"
#include "Wavetable.hpp"
#include <cstdint>

namespace elasto {
namespace {

constexpr size_t kBands = 900; ///< most harmonics any additive table uses

struct Partials {
    std::array<float, kBands> amplitude{};
    std::array<float, kBands> phase{}; ///< in cycles
};

/// Seeded generator, so the tables are identical on every machine.
class TableRandom {
public:
    explicit TableRandom(uint32_t seed) : state_(seed) {}

    float operator()() {
        state_ ^= state_ << 13;
        state_ ^= state_ >> 17;
        state_ ^= state_ << 5;
        return static_cast<float>(state_ >> 8) / 16777216.0f;
    }

private:
    uint32_t state_;
};

float saw(float phase) {
    return 1 - 2 * phase;
}

float bell(float x, float width) {
    return std::exp(-x * x * width);
}

float smoothstep(float x) {
    x = std::clamp(x, 0.0f, 1.0f);
    return x * x * (3 - 2 * x);
}

/// Position between two neighbouring entries of a list of `count` shapes.
struct Blend {
    int index;
    float amount;

    Blend(float t, int count) {
        const float x = t * static_cast<float>(count - 1);
        index = std::min(static_cast<int>(x), count - 2);
        amount = x - static_cast<float>(index);
    }
};

/// Fills a frame from a function of the phase (0..1).
template <class F>
WaveFrame render(F&& f) {
    WaveFrame out;
    for (size_t i = 0; i < out.size(); ++i)
        out[i] = f(static_cast<float>(i) / kFrameSize);
    return out;
}

WaveFrame renderPartials(const Partials& p) {
    Spectrum bins(kFrameSize);
    for (size_t k = 1; k < kBands; ++k) {
        const auto c = std::polar(p.amplitude[k] * kFrameSize * 0.5f, kTau * p.phase[k] - kPi / 2);
        bins[k] = c;
        bins[kFrameSize - k] = std::conj(c);
    }
    fft(bins, kFrameSize, true);
    WaveFrame out;
    for (size_t i = 0; i < out.size(); ++i)
        out[i] = bins[i].real();
    return out;
}

/// Vocal-tract style spectrum: three resonances over a falling source, written for a 110 Hz fundamental.
template <size_t N>
WaveFrame renderVowels(const float (&vowels)[N][3], float t, float scale, float tilt) {
    static constexpr float kPeakGain[3] = {1.0f, 0.65f, 0.4f};
    const Blend between(t, static_cast<int>(N));
    const float mix = smoothstep(between.amount);
    Partials p;
    for (int k = 1; k < 400; ++k) {
        const float hz = 110.0f * k;
        float sum = 0.02f / k;
        for (int j = 0; j < 3; ++j) {
            const float centre = lerp(vowels[between.index][j], vowels[between.index + 1][j], mix) * scale;
            const float distance = (hz - centre) / (45 + centre * 0.06f);
            sum += kPeakGain[j] / (1 + distance * distance);
        }
        p.amplitude[static_cast<size_t>(k)] = sum * std::pow(static_cast<float>(k), -tilt);
        p.phase[static_cast<size_t>(k)] = 0.25f * std::sin(k * 1.7f);
    }
    p.amplitude[1] = std::max(p.amplitude[1], 0.35f);
    return renderPartials(p);
}

// ------------------------------------------------------------------------------------------------------------- tables

float basicShape(int shape, float p) {
    switch (shape) {
    case 0:
        return std::sin(kTau * p);
    case 1:
        return p < .25f ? 4 * p : p < .75f ? 2 - 4 * p : 4 * p - 4;
    case 2:
        return saw(p);
    case 3:
        return p < .5f ? .8f : -.8f;
    default:
        return p < .06f ? 1.f : -.06f;
    }
}

/// Sine, triangle, saw, square, spike.
WaveFrame shapes(float t) {
    const Blend b(t, 5);
    return render([=](float p) { return lerp(basicShape(b.index, p), basicShape(b.index + 1, p), b.amount); });
}

/// A rubbery resonance stretched across each cycle.
WaveFrame latex(float t) {
    const float ratio = 1 + t * 15, damping = 1.5f + t * 4;
    return render([=](float p) {
        const float ring = std::sin(kTau * p * ratio) * std::exp(-damping * p) * std::sin(kPi * p) * 1.8f;
        return std::tanh(1.8f * (std::sin(kTau * p) * (0.9f - .5f * t) + ring));
    });
}

/// A chirp that rises inside the cycle.
WaveFrame bubble(float t) {
    const float bend = 1 + t * 4.0f, cycles = 1 + std::floor(t * 6.99f), mix = wrap01(t * 6.99f);
    return render([=](float p) {
        const float c = std::pow(p, bend), window = std::pow(std::sin(kPi * p), 0.6f);
        return window * lerp(std::sin(kTau * c * cycles), std::sin(kTau * c * (cycles + 1)), mix);
    });
}

/// A sine that modulates itself until it snaps towards a stretched saw.
WaveFrame elastic(float t) {
    const float feedback = t * 1.6f;
    return render([=](float p) {
        float y = 0;
        for (int k = 0; k < 24; ++k)
            y = .5f * y + .5f * std::sin(kTau * p + feedback * y);
        return y + .35f * t * std::sin(kTau * 2 * p + 3 * t * y);
    });
}

WaveFrame vowel(float t) {
    static constexpr float kVowels[5][3] = {
        {730, 1090, 2440}, {530, 1840, 2480}, {270, 2290, 3010}, {570, 840, 2410}, {300, 870, 2240}};
    return renderVowels(kVowels, t, 1.0f, 0.25f);
}

/// Hard-synced sine with a rounded tail, like a pinched balloon neck.
WaveFrame squeak(float t) {
    const float ratio = 1 + t * 11;
    return render([=](float p) {
        const float fade = 1 - std::pow(p, 6.0f);
        return fade * (std::sin(kTau * p * ratio) + .35f * std::sin(kTau * p * ratio * 2.0f));
    });
}

/// Dense stretched partials, re-weighted across the table.
WaveFrame sheetMetal(float t) {
    constexpr int kHighest = 520;
    Partials p;
    TableRandom random(9177);
    p.amplitude[1] = .5f - .3f * t;
    const float centre = std::pow(static_cast<float>(kHighest), .15f + .75f * t);
    for (int n = 1; n < 60; ++n) {
        const int k = static_cast<int>(std::lround(std::pow(static_cast<float>(n), 1.52f)));
        const float weight = random(), offset = random(), phase = random();
        if (k >= kHighest)
            break;
        const float ripple = .55f + .45f * std::sin(kTau * (offset + t * 2));
        p.amplitude[static_cast<size_t>(k)] += (.3f + weight) * bell(std::log2(k / centre), .35f) * .5f * ripple;
        p.phase[static_cast<size_t>(k)] = phase;
    }
    return renderPartials(p);
}

/// A few widely spaced partials.
WaveFrame glass(float t) {
    static constexpr int kHarmonics[8] = {1, 3, 7, 13, 21, 34, 55, 89};
    Partials p;
    for (int n = 0; n < 8; ++n) {
        const auto k = static_cast<size_t>(kHarmonics[n]);
        p.amplitude[k] = bell(n - t * 7, .32f) + (n == 0 ? .45f : 0);
        p.phase[k] = n * .13f;
    }
    return renderPartials(p);
}

/// Hollow double pulse.
WaveFrame plastic(float t) {
    const float width = .5f - .46f * t, gap = .08f + .3f * t;
    return render([=](float p) {
        const float pulses = (p < width ? 1.f : -1.f) - .75f * (wrap01(p - gap) < width ? 1.f : -1.f);
        return pulses * .6f + .25f * std::sin(kTau * p);
    });
}

/// A band of noise climbing the harmonic series.
WaveFrame fizz(float t) {
    Partials p;
    TableRandom random(4242);
    const float centre = 3 + 500 * t * t, spread = 4 + centre * .55f;
    p.amplitude[1] = .3f * (1 - t);
    for (size_t k = 1; k < kBands; ++k) {
        const float u = random();
        p.phase[k] = random();
        p.amplitude[k] += bell((static_cast<float>(k) - centre) / spread, 1) * (.2f + u) / std::sqrt(spread) * 1.6f;
    }
    return renderPartials(p);
}

/// Saws stacked in octaves; the weight moves upwards.
WaveFrame sugar(float t) {
    return render([=](float p) {
        float sum = 0;
        for (int k = 0; k < 6; ++k)
            sum += saw(wrap01(p * (1 << k) + k * .11f)) * bell(k - t * 5, .45f);
        return sum + .3f * std::sin(kTau * p) * t;
    });
}

float chipShape(int shape, float p) {
    static constexpr float kPulseWidths[5] = {0, .5f, .25f, .125f, .0625f};
    if (shape == 0) { // stepped triangle
        const float v = p < .5f ? 4 * p - 1 : 3 - 4 * p;
        return std::floor(v * 8) / 8;
    }
    if (shape < 5)
        return p < kPulseWidths[shape] ? .85f : -.85f;
    const int triangle = static_cast<int>((p < .5f ? p * 2 : 2 - p * 2) * 255), ramp = static_cast<int>(p * 255);
    return static_cast<float>(triangle & ramp) / 127.5f - .7f; // two waveforms ANDed, as old sound chips did
}

WaveFrame chip(float t) {
    const Blend b(t, 7);
    if (b.index < 5)
        return render([=](float p) { return lerp(chipShape(b.index, p), chipShape(b.index + 1, p), b.amount); });
    return render([=](float p) {
        const int combined = static_cast<int>(p * 255) ^ static_cast<int>(wrap01(p * 3) * 255);
        return lerp(chipShape(5, p), static_cast<float>(combined) / 127.5f - 1, b.amount);
    });
}

WaveFrame fmBell(float t) {
    const float index = t * 5;
    return render([=](float p) {
        return std::sin(kTau * p + index * std::sin(kTau * 7 * p)) +
               .3f * t * std::sin(kTau * 4 * p + index * .6f * std::sin(kTau * 11 * p));
    });
}

WaveFrame fmGrowl(float t) {
    const float index = t * 7;
    return render([=](float p) {
        const float m = std::sin(kTau * p + 1.2f * t * std::sin(kTau * 3 * p));
        return std::sin(kTau * p + index * m) + .5f * std::sin(kTau * 2 * p + index * 1.3f * m * m);
    });
}

WaveFrame syncSaw(float t) {
    const float ratio = 1 + 9 * t;
    return render([=](float p) { return saw(wrap01(p * ratio)) * (1 - .5f * p * t); });
}

/// Random staircases that get finer with the position.
WaveFrame shards(float t) {
    const Blend b(t, 6);
    float values[2][128];
    for (int set = 0; set < 2; ++set) {
        TableRandom random(static_cast<uint32_t>(777 + 31 * (b.index + set)));
        for (float& v : values[set])
            v = random() * 2 - 1;
    }
    const auto steps0 = static_cast<float>(4 << b.index), steps1 = static_cast<float>(4 << std::min(b.index + 1, 4));
    return render([&](float p) {
        const float a = values[0][static_cast<int>(p * steps0)], c = values[1][static_cast<int>(p * steps1)];
        return lerp(a, c, b.amount) + .4f * std::sin(kTau * p);
    });
}

WaveFrame folder(float t) {
    const float gain = 1 + 11 * t;
    return render([=](float p) { return std::sin(kPi / 2 * gain * (std::sin(kTau * p) + .12f * t)); });
}

/// Vowels of a much smaller mouth.
WaveFrame babble(float t) {
    static constexpr float kVowels[6][3] = {{340, 900, 2700},  {300, 2900, 3700}, {950, 1500, 3300},
                                            {420, 1100, 2900}, {620, 2400, 3400}, {260, 3200, 4100}};
    return renderVowels(kVowels, t, 1.45f, 0.1f);
}

/// Odd harmonics with a travelling notch.
WaveFrame hollow(float t) {
    Partials p;
    const float notch = 1.5f * std::pow(40.0f, t);
    for (int k = 1; k < 400; k += 2) {
        const float cut = 1 - .97f * bell(std::log2(k / notch), 2.5f);
        p.amplitude[static_cast<size_t>(k)] = cut / std::pow(static_cast<float>(k), 1.05f - .35f * t);
    }
    return renderPartials(p);
}

/// A ramp in steps, with teeth.
WaveFrame zipper(float t) {
    const float steps = 2 * std::pow(40.0f, t);
    return render([=](float p) {
        const float stair = std::floor(p * steps) / steps;
        return 1 - 2 * stair - .6f * t * (wrap01(p * steps) - .5f) * 2 + .25f * std::sin(kTau * p);
    });
}

using Generator = WaveFrame (*)(float t);
constexpr Generator kGenerators[] = {shapes,  latex,   bubble, elastic, vowel,  squeak, sheetMetal,
                                     glass,   plastic, fizz,   sugar,   chip,   fmBell, fmGrowl,
                                     syncSaw, shards,  folder, babble,  hollow, zipper};
static_assert(std::size(kGenerators) == kFactoryTables, "one generator per factory table");

/// Removes DC, then matches the RMS level within a peak limit so that morphing does not jump in loudness.
void levelOut(WaveFrame& frame) {
    float mean = 0, peak = 1e-6f, power = 0;
    for (float x : frame)
        mean += x;
    mean /= kFrameSize;
    for (float& x : frame) {
        x -= mean;
        peak = std::max(peak, std::fabs(x));
        power += x * x;
    }
    const float rms = std::sqrt(power / kFrameSize) + 1e-6f, gain = std::min(1.0f / peak, 0.6f / rms);
    for (float& x : frame)
        x *= gain;
}

} // namespace

WaveFrame makeFactoryFrame(int table, float position) {
    WaveFrame frame = kGenerators[table](position);
    levelOut(frame);
    return frame;
}

} // namespace elasto
