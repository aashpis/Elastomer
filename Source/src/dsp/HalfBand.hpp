/**
 * @file HalfBand.hpp
 * @brief Linear-phase 2x up- and downsampling with a 47-tap half-band filter.
 *
 * Every second tap of a half-band filter is zero except the centre one. Splitting the signal into even and odd samples
 * turns the filter into a plain delay plus one contiguous 24-tap dot product, which compilers vectorise well.
 */
#pragma once
#include "Block.hpp"
#include "core/Math.hpp"
#include <array>
#include <cstring>

namespace elasto {

namespace halfband {
inline constexpr int kTaps = 24;               ///< non-zero taps besides the centre
inline constexpr int kCentreDelay = kTaps / 2; ///< delay of the centre tap, in low-rate samples

/// Windowed-sinc taps in time order, scaled to unity gain at DC.
const std::array<float, kTaps>& taps();

/// Dot product with the taps; `x` points at the oldest of kTaps samples.
inline float convolve(const float* x, const float* h) {
    float sums[4] = {};
    for (int i = 0; i < kTaps; i += 4)
        for (int lane = 0; lane < 4; ++lane)
            sums[lane] += x[i + lane] * h[i + lane];
    return (sums[0] + sums[1]) + (sums[2] + sums[3]);
}
} // namespace halfband

/// Halves the sample rate.
class Decimator {
public:
    void reset() {
        early_.fill(0.0f);
        late_.fill(0.0f);
    }

    /// Reads 2n samples, writes n. n must not exceed kChunk.
    void process(const float* in, float* out, int n) {
        using namespace halfband;
        const float* const h = taps().data();
        for (int i = 0; i < n; ++i) {
            early_[static_cast<size_t>(kTaps + i)] = in[2 * i];
            late_[static_cast<size_t>(kTaps + i)] = in[2 * i + 1];
        }
        for (int i = 0; i < n; ++i)
            out[i] = 0.5f * early_[static_cast<size_t>(kTaps + i - kCentreDelay + 1)] +
                     convolve(&late_[static_cast<size_t>(i + 1)], h);
        std::memmove(early_.data(), early_.data() + n, kTaps * sizeof(float));
        std::memmove(late_.data(), late_.data() + n, kTaps * sizeof(float));
    }

private:
    std::array<float, halfband::kTaps + kChunk> early_{}, late_{};
};

/// Doubles the sample rate.
class Interpolator {
public:
    void reset() { history_.fill(0.0f); }

    /// Reads n samples, writes 2n. n must not exceed kChunk.
    void process(const float* in, float* out, int n) {
        using namespace halfband;
        const float* const h = taps().data();
        std::memcpy(history_.data() + kTaps, in, static_cast<size_t>(n) * sizeof(float));
        for (int i = 0; i < n; ++i) {
            out[2 * i] = 2.0f * convolve(&history_[static_cast<size_t>(i + 1)], h);
            out[2 * i + 1] = history_[static_cast<size_t>(kTaps + i - kCentreDelay + 1)];
        }
        std::memmove(history_.data(), history_.data() + n, kTaps * sizeof(float));
    }

private:
    std::array<float, halfband::kTaps + kChunk> history_{};
};

} // namespace elasto
