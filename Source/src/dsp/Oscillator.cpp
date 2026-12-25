#include "Oscillator.hpp"
#include "core/Math.hpp"
#include "core/Params.hpp"
#include <type_traits>

namespace elasto {
namespace {

constexpr float kAlmostOne = 0.99999f;
constexpr float kDigitalSteps = 512.0f, kDigitalBits = 12.0f;
constexpr float kBitsOff = 0.004f;

/// How much faster than the plain wave a warp runs through the table, which decides how many harmonics are safe.
float stretchOf(Warp warp, float w) {
    switch (warp) {
    case Warp::Sync:
        return 1 + 7 * w * w + 2 * w;
    case Warp::Formant:
        return 1 + 11 * w;
    case Warp::Bend:
        return std::min(0.5f / (0.5f - 0.485f * w), 6.0f);
    case Warp::Squeeze:
        return std::min(1 / (1 - 0.96f * w), 8.0f);
    case Warp::Mirror:
        return 1 + w;
    default:
        return 1;
    }
}

/// Richest mip level whose top harmonic folds back above the audible range once the voice is downsampled.
int chooseLevel(const OscillatorSetup& setup) {
    if (setup.digital)
        return 0;
    const float limit = 0.75f / (setup.highestStep * stretchOf(setup.warp, setup.highestWarp));
    int level = 0;
    while (level < kMipLevels - 1 && static_cast<float>(Wavetable::harmonicsAt(level)) > limit)
        ++level;
    return level;
}

/// Truncation that compilers can vectorise without SSE4; only valid for x >= 0.
inline float truncate(float x) {
    return static_cast<float>(static_cast<int>(x));
}

/// floor() for the small numbers used here, vectorisable like truncate().
inline float quickFloor(float x) {
    const float t = truncate(x);
    return t - (x < t ? 1.0f : 0.0f);
}

/// Bends the phase. `gain` receives the window of the Formant warp.
template <Warp kWarp>
inline float warpPhase(float phase, float w, [[maybe_unused]] float partner, [[maybe_unused]] float& gain) {
    if constexpr (kWarp == Warp::Sync) {
        phase *= 1 + 7 * w * w + 2 * w;
        phase -= truncate(phase);
    } else if constexpr (kWarp == Warp::Formant) {
        // Restarts like Sync, but under a window, so the ear hears a vowel-like resonance instead of an edge.
        const float centred = 2 * phase - 1, fadeIn = std::min(w * 50, 1.0f);
        gain = (1 - fadeIn * centred * centred) * (1 + 0.4f * w);
        phase *= 1 + 11 * w;
        phase -= truncate(phase);
    } else if constexpr (kWarp == Warp::Bend) {
        const float knee = 0.5f - 0.485f * w;
        const float first = 0.5f * phase / knee, second = 0.5f + 0.5f * (phase - knee) / (1 - knee);
        phase = phase < knee ? first : second;
    } else if constexpr (kWarp == Warp::Squeeze) {
        phase = phase / (1 - 0.96f * w);
    } else if constexpr (kWarp == Warp::Mirror) {
        phase += (1 - std::fabs(2 * phase - 1) - phase) * w;
    } else if constexpr (kWarp == Warp::Steps) {
        const float smoothness = 1 - w, steps = 3 + 125 * smoothness * smoothness * smoothness;
        phase = w > 0.002f ? truncate(phase * steps) / steps : phase;
    } else if constexpr (kWarp == Warp::FM) {
        phase += partner * w * w * 2.5f;
        phase -= quickFloor(phase);
    }
    phase = phase > 0.0f ? phase : 0.0f;
    return phase < kAlmostOne ? phase : kAlmostOne;
}

/// Bends the output, for the warps that work on level instead of phase.
template <Warp kWarp>
inline float warpOutput(float y, float w, [[maybe_unused]] float partner) {
    if constexpr (kWarp == Warp::Fold) {
        const float wet = std::min(1.0f, w * 8);
        y = y * (1 - wet) + std::sin(kPi / 2 * y * (1 + 9 * w * w)) * wet;
    } else if constexpr (kWarp == Warp::Ring) {
        y += (y * partner * 1.6f - y) * w;
    }
    return y;
}

/// Calls `f` with the warp as a compile-time constant.
template <class F>
auto withWarp(Warp warp, F&& f) {
    switch (warp) {
    case Warp::Sync:
        return f(std::integral_constant<Warp, Warp::Sync>{});
    case Warp::Formant:
        return f(std::integral_constant<Warp, Warp::Formant>{});
    case Warp::Bend:
        return f(std::integral_constant<Warp, Warp::Bend>{});
    case Warp::Squeeze:
        return f(std::integral_constant<Warp, Warp::Squeeze>{});
    case Warp::Mirror:
        return f(std::integral_constant<Warp, Warp::Mirror>{});
    case Warp::Steps:
        return f(std::integral_constant<Warp, Warp::Steps>{});
    case Warp::Fold:
        return f(std::integral_constant<Warp, Warp::Fold>{});
    case Warp::FM:
        return f(std::integral_constant<Warp, Warp::FM>{});
    case Warp::Ring:
        return f(std::integral_constant<Warp, Warp::Ring>{});
    case Warp::Off:
        break;
    }
    return f(std::integral_constant<Warp, Warp::Off>{});
}

} // namespace

Oscillator::Oscillator(const OscillatorSetup& setup, int samples) : setup_(setup), samples_(samples) {
    const int level = chooseLevel(setup);
    frames_ = setup.table->frame(level, 0);
    stride_ = Wavetable::sizeAt(level) + 1;
    size_ = static_cast<float>(Wavetable::sizeAt(level));

    const bool reduced = setup.bits >= kBitsOff;
    if (reduced || setup.digital) {
        quantiseUp_ = std::pow(2.0f, (reduced ? units::bitDepth(setup.bits) : kDigitalBits) - 1);
        quantiseDown_ = 1 / quantiseUp_;
    }

    float elapsed = 0;
    for (int i = 0; i < samples; ++i) {
        elapsed_[i] = elapsed += setup.step.at(i);
        amount_[i] = setup.amount.at(i);
        const float place = setup.position.at(i) * (kFrames - 1);
        const int frame = std::min(static_cast<int>(place), kFrames - 2);
        frameOffset_[i] = frame * stride_;
        frameMix_[i] = place - static_cast<float>(frame);
    }
}

float Oscillator::reduceBits(float y) const {
    return quantiseUp_ > 0 ? std::floor(y * quantiseUp_ + 0.5f) * quantiseDown_ : y;
}

template <Warp kWarp>
void Oscillator::renderWarp(float& phaseRef, float detune, const float* partner, float* out) const {
    const int n = samples_;
    const float start = phaseRef, size = size_;
    float phase[kVoiceChunk] = {}, gain[kVoiceChunk], along[kVoiceChunk];
    int index[kVoiceChunk];
    float a0[kVoiceChunk], a1[kVoiceChunk], b0[kVoiceChunk], b1[kVoiceChunk];
    const auto partnerAt = [&](int i) { return needsPartner(kWarp) ? partner[i] : 0.0f; };

    for (int i = 0; i < n; ++i) {
        const float p = start + elapsed_[i] * detune;
        phase[i] = p - truncate(p);
    }
    phaseRef = phase[n - 1];
    for (int i = 0; i < n; ++i) {
        gain[i] = 1;
        phase[i] = warpPhase<kWarp>(phase[i], amount_[i], partnerAt(i), gain[i]);
    }
    if (setup_.digital)
        for (int i = 0; i < n; ++i)
            phase[i] = truncate(phase[i] * kDigitalSteps) / kDigitalSteps;
    for (int i = 0; i < n; ++i) {
        const float x = phase[i] * size;
        index[i] = static_cast<int>(x);
        along[i] = x - static_cast<float>(index[i]);
        index[i] += frameOffset_[i];
    }
    for (int i = 0; i < n; ++i) { // the only pass that has to go one by one
        const float* const wave = frames_ + index[i];
        a0[i] = wave[0];
        a1[i] = wave[1];
        b0[i] = wave[stride_];
        b1[i] = wave[stride_ + 1];
    }
    for (int i = 0; i < n; ++i) {
        const float low = a0[i] + (a1[i] - a0[i]) * along[i], high = b0[i] + (b1[i] - b0[i]) * along[i];
        out[i] = (low + (high - low) * frameMix_[i]) * gain[i];
    }
    if constexpr (kWarp == Warp::Fold || kWarp == Warp::Ring)
        for (int i = 0; i < n; ++i)
            out[i] = warpOutput<kWarp>(out[i], amount_[i], partnerAt(i));
    if (quantiseUp_ > 0)
        for (int i = 0; i < n; ++i)
            out[i] = reduceBits(out[i]);
}

void Oscillator::render(float& phase, float detune, const float* partner, float* out) const {
    withWarp(setup_.warp, [&](auto warp) { renderWarp<warp()>(phase, detune, partner, out); });
}

float Oscillator::sample(float phase, float position, float amount, float partner) const {
    return withWarp(setup_.warp, [&](auto warp) {
        float gain = 1;
        phase = warpPhase<warp()>(phase, amount, partner, gain);
        if (setup_.digital)
            phase = truncate(phase * kDigitalSteps) / kDigitalSteps;
        const float place = position * (kFrames - 1), x = phase * size_;
        const int frame = std::min(static_cast<int>(place), kFrames - 2), i = static_cast<int>(x);
        const float* const wave = frames_ + frame * stride_ + i;
        const float along = x - static_cast<float>(i);
        const float low = lerp(wave[0], wave[1], along), high = lerp(wave[stride_], wave[stride_ + 1], along);
        const float y = lerp(low, high, place - static_cast<float>(frame)) * gain;
        return reduceBits(warpOutput<warp()>(y, amount, partner));
    });
}

void previewWave(const OscillatorSetup& setup, float position, float amount, const Wavetable& partner,
                 float partnerPosition, float* out, int points) {
    OscillatorSetup still = setup;
    still.highestStep = 0.001f; // a low note: plenty of harmonics, still smooth on screen
    const Oscillator oscillator(still, 0);
    constexpr int kPartnerLevel = 3;
    const float* const partnerWave =
        partner.frame(kPartnerLevel, static_cast<int>(std::clamp(partnerPosition, 0.0f, 1.0f) * (kFrames - 1)));
    for (int i = 0; i < points; ++i) {
        const float phase = static_cast<float>(i) / static_cast<float>(points);
        const float other = partnerWave[static_cast<int>(phase * Wavetable::sizeAt(kPartnerLevel))];
        out[i] = oscillator.sample(phase, std::clamp(position, 0.0f, 1.0f), std::clamp(amount, 0.0f, 1.0f), other);
    }
}

} // namespace elasto
