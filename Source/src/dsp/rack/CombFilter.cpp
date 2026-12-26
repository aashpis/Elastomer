/**
 * @file CombFilter.cpp
 * @brief A short feedback delay that rings at a musical pitch.
 */
#include "SlotEffect.hpp"

namespace elasto {
namespace {

class CombFilter final : public SlotEffect {
public:
    void prepare(float sampleRate) override {
        for (Channel& c : channels_)
            c.line.allocate(static_cast<size_t>(sampleRate / kLowestHz) + 8);
        reset();
    }

    void reset() override {
        for (Channel& c : channels_) {
            c.line.clear();
            c.damped = 0;
            c.length = -1;
        }
    }

    void process(const StereoChunk& audio, const KnobValues& knobs, const EffectContext& context) override {
        enum { kTune, kDecay, kBright, kSpread, kShape, kPitch };

        constexpr float kFixedNote = 60, kSpreadSemis = 0.5f, kNoDenormals = 1e-20f;
        const bool hollow = pickNamed(knobs[kShape], 2) == 1, fixed = pickNamed(knobs[kPitch], 2) == 1;
        const float note = (fixed ? kFixedNote : context.pitch) + toBipolar(knobs[kTune]) * units::kSpringSemis;
        const float seconds = seconds_(knobs[kDecay], units::seconds);
        const float bright = bright_(knobs[kBright], [&](float n) {
            return smoothingCoeff(1 / (kTau * units::cutoffHz(n)), context.sampleRate);
        });
        const float lag = (1 - bright) / bright; // samples by which the low-pass delays what goes round
        const auto samples = static_cast<float>(audio.samples);

        for (int side = 0; side < 2; ++side) {
            Channel& c = channels_[static_cast<size_t>(side)];
            const float detune = (side == 0 ? -1.0f : 1.0f) * knobs[kSpread] * kSpreadSemis;
            const float hz = std::max(c.hz(note + detune, noteToHz), kLowestHz);
            // A negative loop rings an octave lower and only on odd harmonics, so it is half as long.
            const float period = context.sampleRate / hz * (hollow ? 0.5f : 1.0f);
            const float goal = std::max(period - 1 - lag, 1.0f); // reading before writing adds one sample
            const float from = c.length < 0 ? goal : c.length;
            c.length = lerp(from, goal, smoothingCoeff(0.004f, context.sampleRate, samples));
            const float step = (c.length - from) / samples;
            const float loop = std::pow(10.0f, -3 * period / (context.sampleRate * seconds)); // -60 dB after `seconds`
            const float gain = std::sqrt(1 - loop * loop);                                    // evens out the loudness
            const float feedback = hollow ? -loop : loop;
            float* const x = audio.channel(side);
            for (int i = 0; i < audio.samples; ++i) {
                c.damped += (c.line.read(from + step * static_cast<float>(i)) - c.damped) * bright + kNoDenormals;
                const float y = std::clamp(x[i] * gain + c.damped * feedback, -4.0f, 4.0f);
                c.line.write(y);
                x[i] = y;
            }
        }
    }

private:
    static constexpr float kLowestHz = 10;

    struct Channel {
        DelayLine line;
        float damped = 0, length = -1;
        Memo hz;
    };

    std::array<Channel, 2> channels_;
    Memo seconds_, bright_;
};

} // namespace

std::unique_ptr<SlotEffect> makeCombFilter() {
    return std::make_unique<CombFilter>();
}

} // namespace elasto
