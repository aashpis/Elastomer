/**
 * @file FrequencyShifter.cpp
 * @brief Single-sideband modulation: two all-pass chains give a signal and its copy turned by 90 degrees.
 */
#include "SlotEffect.hpp"
#include <utility>

namespace elasto {
namespace {

/// y[n] = a * (x[n] + y[n-2]) - x[n-2], four times.
class HalfOfHilbert {
public:
    explicit constexpr HalfOfHilbert(const std::array<float, 4>& roots) : roots_(roots) {}

    void reset() { stages_ = {}; }

    float tick(float x) {
        for (size_t i = 0; i < stages_.size(); ++i) {
            Stage& s = stages_[i];
            const float y = roots_[i] * roots_[i] * (x + s.y2) - s.x2;
            s.x2 = s.x1;
            s.x1 = x;
            s.y2 = s.y1;
            s.y1 = y;
            x = y;
        }
        return x;
    }

private:
    struct Stage {
        float x1 = 0, x2 = 0, y1 = 0, y2 = 0;
    };

    std::array<float, 4> roots_;
    std::array<Stage, 4> stages_{};
};

class FrequencyShifter final : public SlotEffect {
public:
    void prepare(float sampleRate) override {
        for (Channel& c : channels_)
            c.line.allocate(static_cast<size_t>(sampleRate * (units::kPreDelayMs * 0.001f + 0.01f)));
        reset();
    }

    void reset() override {
        for (Channel& c : channels_) {
            c.real.reset();
            c.imaginary.reset();
            c.line.clear();
            c.late = c.phase = 0;
        }
        delay_ = -1;
    }

    void process(const StereoChunk& audio, const KnobValues& knobs, const EffectContext& context) override {
        enum { kShift, kFeedback, kDelay, kSpread };

        constexpr float kMostFeedback = 0.95f, kNoDenormals = 1e-20f;
        const float shift = units::shiftHz(knobs[kShift]);
        const float feedback = knobs[kFeedback] * kMostFeedback;
        const float delayTo = std::max(1.0f, knobs[kDelay] * units::kPreDelayMs * 0.001f * context.sampleRate);
        const float delayFrom = delay_ < 0 ? delayTo : delay_;
        delay_ = lerp(delayFrom, delayTo, smoothingCoeff(0.03f, context.sampleRate, static_cast<float>(audio.samples)));
        const float delayStep = (delay_ - delayFrom) / static_cast<float>(audio.samples);

        for (int side = 0; side < 2; ++side) {
            Channel& c = channels_[static_cast<size_t>(side)];
            const float hz = side == 0 ? shift : shift * (1 - 2 * knobs[kSpread]);
            const float turn = kTau * hz / context.sampleRate, turnCos = std::cos(turn), turnSin = std::sin(turn);
            float cosine = std::cos(kTau * c.phase), sine = std::sin(kTau * c.phase);
            float* const x = audio.channel(side);
            for (int i = 0; i < audio.samples; ++i) {
                const float echo = c.line.read(delayFrom + delayStep * static_cast<float>(i));
                const float in = x[i] + fastTanh(echo * feedback) + kNoDenormals;
                const float real = std::exchange(c.late, c.real.tick(in)); // this branch runs one sample ahead
                const float imaginary = c.imaginary.tick(in);
                x[i] = real * cosine + imaginary * sine;
                c.line.write(x[i]);
                const float next = cosine * turnCos - sine * turnSin;
                sine = sine * turnCos + cosine * turnSin;
                cosine = next;
            }
            c.phase = wrap01(c.phase + hz * static_cast<float>(audio.samples) / context.sampleRate);
        }
    }

private:
    struct Channel {
        // Widely used coefficients by Olli Niemitalo: 90 degrees apart from 20 Hz to almost half the sample rate.
        HalfOfHilbert real{{0.6923878f, 0.9360654322959f, 0.9882295226860f, 0.9987488452737f}};
        HalfOfHilbert imaginary{{0.4021921162426f, 0.8561710882420f, 0.9722909545651f, 0.9952884791278f}};
        float late = 0;
        float phase = 0;
        DelayLine line;
    };

    std::array<Channel, 2> channels_;
    float delay_ = -1; ///< samples
};

} // namespace

std::unique_ptr<SlotEffect> makeFrequencyShifter() {
    return std::make_unique<FrequencyShifter>();
}

} // namespace elasto
