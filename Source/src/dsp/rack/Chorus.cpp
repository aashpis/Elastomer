/**
 * @file Chorus.cpp
 * @brief Up to three copies per side whose delay moves in slow waves.
 */
#include "SlotEffect.hpp"

namespace elasto {
namespace {

class Chorus final : public SlotEffect {
public:
    void prepare(float sampleRate) override {
        for (DelayLine& line : lines_)
            line.allocate(static_cast<size_t>(sampleRate * kLongestSeconds));
        reset();
    }

    void reset() override {
        for (DelayLine& line : lines_)
            line.clear();
        tone_.reset();
        for (auto& side : length_)
            side.fill(-1);
        last_ = {};
    }

    void process(const StereoChunk& audio, const KnobValues& knobs, const EffectContext& context) override {
        enum { kRate, kDepth, kDelay, kWidth, kFeedback, kVoices, kTone };

        constexpr float kMostSway = 0.6f; // of the delay
        const int voices = pickNamed(knobs[kVoices], kMostVoices) + 1;
        const auto samples = static_cast<float>(audio.samples);
        phase_ = wrap01(phase_ + rate_(knobs[kRate], units::flangerHz) * samples / context.sampleRate);

        std::array<std::array<Ramp, kMostVoices>, 2> delays;
        for (size_t side = 0; side < 2; ++side)
            for (int v = 0; v < voices; ++v) {
                const float offset = static_cast<float>(v) / static_cast<float>(voices) +
                                     static_cast<float>(side) * 0.25f * knobs[kWidth];
                const float sway = std::sin(kTau * (phase_ + offset)) * knobs[kDepth] * knobs[kDepth] * kMostSway;
                const float ms = units::chorusMs(knobs[kDelay]) * (1 + sway) + 1.7f * static_cast<float>(v);
                const float goal = std::max(1.0f, ms * 0.001f * context.sampleRate);
                float& length = length_[side][static_cast<size_t>(v)];
                Ramp& ramp = delays[side][static_cast<size_t>(v)];
                ramp.jump(length < 0 ? goal : length);
                length = lerp(ramp.target(), goal, smoothingCoeff(0.01f, context.sampleRate, samples));
                ramp.glide(length, audio.samples);
            }

        const float feedback = toBipolar(knobs[kFeedback]) * 0.9f;
        const float level = 1 / std::sqrt(static_cast<float>(voices));
        const StereoSvf::Coefficients tone(Svf::coefficient(cut_(knobs[kTone], units::cutoffHz), context.sampleRate),
                                           Svf::kFlat);
        for (int i = 0; i < audio.samples; ++i) {
            std::array<float, 2> wet{};
            for (size_t side = 0; side < 2; ++side) {
                lines_[side].write(audio.channel(static_cast<int>(side))[i] + fastTanh(last_[side] * feedback));
                for (int v = 0; v < voices; ++v)
                    wet[side] += lines_[side].read(delays[side][static_cast<size_t>(v)].at(i));
            }
            const Pair y = tone_.tick(makePair(wet[0] * level, wet[1] * level), tone).low;
            last_ = {y[0], y[1]};
            audio.left[i] = y[0];
            audio.right[i] = y[1];
        }
    }

private:
    static constexpr int kMostVoices = 3;
    static constexpr float kLongestSeconds = 0.08f;

    std::array<DelayLine, 2> lines_;
    std::array<std::array<float, kMostVoices>, 2> length_{};
    std::array<float, 2> last_{};
    StereoSvf tone_;
    float phase_ = 0;
    Memo rate_, cut_;
};

} // namespace

std::unique_ptr<SlotEffect> makeChorus() {
    return std::make_unique<Chorus>();
}

} // namespace elasto
