#include "Effects.hpp"
#include "core/Params.hpp"

namespace elasto {
namespace {
constexpr float kShortestMs = 0.25f, kSweepMs = 7.5f;
constexpr float kStereoOffset = 0.23f; ///< phase lead of the right side, in cycles
} // namespace

void Flanger::prepare(float sampleRate) {
    for (DelayLine& line : lines_)
        line.allocate(static_cast<size_t>(sampleRate * 0.03f));
    reset();
}

void Flanger::reset() {
    for (DelayLine& line : lines_)
        line.clear();
    lastMix_ = 0;
}

void Flanger::process(const StereoChunk& audio, float mix, float rateKnob, float depth, float feedback,
                      float sampleRate) {
    constexpr float kOff = 0.001f;
    const float from = lastMix_;
    lastMix_ = mix;
    if (mix <= kOff && from <= kOff)
        return;
    const float phaseStep = rate_(rateKnob, units::flangerHz) / sampleRate;
    const float mixStep = (mix - from) / static_cast<float>(audio.samples);
    for (int i = 0; i < audio.samples; ++i) {
        phase_ += phaseStep;
        phase_ -= phase_ >= 1 ? 1.0f : 0.0f;
        const float m = from + mixStep * static_cast<float>(i + 1);
        for (int c = 0; c < 2; ++c) {
            float& x = audio.channel(c)[i];
            DelayLine& line = lines_[static_cast<size_t>(c)];
            float phase = phase_ + static_cast<float>(c) * kStereoOffset;
            phase -= phase >= 1 ? 1.0f : 0.0f;
            const float triangle = 1 - std::fabs(2 * phase - 1);
            const float ms = kShortestMs + kSweepMs * depth * triangle * triangle;
            const float wet = line.read(std::max(1.0f, ms * 0.001f * sampleRate));
            line.write(fastTanh(x + wet * feedback));
            x = x * (1 - 0.35f * m) + wet * m * 0.85f;
        }
    }
}

} // namespace elasto
