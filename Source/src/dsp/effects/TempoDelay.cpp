#include "Effects.hpp"
#include "core/Params.hpp"

namespace elasto {
namespace {
constexpr float kLongestSeconds = 4.0f, kShortestSamples = 32.0f;
constexpr float kInaudible = 1e-6f; ///< -120 dB
} // namespace

void TempoDelay::prepare(float sampleRate) {
    capacity_ = static_cast<int>(sampleRate * (kLongestSeconds + 0.2f));
    for (DelayLine& line : lines_)
        line.allocate(static_cast<size_t>(capacity_));
    reset();
}

void TempoDelay::reset() {
    for (DelayLine& line : lines_)
        line.clear();
    highPass_ = lowPass_ = {};
    lastSend_ = length_ = 0;
    quietFor_ = capacity_;
}

void TempoDelay::process(const StereoChunk& audio, const Settings& s, float sampleRate) {
    const float sendFrom = lastSend_;
    lastSend_ = s.send;
    const bool sending = std::fabs(s.send) > 1e-4f || std::fabs(sendFrom) > 1e-4f;
    if (!sending && quietFor_ >= capacity_)
        return; // nothing goes in and the whole line is silent

    const float target = std::clamp(s.seconds * sampleRate, kShortestSamples, sampleRate * kLongestSeconds);
    if (length_ < kShortestSamples)
        length_ = target;
    const float slide = smoothingCoeff(0.05f, sampleRate); // time changes bend the pitch, like a tape
    const float feedback = s.feedback < 0.5f ? 2 * s.feedback : 1 + (s.feedback - 0.5f) * 0.6f;
    const Svf::Coefficients high(Svf::coefficient(baseHz_(s.base, units::cutoffHz), sampleRate), 1.41f);
    const Svf::Coefficients low(Svf::coefficient(topHz_(std::min(1.0f, s.base + s.width), units::cutoffHz), sampleRate),
                                1.41f);
    const float sendStep = (s.send - sendFrom) / static_cast<float>(audio.samples);

    float loudest = 0;
    for (int i = 0; i < audio.samples; ++i) {
        length_ += (target - length_) * slide;
        const float send = sendFrom + sendStep * static_cast<float>(i + 1), level = std::fabs(send);
        const Pair echo = makePair(lines_[0].read(length_), lines_[1].read(length_));
        const Pair wet = lowPass_.tick(highPass_.tick(echo, high).high, low).low;

        const bool pingPong = send > 0; // everything enters on the left and swaps sides with every repeat
        const float inL = pingPong ? 0.7f * (audio.left[i] + audio.right[i]) : audio.left[i];
        const float inR = pingPong ? 0.0f : audio.right[i];
        const float nextL = fastTanh(inL * level + wet[pingPong ? 1 : 0] * feedback);
        const float nextR = fastTanh(inR * level + wet[pingPong ? 0 : 1] * feedback);
        lines_[0].write(nextL);
        lines_[1].write(nextR);
        loudest = std::max(loudest, std::max(std::fabs(nextL), std::fabs(nextR)));
        audio.left[i] += wet[0];
        audio.right[i] += wet[1];
    }
    quietFor_ = loudest > kInaudible ? 0 : std::min(quietFor_ + audio.samples, capacity_);
}

} // namespace elasto
