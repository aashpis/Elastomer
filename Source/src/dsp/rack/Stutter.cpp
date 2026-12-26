/**
 * @file Stutter.cpp
 * @brief Records a slice of the sound and repeats it in time with the song.
 */
#include "SlotEffect.hpp"
#include <vector>

namespace elasto {
namespace {

/**
 * Time is divided into rounds of `repeats` slices. The first slice of a round passes through and is recorded, the
 * others play the recording. If the song begins inside a round, the next slice is recorded instead.
 *
 * Rounds are aligned with the song. If the effect is switched on by its Active knob, a round starts at that moment
 * instead, so that a step with a lock repeats exactly itself.
 */
class Stutter final : public SlotEffect {
public:
    void prepare(float sampleRate) override {
        constexpr float kLongestSlice = 3.0f; // seconds: a quarter note at 20 bpm
        for (std::vector<float>& tape : tape_)
            tape.assign(static_cast<size_t>(sampleRate * kLongestSlice), 0.0f);
        reset();
    }

    void reset() override {
        recorded_ = 0;
        slice_ = first_ = kNoSlice;
        origin_ = 0;
        wasActive_ = false;
        isFresh_ = true;
    }

    void process(const StereoChunk& audio, const KnobValues& knobs, const EffectContext& context) override {
        enum { kSlice, kRepeats, kFade, kPitch, kGate, kActive };

        static constexpr std::array<double, 7> kSliceBeats{1.0, 0.5, 1.0 / 3, 0.25, 1.0 / 6, 0.125, 0.0625};
        static constexpr std::array<int, 5> kRounds{2, 4, 8, 16, 1 << 30}; // the last one holds on for ever
        constexpr double kJump = 0.05;
        constexpr double kLateStart = 0.1; ///< a slice that has gone further than this is not worth recording

        const double step = static_cast<double>(context.bpm) / (60.0 * static_cast<double>(context.sampleRate));
        if (context.beat >= 0) {
            if (std::fabs(context.beat - beat_) > kJump)
                isFresh_ = true; // the song position was moved
            beat_ = context.beat;
        }
        const bool active = pickNamed(knobs[kActive], 2) == 1;
        const double length = kSliceBeats[static_cast<size_t>(pickNamed(knobs[kSlice], kSliceBeats.size()))];
        const int round = kRounds[static_cast<size_t>(pickNamed(knobs[kRepeats], kRounds.size()))];
        if (active && (!wasActive_ || isFresh_)) {
            origin_ = isFresh_ ? 0 : beat_;
            slice_ = kNoSlice;
            recorded_ = 0;
        }
        wasActive_ = active;
        isFresh_ = false;
        if (!active) {
            beat_ += step * audio.samples;
            return;
        }

        const double samplesPerBeat = 1 / step;
        const float speedPerRepeat = toBipolar(knobs[kPitch]) * units::kFormantSemis / 12;
        for (int i = 0; i < audio.samples; ++i, beat_ += step) {
            const double slices = std::floor((beat_ - origin_) / length + 1e-9);
            const auto slice = static_cast<int64_t>(slices);
            const auto place = static_cast<int>(((slice % round) + round) % round);
            const double inside = (beat_ - origin_) - slices * length;
            if (slice != slice_) {
                const bool begins = slice_ != kNoSlice || inside < kLateStart * length;
                slice_ = slice;
                if (place == 0 || (begins && recorded_ == 0)) {
                    first_ = begins ? slice : kNoSlice;
                    recorded_ = std::min(static_cast<size_t>(inside * samplesPerBeat), tape_[0].size());
                    for (std::vector<float>& tape : tape_)
                        std::fill_n(tape.begin(), recorded_, 0.0f);
                }
                const auto repeat = static_cast<int>(std::min<int64_t>(slice - first_, 1000));
                level_ = std::pow(1 - 0.8f * knobs[kFade], static_cast<float>(repeat));
                speed_ = std::pow(2.0f, speedPerRepeat * static_cast<float>(std::min(repeat, 24)));
            }
            if (first_ == kNoSlice)
                continue; // nothing was recorded yet
            if (slice == first_) {
                if (recorded_ < tape_[0].size()) {
                    tape_[0][recorded_] = audio.left[i];
                    tape_[1][recorded_++] = audio.right[i];
                }
                continue;
            }
            const auto at = static_cast<float>(inside * samplesPerBeat),
                       end = static_cast<float>(length * samplesPerBeat);
            const float gain = level_ * edge(at, end * knobs[kGate], context.sampleRate);
            audio.left[i] = play(tape_[0], at * speed_) * gain;
            audio.right[i] = play(tape_[1], at * speed_) * gain;
        }
    }

private:
    static constexpr int64_t kNoSlice = INT64_MIN / 2;

    /// Short fades at both ends of what is heard of a slice, so that cutting it does not click.
    static float edge(float at, float end, float sampleRate) {
        const float fade = 0.0015f * sampleRate;
        return std::clamp(std::min(at / fade, (end - at) / fade), 0.0f, 1.0f);
    }

    float play(const std::vector<float>& tape, float at) const {
        const auto whole = static_cast<size_t>(at);
        if (whole + 1 >= recorded_)
            return 0;
        return lerp(tape[whole], tape[whole + 1], at - static_cast<float>(whole));
    }

    std::array<std::vector<float>, 2> tape_;
    size_t recorded_ = 0;
    double beat_ = 0, origin_ = 0;
    int64_t slice_ = kNoSlice, first_ = kNoSlice; ///< the present slice and the recorded one
    float level_ = 1, speed_ = 1;
    bool wasActive_ = false;
    bool isFresh_ = true; ///< the position has to be looked up again
};

} // namespace

std::unique_ptr<SlotEffect> makeStutter() {
    return std::make_unique<Stutter>();
}

} // namespace elasto
