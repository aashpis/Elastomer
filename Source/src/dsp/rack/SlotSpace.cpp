/**
 * @file SlotSpace.cpp
 * @brief The delay and the reverb of the slots: the built-in effects with settings of their own.
 */
#include "SlotEffect.hpp"

namespace elasto {
namespace {

class SlotDelay final : public SlotEffect {
public:
    void prepare(float sampleRate) override { delay_.prepare(sampleRate); }

    void reset() override { delay_.reset(); }

    void process(const StereoChunk& audio, const KnobValues& knobs, const EffectContext& context) override {
        enum { kFeedback, kLowCut, kHighCut, kSend, kTime, kMode };

        static constexpr std::array<float, 13> kBeats{0.0625f,  0.125f, 1.0f / 6, 0.25f, 1.0f / 3, 0.375f, 0.5f,
                                                      2.0f / 3, 0.75f,  1.0f,     1.5f,  2.0f,     4.0f};
        TempoDelay::Settings s;
        s.send = pickNamed(knobs[kMode], 2) == 1 ? knobs[kSend] : -knobs[kSend];
        s.seconds = kBeats[static_cast<size_t>(pickNamed(knobs[kTime], kBeats.size()))] * 60 / context.bpm;
        s.feedback = knobs[kFeedback];
        s.base = knobs[kLowCut];
        s.width = std::max(0.0f, knobs[kHighCut] - knobs[kLowCut]);
        delay_.process(audio, s, context.sampleRate); // adds the echoes, so Mix sets their level
    }

private:
    TempoDelay delay_;
};

class SlotReverb final : public SlotEffect {
public:
    void prepare(float sampleRate) override {
        reverb_.prepare(sampleRate);
        for (DelayLine& line : lines_)
            line.allocate(static_cast<size_t>(sampleRate * (units::kPreDelayMs * 0.001f + 0.01f)));
        reset();
    }

    void reset() override {
        reverb_.reset();
        for (DelayLine& line : lines_)
            line.clear();
        lowCut_.reset();
        highCut_.reset();
        gap_ = -1;
    }

    void process(const StereoChunk& audio, const KnobValues& knobs, const EffectContext& context) override {
        enum { kSize, kDecay, kLowCut, kHighCut, kPreDelay };

        // What the built-in reverb leaves of the dry sound and adds of the room when it is fully mixed in.
        constexpr float kDry = 0.4f, kWet = 0.8f;
        const float goal = knobs[kPreDelay] * units::kPreDelayMs * 0.001f * context.sampleRate;
        const float from = gap_ < 0 ? goal : gap_;
        gap_ = lerp(from, goal, smoothingCoeff(0.03f, context.sampleRate, static_cast<float>(audio.samples)));
        const float step = (gap_ - from) / static_cast<float>(audio.samples);

        std::array<std::array<float, kChunk>, 2> late, room;
        for (size_t side = 0; side < 2; ++side)
            for (int i = 0; i < audio.samples; ++i) {
                lines_[side].write(audio.channel(static_cast<int>(side))[i]);
                late[side][static_cast<size_t>(i)] = room[side][static_cast<size_t>(i)] =
                    lines_[side].read(from + step * static_cast<float>(i));
            }
        reverb_.process({room[0].data(), room[1].data(), audio.samples}, 1, knobs[kSize], knobs[kDecay],
                        context.sampleRate);

        const StereoSvf::Coefficients low(Svf::coefficient(low_(knobs[kLowCut], units::cutoffHz), context.sampleRate),
                                          Svf::kFlat);
        const StereoSvf::Coefficients high(
            Svf::coefficient(high_(knobs[kHighCut], units::cutoffHz), context.sampleRate), Svf::kFlat);
        for (size_t i = 0; i < static_cast<size_t>(audio.samples); ++i) {
            const Pair wet = makePair(room[0][i] - kDry * late[0][i], room[1][i] - kDry * late[1][i]) / kWet;
            const Pair y = highCut_.tick(lowCut_.tick(wet, low).high, high).low;
            audio.left[i] = audio.left[i] * kDry + y[0] * kWet;
            audio.right[i] = audio.right[i] * kDry + y[1] * kWet;
        }
    }

private:
    Reverb reverb_;
    std::array<DelayLine, 2> lines_;
    StereoSvf lowCut_, highCut_;
    float gap_ = -1; ///< pre-delay in samples
    Memo low_, high_;
};

} // namespace

std::unique_ptr<SlotEffect> makeSlotDelay() {
    return std::make_unique<SlotDelay>();
}

std::unique_ptr<SlotEffect> makeSlotReverb() {
    return std::make_unique<SlotReverb>();
}

} // namespace elasto
