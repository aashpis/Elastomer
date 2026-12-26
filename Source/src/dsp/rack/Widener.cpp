/**
 * @file Widener.cpp
 * @brief Changes the difference between left and right. The sum stays as it is, so nothing is lost in mono.
 */
#include "SlotEffect.hpp"

namespace elasto {
namespace {

class Widener final : public SlotEffect {
public:
    void prepare(float sampleRate) override {
        for (DelayLine& line : lines_)
            line.allocate(static_cast<size_t>(sampleRate * 0.02f));
        reset();
    }

    void reset() override {
        for (DelayLine& line : lines_)
            line.clear();
        highPass_.reset();
        isWarm_ = false;
    }

    void process(const StereoChunk& audio, const KnobValues& knobs, const EffectContext& context) override {
        enum { kWidth, kSpread, kMonoBelow, kBalance };

        static constexpr std::array<float, 2> kDelayMs{7.1f, 11.3f};
        constexpr float kDiffusion = 0.55f, kSpreadLevel = 0.9f, kNoDenormals = 1e-20f;
        const float lean = toBipolar(knobs[kBalance]);
        const std::array<float, 4> goals{2 * knobs[kWidth], knobs[kSpread] * kSpreadLevel, std::min(1.0f, 1 - lean),
                                         std::min(1.0f, 1 + lean)};
        for (size_t i = 0; i < goals.size(); ++i) {
            if (!isWarm_)
                ramps_[i].jump(goals[i]);
            ramps_[i].glide(goals[i], audio.samples);
        }
        isWarm_ = true;
        const Svf::Coefficients low(Svf::coefficient(edge_(knobs[kMonoBelow], units::cutoffHz), context.sampleRate),
                                    Svf::kFlat);
        for (int i = 0; i < audio.samples; ++i) {
            const float middle = 0.5f * (audio.left[i] + audio.right[i]),
                        side = 0.5f * (audio.left[i] - audio.right[i]);
            float blurred = middle + kNoDenormals;
            for (size_t k = 0; k < lines_.size(); ++k) { // all-pass: the same frequencies at other times
                const float late = lines_[k].read(kDelayMs[k] * 0.001f * context.sampleRate);
                const float in = blurred - kDiffusion * late;
                lines_[k].write(in);
                blurred = late + kDiffusion * in;
            }
            const float wide = highPass_.tick(side * ramps_[0].at(i) + blurred * ramps_[1].at(i), low).high;
            audio.left[i] = (middle + wide) * ramps_[2].at(i);
            audio.right[i] = (middle - wide) * ramps_[3].at(i);
        }
    }

private:
    std::array<DelayLine, 2> lines_;
    Svf highPass_;
    std::array<Ramp, 4> ramps_; ///< width, spread, left and right
    bool isWarm_ = false;
    Memo edge_;
};

} // namespace

std::unique_ptr<SlotEffect> makeWidener() {
    return std::make_unique<Widener>();
}

} // namespace elasto
