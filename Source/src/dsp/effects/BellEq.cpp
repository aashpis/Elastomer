#include "Effects.hpp"

namespace elasto {

void BellEq::process(const StereoChunk& audio, float hz, float gainDb, float sampleRate) {
    constexpr float kGlide = 0.5f, kInaudibleDb = 0.05f, kQ = 1.1f;
    gainDb_ += (gainDb - gainDb_) * kGlide;
    hz_ += (hz - hz_) * kGlide;
    if (std::fabs(gainDb_) <= kInaudibleDb)
        return;
    const float a = std::pow(10.0f, gainDb_ / 40), damping = 1.0f / (kQ * a), boost = damping * (a * a - 1);
    const Svf::Coefficients c(Svf::coefficient(hz_, sampleRate), damping);
    for (int i = 0; i < audio.samples; ++i) {
        const Pair band = filter_.tick(makePair(audio.left[i], audio.right[i]), c).band;
        audio.left[i] += boost * band[0];
        audio.right[i] += boost * band[1];
    }
}

} // namespace elasto
