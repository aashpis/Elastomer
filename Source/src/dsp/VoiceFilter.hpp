/**
 * @file VoiceFilter.hpp
 * @brief The voice's high-pass into low-pass, 12 or 24 dB, on one or two channels.
 */
#pragma once
#include "Block.hpp"
#include "Svf.hpp"
#include <array>

namespace elasto {

class VoiceFilter {
public:
    Ramp highPass, highPassDamping, lowPass, lowPassDamping; ///< coefficients for the current chunk

    void reset() {
        mono_ = {};
        stereo_ = {};
    }

    /// Hands the state of a mono voice over to both sides before it continues in stereo.
    void switchToStereo();

    /// Filters `samples` samples in place. `right` is null for a mono voice.
    void process(float* left, float* right, int samples, bool steep);

private:
    template <class T>
    struct Stages {
        std::array<SvfOf<T>, 2> high, low;
    };

    template <bool kSteep, class T, class Load, class Store>
    void run(Stages<T>& state, int samples, Load&& load, Store&& store) const;

    Stages<float> mono_;
    Stages<Pair> stereo_;
};

} // namespace elasto
