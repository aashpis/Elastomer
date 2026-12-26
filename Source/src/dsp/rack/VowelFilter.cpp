/**
 * @file VowelFilter.cpp
 * @brief Four band-pass filters at the resonances of a mouth.
 */
#include "SlotEffect.hpp"

namespace elasto {
namespace {

class VowelFilter final : public SlotEffect {
public:
    void prepare(float) override { reset(); }

    void reset() override {
        for (StereoSvf& filter : filters_)
            filter.reset();
        envelope_ = 0;
        position_ = -1;
    }

    void process(const StereoChunk& audio, const KnobValues& knobs, const EffectContext& context) override {
        enum { kVowel, kSize, kFocus, kWobble, kSpeed, kFollow };

        constexpr float kGlideSeconds = 0.006f, kFallSeconds = 0.12f, kSensitivity = 2.5f, kLevel = 2.2f;
        const auto samples = static_cast<float>(audio.samples);

        float peak = 0;
        for (int i = 0; i < audio.samples; ++i)
            peak = std::max(peak, std::fabs(audio.left[i] + audio.right[i]) * 0.5f);
        const float fall = 1 - smoothingCoeff(kFallSeconds, context.sampleRate, samples);
        envelope_ = std::max(peak, envelope_ * fall);

        phase_ = wrap01(phase_ + speed_(knobs[kSpeed], units::flangerHz) * samples / context.sampleRate);
        const float goal = std::clamp(knobs[kVowel] + 0.5f * knobs[kWobble] * std::sin(kTau * phase_) +
                                          toBipolar(knobs[kFollow]) * std::min(1.0f, envelope_ * kSensitivity),
                                      0.0f, 1.0f);
        position_ =
            position_ < 0 ? goal : lerp(position_, goal, smoothingCoeff(kGlideSeconds, context.sampleRate, samples));

        const float place = position_ * (kVowels - 1);
        const auto from = static_cast<size_t>(std::min(static_cast<int>(place), kVowels - 2));
        const float t = place - static_cast<float>(from);
        const float shift =
            size_(knobs[kSize], [](float n) { return std::pow(2.0f, toBipolar(n) * units::kFormantSemis / 12.0f); });
        const float damping = focus_(knobs[kFocus], [](float n) { return 0.5f * std::pow(0.06f, n); });

        std::array<StereoSvf::Coefficients, kBands> coefficients;
        std::array<float, kBands> gains;
        for (size_t b = 0; b < kBands; ++b) {
            const Formant &a = kFormants[from][b], &z = kFormants[from + 1][b];
            const float hz = a.hz * std::pow(z.hz / a.hz, t) * shift;
            coefficients[b] = {Svf::coefficient(hz, context.sampleRate), damping};
            gains[b] = lerp(a.gain, z.gain, t) * damping * kLevel; // a band-pass peaks at 1 / damping
        }
        for (int i = 0; i < audio.samples; ++i) {
            const Pair x = makePair(audio.left[i], audio.right[i]) * kHeadroom;
            Pair sum{};
            for (size_t b = 0; b < kBands; ++b)
                sum += filters_[b].tick(x, coefficients[b]).band * gains[b];
            audio.left[i] = sum[0] / kHeadroom;
            audio.right[i] = sum[1] / kHeadroom;
        }
    }

private:
    struct Formant {
        float hz, gain;
    };

    static constexpr int kVowels = 5;
    static constexpr size_t kBands = 4;
    static constexpr float kHeadroom = 0.1f; ///< the filters limit loud resonances, which would sound wrong here

    // clang-format off
    static constexpr Formant kFormants[kVowels][kBands] = {
        {{700, 1.0f}, {1220, 0.6f},  {2600, 0.4f},  {3300, 0.25f}},  // a
        {{450, 1.0f}, {1850, 0.55f}, {2500, 0.45f}, {3350, 0.25f}},  // e
        {{280, 1.0f}, {2250, 0.4f},  {2900, 0.4f},  {3500, 0.25f}},  // i
        {{450, 1.0f}, {800, 0.6f},   {2600, 0.2f},  {3300, 0.12f}},  // o
        {{320, 1.0f}, {700, 0.4f},   {2400, 0.12f}, {3200, 0.08f}}}; // u
    // clang-format on

    std::array<StereoSvf, kBands> filters_;
    float envelope_ = 0, phase_ = 0, position_ = -1;
    Memo speed_, size_, focus_;
};

} // namespace

std::unique_ptr<SlotEffect> makeVowelFilter() {
    return std::make_unique<VowelFilter>();
}

} // namespace elasto
