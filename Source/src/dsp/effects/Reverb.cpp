#include "Effects.hpp"

namespace elasto {
namespace {
constexpr float kLineMs[8] = {29.7f, 37.1f, 41.1f, 43.7f, 53.3f, 59.9f, 67.1f, 73.9f};
constexpr float kDiffuserMs[4] = {3.1f, 4.7f, 3.7f, 5.3f};
constexpr float kDiffusion = 0.6f, kBrightnessHz = 9500.0f;
constexpr float kNoDenormals = 1e-20f;
} // namespace

void Reverb::prepare(float sampleRate) {
    for (DelayLine& line : lines_)
        line.allocate(static_cast<size_t>(sampleRate * 0.2f));
    for (DelayLine& line : diffusers_)
        line.allocate(static_cast<size_t>(sampleRate * 0.02f));
    reset();
}

void Reverb::reset() {
    for (DelayLine& line : lines_)
        line.clear();
    for (DelayLine& line : diffusers_)
        line.clear();
    damped_ = {};
    lastMix_ = 0;
}

void Reverb::process(const StereoChunk& audio, float mix, float size, float decay, float sampleRate) {
    constexpr float kOff = 0.001f;
    const float from = lastMix_;
    lastMix_ = mix;
    if (mix <= kOff && from <= 0)
        return;

    const float targetSize = 0.035f * std::pow(52.0f, size);
    if (size != gainSize_ || decay != gainDecay_) {
        gainSize_ = size;
        gainDecay_ = decay;
        const float seconds = 0.12f * std::pow(110.0f, decay);
        for (size_t i = 0; i < kLines; ++i)
            gains_[i] = std::pow(10.0f, -3.0f * kLineMs[i] * 0.001f * targetSize / seconds);
    }
    const float brightness = std::clamp(smoothingCoeff(1 / (kTau * kBrightnessHz), sampleRate), 0.0f, 1.0f);
    const float msToSamples = 0.001f * sampleRate;
    const float mixStep = (mix - from) / static_cast<float>(audio.samples);

    for (int s = 0; s < audio.samples; ++s) {
        size_ += (targetSize - size_) * 0.0006f;
        const float m = from + mixStep * static_cast<float>(s);
        float x[2] = {audio.left[s], audio.right[s]};

        for (size_t k = 0; k < kDiffusers; ++k) {
            const float z = diffusers_[k].read(kDiffuserMs[k] * msToSamples * std::min(1.0f, size_) + 1);
            const float v = x[k & 1] - kDiffusion * z;
            diffusers_[k].write(v);
            x[k & 1] = z + kDiffusion * v;
        }

        float o[kLines];
        for (size_t i = 0; i < kLines; ++i) {
            damped_[i] += brightness * (lines_[i].read(std::max(2.0f, kLineMs[i] * msToSamples * size_)) - damped_[i]);
            damped_[i] += kNoDenormals;
            o[i] = damped_[i];
        }
        const float wetL = o[0] - o[2] + o[4] - o[6], wetR = o[1] - o[3] + o[5] - o[7];

        // Hadamard matrix: spreads every line's energy evenly over all lines.
        for (size_t half = 1; half < kLines; half <<= 1)
            for (size_t block = 0; block < kLines; block += 2 * half)
                for (size_t j = block; j < block + half; ++j) {
                    const float a = o[j], b = o[j + half];
                    o[j] = a + b;
                    o[j + half] = a - b;
                }
        for (size_t i = 0; i < kLines; ++i)
            lines_[i].write(std::clamp(o[i] * 0.35355339f * gains_[i] + x[i & 1] * 0.5f, -4.0f, 4.0f));

        audio.left[s] = audio.left[s] * (1 - m * 0.6f) + wetL * m * 0.8f;
        audio.right[s] = audio.right[s] * (1 - m * 0.6f) + wetR * m * 0.8f;
    }
}

} // namespace elasto
