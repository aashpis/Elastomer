/**
 * @file Phaser.cpp
 * @brief A chain of first-order all-pass filters. Mixed with the dry sound, their phase shifts become notches.
 */
#include "SlotEffect.hpp"

namespace elasto {
namespace {

class Phaser final : public SlotEffect {
public:
    void prepare(float) override { reset(); }

    void reset() override {
        for (Channel& c : channels_)
            c = {};
    }

    void process(const StereoChunk& audio, const KnobValues& knobs, const EffectContext& context) override {
        enum { kRate, kDepth, kCenter, kFeedback, kStereo, kStages };

        static constexpr std::array<int, 4> kStageCounts{4, 6, 8, 12};
        constexpr float kMostSweep = 0.3f; // of the logarithmic range from 20 Hz to 20 kHz, both ways
        const int stages = kStageCounts[static_cast<size_t>(pickNamed(knobs[kStages], kStageCounts.size()))];
        const float feedback = toBipolar(knobs[kFeedback]) * 0.92f;
        const auto samples = static_cast<float>(audio.samples);
        phase_ = wrap01(phase_ + rate_(knobs[kRate], units::flangerHz) * samples / context.sampleRate);

        for (size_t side = 0; side < 2; ++side) {
            Channel& c = channels_[side];
            const float wave = std::sin(kTau * (phase_ + static_cast<float>(side) * 0.5f * knobs[kStereo]));
            const float place = std::clamp(knobs[kCenter] + wave * knobs[kDepth] * kMostSweep, 0.0f, 1.0f);
            const float g = Svf::coefficient(units::cutoffHz(place), context.sampleRate), goal = (g - 1) / (g + 1);
            if (!c.isWarm)
                c.coefficient.jump(goal);
            c.isWarm = true;
            c.coefficient.glide(goal, audio.samples);
            float* const x = audio.channel(static_cast<int>(side));
            for (int i = 0; i < audio.samples; ++i) {
                const float a = c.coefficient.at(i);
                float y = x[i] + fastTanh(c.last * feedback);
                for (int s = 0; s < stages; ++s) {
                    float& z = c.state[static_cast<size_t>(s)];
                    const float out = a * y + z;
                    z = y - a * out;
                    y = out;
                }
                c.last = y;
                x[i] = y;
            }
        }
    }

private:
    struct Channel {
        std::array<float, 12> state{};
        float last = 0;
        Ramp coefficient;
        bool isWarm = false;
    };

    std::array<Channel, 2> channels_;
    float phase_ = 0;
    Memo rate_;
};

} // namespace

std::unique_ptr<SlotEffect> makePhaser() {
    return std::make_unique<Phaser>();
}

} // namespace elasto
