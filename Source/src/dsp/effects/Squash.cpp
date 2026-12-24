#include "Effects.hpp"

namespace elasto {
namespace {

struct BandCharacter {
    float attack, release;    ///< seconds
    float makeUpDb, mostUpDb; ///< fixed gain, limit of the upward compression
};

constexpr BandCharacter kCharacter[3] = {
    {0.006f, 0.09f, 1.5f, 9.0f}, {0.0012f, 0.05f, 1.0f, 17.0f}, {0.0012f, 0.05f, 4.0f, 17.0f}};
constexpr float kUpBelowDb = -28, kUpRatio = 0.5f, kDownAboveDb = -14, kDownRatio = 0.6f;
constexpr float kGateDb = -72, kGateRangeDb = 24; ///< upward gain fades out towards silence, so noise stays quiet

} // namespace

void Squash::split(const StereoChunk& audio, Bands& bands, float sampleRate) {
    const Svf::Coefficients lower(lowerEdge_(sampleRate, [](float sr) { return Svf::coefficient(120, sr); }),
                                  Svf::kFlat);
    const Svf::Coefficients upper(upperEdge_(sampleRate, [](float sr) { return Svf::coefficient(2600, sr); }),
                                  Svf::kFlat);
    Crossover x = crossover_;
    for (size_t i = 0; i < static_cast<size_t>(audio.samples); ++i) {
        const StereoSvf::Output first = x.low[0].tick(makePair(audio.left[i], audio.right[i]), lower);
        const Pair low = x.low[1].tick(first.low, lower).low;
        const Pair rest = x.high.tick(first.high, lower).high;
        const StereoSvf::Output second = x.middle[0].tick(rest, upper), aligned = x.align.tick(low, upper);
        bands[0][i] = aligned.low - Svf::kFlat * aligned.band + aligned.high;
        bands[1][i] = x.middle[1].tick(second.low, upper).low;
        bands[2][i] = x.top.tick(second.high, upper).high;
    }
    crossover_ = x;
}

float Squash::targetGain(int band, float peak, float amount, int samples, float sampleRate) {
    const BandCharacter& c = kCharacter[band];
    float& envelope = envelope_[static_cast<size_t>(band)];
    const float seconds = peak > envelope ? c.attack : c.release;
    envelope += (peak - envelope) * smoothingCoeff(seconds, sampleRate, static_cast<float>(samples)) + 1e-12f;

    const float db = 20 * std::log10(envelope + 1e-7f);
    float change = 0;
    if (db < kUpBelowDb)
        change =
            std::min(c.mostUpDb, (kUpBelowDb - db) * kUpRatio) * std::clamp((db - kGateDb) / kGateRangeDb, 0.0f, 1.0f);
    else if (db > kDownAboveDb)
        change = (kDownAboveDb - db) * kDownRatio;
    return dbToGain((change + c.makeUpDb) * amount);
}

void Squash::process(const StereoChunk& audio, float amount, float sampleRate) {
    constexpr float kOff = 0.001f, kFadeSeconds = 0.005f;
    const bool wanted = amount > kOff;
    if (!wanted && blend_ <= 0)
        return;
    if (blend_ <= 0)
        reset();
    const float samples = static_cast<float>(audio.samples), blendFrom = blend_;
    const float blendMove = samples / (kFadeSeconds * sampleRate);
    blend_ = std::clamp(blend_ + (wanted ? blendMove : -blendMove), 0.0f, 1.0f);

    Bands bands;
    split(audio, bands, sampleRate);
    std::array<float, kBands> target;
    for (size_t b = 0; b < kBands; ++b) {
        float peak = 0;
        for (int i = 0; i < audio.samples; ++i) {
            const Pair x = bands[b][static_cast<size_t>(i)];
            peak = std::max(peak, std::max(std::fabs(x[0]), std::fabs(x[1])));
        }
        target[b] = targetGain(static_cast<int>(b), peak, amount, audio.samples, sampleRate);
    }
    for (int i = 0; i < audio.samples; ++i) {
        const float t = static_cast<float>(i + 1) / samples, wet = lerp(blendFrom, blend_, t);
        Pair sum{};
        for (size_t b = 0; b < kBands; ++b)
            sum += bands[b][static_cast<size_t>(i)] * lerp(gain_[b], target[b], t);
        audio.left[i] = lerp(audio.left[i], sum[0], wet);
        audio.right[i] = lerp(audio.right[i], sum[1], wet);
    }
    gain_ = target;
}

} // namespace elasto
