#include "Effects.hpp"
#include "core/Params.hpp"

namespace elasto {

void SampleRateReducer::process(const StereoChunk& audio, float amount, float sampleRate) {
    constexpr float kOff = 0.004f;
    if (amount <= kOff)
        return;
    const float step = rate_(amount, units::reducedRateHz) / sampleRate;
    for (int i = 0; i < audio.samples; ++i) {
        phase_ += step;
        if (phase_ >= 1) {
            phase_ = wrap01(phase_);
            held_ = {audio.left[i], audio.right[i]};
        }
        audio.left[i] = held_[0];
        audio.right[i] = held_[1];
    }
}

} // namespace elasto
