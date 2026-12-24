#include "Effects.hpp"

namespace elasto {
namespace {

constexpr float kCeiling = 0.74f; ///< level of a fully driven signal at 0 dB output

/// Linear up to the knee, then bends into a ceiling of about 0.98.
float softClip(float x) {
    constexpr float kKnee = 0.6f, kRoom = 0.38f;
    const float level = std::fabs(x);
    const float bent = kKnee + kRoom * fastTanh((level - kKnee) / kRoom);
    return std::copysign(level < kKnee ? level : bent, x);
}

} // namespace

void OutputStage::process(const StereoChunk& audio, float driveDb, float levelDb, float sampleRate) {
    const int n = audio.samples;
    const float driveTo = driveGain_(driveDb, dbToGain), levelTo = kCeiling * levelGain_(levelDb, dbToGain);
    const float driveStep = (driveTo - drive_) / static_cast<float>(n),
                levelStep = (levelTo - level_) / static_cast<float>(n);
    const float dcPole = 1 - 32.0f / sampleRate;
    for (int c = 0; c < 2; ++c) {
        const auto channel = static_cast<size_t>(c);
        float* const x = audio.channel(c);
        float driven[kChunk], fast[kVoiceChunk];
        for (int i = 0; i < n; ++i)
            driven[i] = x[i] * (drive_ + driveStep * static_cast<float>(i + 1));
        up_[channel].process(driven, fast, n);
        for (int i = 0; i < n * kOversampling; ++i)
            fast[i] = softClip(fast[i]);
        down_[channel].process(fast, x, n);
        for (int i = 0; i < n; ++i) {
            const float input = x[i] * (level_ + levelStep * static_cast<float>(i + 1));
            const float output = input - dcInput_[channel] + dcPole * dcOutput_[channel];
            dcInput_[channel] = input;
            dcOutput_[channel] = output + 1e-20f;
            x[i] = std::clamp(output, -1.0f, 1.0f); // nothing leaves the plugin above 0 dBFS
        }
    }
    drive_ = driveTo;
    level_ = levelTo;
}

} // namespace elasto
