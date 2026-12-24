/**
 * @file Svf.hpp
 * @brief State-variable filter (Zavalishin's topology-preserving form), stable under fast modulation.
 */
#pragma once
#include "core/Math.hpp"

namespace elasto {

/**
 * Left and right sample side by side in one SIMD register (GCC/Clang vector extension, works on SSE and NEON).
 * Filtering a pair costs the same as filtering a single float. Lanes 2 and 3 are unused.
 */
typedef float Pair __attribute__((vector_size(16)));

inline Pair makePair(float left, float right) {
    return Pair{left, right, 0.0f, 0.0f};
}

/// Precomputed terms, so the division is shared by every filter with the same settings.
struct SvfCoefficients {
    float g = 0, damping = 0, normalise = 0;

    SvfCoefficients() = default;

    /// `g` comes from coefficient(); `k` is the damping: 2 = no resonance, 0 = self-oscillation.
    SvfCoefficients(float frequency, float k)
        : g(frequency), damping(frequency + k), normalise(1 / (1 + g * damping)) {}
};

/// The filter for one channel (`T` = float) or two (`T` = Pair).
template <class T>
class SvfOf {
public:
    struct Output {
        T low, band, high;
    };

    using Coefficients = SvfCoefficients;

    /// Butterworth damping, the neutral choice for crossovers.
    static constexpr float kFlat = 1.41421356f;

    /// Frequency coefficient for a cutoff in Hz.
    static float coefficient(float hz, float sampleRate) {
        return std::tan(kPi * std::clamp(hz, 5.0f, sampleRate * 0.47f) / sampleRate);
    }

    void reset() { band_ = low_ = T{}; }

    /// Takes over the state of a one-channel filter on every channel.
    void copyFrom(const SvfOf<float>& other) {
        band_ = T{} + other.band_;
        low_ = T{} + other.low_;
    }

    /// Processes one sample.
    Output tick(T x, const Coefficients& c) {
        const T high = (x - c.damping * band_ - low_) * c.normalise;
        const T v = c.g * high, band = v + band_;
        band_ = softLimit(band + v);
        const T u = c.g * band, low = u + low_;
        low_ = low + u;
        return {low, band, high};
    }

private:
    template <class>
    friend class SvfOf;

    /// Lets high resonance sing instead of exploding: beyond the limit the state grows only 0.7 times as fast.
    static T softLimit(T x) {
        const T limit = T{} + 3.0f, over = x - limit, under = x + limit, none{};
        return x - 0.3f * (over > none ? over : none) - 0.3f * (under < none ? under : none);
    }

    T band_{}, low_{};
};

using Svf = SvfOf<float>;
using StereoSvf = SvfOf<Pair>;

} // namespace elasto
