/**
 * @file TransientShaper.cpp
 * @brief Tells the start of a hit from its tail by comparing a fast and a slow envelope, and sets their levels.
 */
#include "SlotEffect.hpp"

namespace elasto {
namespace {

class TransientShaper final : public SlotEffect {
public:
    void prepare(float) override { reset(); }

    void reset() override {
        rising_ = falling_ = {kSilence, kSilence};
        gain_ = 1;
    }

    void process(const StereoChunk& audio, const KnobValues& knobs, const EffectContext& context) override {
        enum { kAttack, kSustain, kSpeed, kOutput };

        constexpr float kMostDb = 18;
        const auto samples = static_cast<float>(audio.samples);
        float peak = 0;
        for (int i = 0; i < audio.samples; ++i)
            peak = std::max(peak, std::max(std::fabs(audio.left[i]), std::fabs(audio.right[i])));
        const float db = std::max(kSilence, 20 * std::log10(peak + 1e-9f));

        // Two envelopes that differ while the level rises, and two that differ while it falls.
        const float speed = speed_(knobs[kSpeed], [](float n) { return 0.004f * std::pow(30.0f, n); }); // 4 .. 120 ms
        const auto follow = [&](float& envelope, float up, float down) {
            envelope += (db - envelope) * smoothingCoeff(db > envelope ? up : down, context.sampleRate, samples);
        };
        follow(rising_.fast, 0.0003f, 0.05f);
        follow(rising_.slow, speed, 0.05f);
        follow(falling_.fast, 0.0003f, speed);
        follow(falling_.slow, 0.0003f, speed * 8);
        const float start = std::clamp(rising_.fast - rising_.slow, 0.0f, kMostDb);
        const float tail = std::clamp(falling_.slow - falling_.fast, 0.0f, kMostDb);

        const float goal = dbToGain(toBipolar(knobs[kAttack]) * start + toBipolar(knobs[kSustain]) * tail +
                                    toBipolar(knobs[kOutput]) * units::kMasterEqDb);
        const float step = (goal - gain_) / samples;
        for (int i = 0; i < audio.samples; ++i) {
            const float gain = gain_ + step * static_cast<float>(i + 1);
            audio.left[i] *= gain;
            audio.right[i] *= gain;
        }
        gain_ = goal;
    }

private:
    static constexpr float kSilence = -80;

    struct Envelopes {
        float fast, slow; ///< dB
    };

    Envelopes rising_{kSilence, kSilence}, falling_{kSilence, kSilence};
    float gain_ = 1;
    Memo speed_;
};

} // namespace

std::unique_ptr<SlotEffect> makeTransientShaper() {
    return std::make_unique<TransientShaper>();
}

} // namespace elasto
