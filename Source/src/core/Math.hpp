/**
 * @file Math.hpp
 * @brief Small numeric helpers shared by every module. Header-only, allocation-free.
 */
#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <limits>

namespace elasto {

inline constexpr float kPi = 3.14159265358979f;
inline constexpr float kTau = 6.28318530717959f;

inline float dbToGain(float db) {
    return std::pow(10.0f, db * 0.05f);
}

inline float lerp(float a, float b, float t) {
    return a + (b - a) * t;
}

/// Fractional part, also for negative input.
inline float wrap01(float x) {
    return x - std::floor(x);
}

/// Maps a normalised 0..1 value to -1..1.
inline float toBipolar(float n) {
    return 2.0f * n - 1.0f;
}

/// Frequency in Hz of a (fractional) MIDI note.
inline float noteToHz(float note) {
    return 440.0f * std::pow(2.0f, (note - 69.0f) / 12.0f);
}

/// Rational tanh approximation, accurate to about 1e-4 and clamped where it would diverge.
inline float fastTanh(float x) {
    x = std::clamp(x, -4.97f, 4.97f);
    const float s = x * x;
    return x * (135135 + s * (17325 + s * (378 + s))) / (135135 + s * (62370 + s * (3150 + s * 28)));
}

/// Coefficient of a one-pole smoother that covers `seconds` as its time constant over `samples` steps.
inline float smoothingCoeff(float seconds, float sampleRate, float samples = 1.0f) {
    return 1.0f - std::exp(-samples / (seconds * sampleRate));
}

/// xorshift32 white noise in -1..1. Deterministic, so renders are repeatable.
class Noise {
public:
    explicit Noise(uint32_t seed = 0x9E3779B9u) : state_(seed ? seed : 1u) {}

    float operator()() {
        state_ ^= state_ << 13;
        state_ ^= state_ >> 17;
        state_ ^= state_ << 5;
        return static_cast<float>(static_cast<int32_t>(state_)) * 4.656612e-10f;
    }

private:
    uint32_t state_;
};

/**
 * Remembers the last input and output of an expensive mapping such as pow() or exp().
 *
 * Most parameters stand still most of the time, so the control loop would otherwise recompute the same
 * transcendental functions thousands of times per second. The result is bit-identical to calling `f` directly.
 */
class Memo {
public:
    template <class F>
    float operator()(float x, F&& f) {
        if (x != input_) {
            input_ = x;
            output_ = f(x);
        }
        return output_;
    }

private:
    float input_ = std::numeric_limits<float>::quiet_NaN(); // never equal to anything, forces the first call
    float output_ = 0.0f;
};

} // namespace elasto
