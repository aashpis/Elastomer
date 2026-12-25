#include "Master.hpp"

namespace elasto {
namespace {

constexpr float kBellQ = 0.8f;

/// The output of a band is a mix of its input and two outputs of a state-variable filter.
struct Mix {
    float frequency, damping; ///< of the filter; the frequency is a factor for its coefficient
    float input, band, low;
};

Mix mixFor(int band, float gainDb) {
    const float a = std::pow(10.0f, gainDb / 40), k = Svf::kFlat;
    switch (band) {
    case 0:
        return {1 / std::sqrt(a), k, 1, k * (a - 1), a * a - 1};
    case 1:
        return {1, 1 / (kBellQ * a), 1, (a * a - 1) / (kBellQ * a), 0};
    default:
        return {std::sqrt(a), k, a * a, k * (1 - a) * a, 1 - a * a};
    }
}

} // namespace

// ----------------------------------------------------------------------------------------------------------- MasterEq

void MasterEq::process(const StereoChunk& audio, bool on, const Bands& bands, float sampleRate) {
    constexpr float kGlide = 0.2f, kInaudibleDb = 0.01f;
    bool needed = false;
    for (size_t b = 0; b < kBands; ++b) {
        const float goal = on ? bands[b].gainDb : 0.0f;
        gainDb_[b] += (goal - gainDb_[b]) * kGlide;
        if (std::fabs(goal - gainDb_[b]) < kInaudibleDb)
            gainDb_[b] = goal;
        hz_[b] += (bands[b].hz - hz_[b]) * kGlide;
        needed |= gainDb_[b] != 0;
    }
    if (needed != active_) { // start from silence rather than from what was heard minutes ago
        active_ = needed;
        for (StereoSvf& filter : filters_)
            filter.reset();
    }
    if (!needed)
        return;
    for (size_t b = 0; b < kBands; ++b) {
        if (gainDb_[b] == 0) {
            filters_[b].reset();
            continue;
        }
        // The filter limits signals far above full scale. Boosted bands get close, so it runs at a lower level.
        constexpr float kHeadroom = 0.125f;
        const Mix mix = mixFor(static_cast<int>(b), gainDb_[b]);
        const Svf::Coefficients c(Svf::coefficient(hz_[b], sampleRate) * mix.frequency, mix.damping);
        const float bandGain = mix.band / kHeadroom, lowGain = mix.low / kHeadroom;
        for (int i = 0; i < audio.samples; ++i) {
            const Pair x = makePair(audio.left[i], audio.right[i]);
            const StereoSvf::Output y = filters_[b].tick(x * kHeadroom, c);
            const Pair sum = x * mix.input + y.band * bandGain + y.low * lowGain;
            audio.left[i] = sum[0];
            audio.right[i] = sum[1];
        }
    }
}

float MasterEq::responseDb(const Bands& bands, float hz, float sampleRate) {
    float total = 0;
    for (int b = 0; b < kBands; ++b) {
        const Band& band = bands[static_cast<size_t>(b)];
        const Mix mix = mixFor(b, band.gainDb);
        const float w = Svf::coefficient(hz, sampleRate) / (Svf::coefficient(band.hz, sampleRate) * mix.frequency);
        // H(s) = input + (band * s + low) / (s^2 + damping * s + 1) at s = jw
        const float real = 1 - w * w, imaginary = mix.damping * w, size = real * real + imaginary * imaginary;
        const float re = mix.input + (mix.low * real + mix.band * w * imaginary) / size;
        const float im = (mix.band * w * real - mix.low * imaginary) / size;
        total += 10 * std::log10(re * re + im * im + 1e-12f);
    }
    return total;
}

// --------------------------------------------------------------------------------------------------- MasterCompressor

float MasterCompressor::curveDb(float inputDb, float thresholdDb, float ratio) {
    constexpr float kKnee = 6;
    const float over = inputDb - thresholdDb, slope = 1 / ratio - 1;
    if (over <= -kKnee / 2)
        return inputDb;
    if (over < kKnee / 2)
        return inputDb + slope * (over + kKnee / 2) * (over + kKnee / 2) / (2 * kKnee);
    return inputDb + slope * over;
}

void MasterCompressor::process(const StereoChunk& audio, bool on, const Settings& s, float sampleRate) {
    constexpr float kFadeSeconds = 0.01f;
    if (!on && blend_ <= 0) {
        reduction_ = 0;
        gain_ = 1;
        return;
    }
    const auto samples = static_cast<float>(audio.samples);
    const float blendStep = samples / (kFadeSeconds * sampleRate);
    blend_ = std::clamp(blend_ + (on ? blendStep : -blendStep), 0.0f, 1.0f);

    float peak = 0;
    for (int i = 0; i < audio.samples; ++i)
        peak = std::max(peak, std::max(std::fabs(audio.left[i]), std::fabs(audio.right[i])));
    const float inputDb = 20 * std::log10(peak + 1e-6f);
    const float wanted = inputDb - curveDb(inputDb, s.thresholdDb, s.ratio);
    const auto speed = [&](float seconds) { return smoothingCoeff(seconds, sampleRate, samples); };
    const float attack = attack_(s.attack, speed), release = release_(s.release, speed);
    reduction_ += (wanted - reduction_) * (wanted > reduction_ ? attack : release);

    const float to = lerp(1, dbToGain(s.gainDb - reduction_), s.mix * blend_), step = (to - gain_) / samples;
    for (int i = 0; i < audio.samples; ++i) {
        const float gain = gain_ + step * static_cast<float>(i + 1);
        audio.left[i] *= gain;
        audio.right[i] *= gain;
    }
    gain_ = to;
}

// ------------------------------------------------------------------------------------------------------------ Limiter

void Limiter::process(const StereoChunk& audio, bool on, float gainDb, float ceilingDb, float release,
                      float sampleRate) {
    constexpr float kFadeSeconds = 0.005f, kHoldSeconds = 0.014f;
    constexpr float kSamePeak = 1.02f; ///< peaks this close to the last one keep the gain where it is
    reduction_ = 0;
    if (!on && blend_ <= 0)
        return;
    const auto samples = static_cast<float>(audio.samples);
    const float driveTo = driveGain_(gainDb, dbToGain), ceilingTo = ceilingGain_(ceilingDb, dbToGain);
    if (blend_ <= 0) {
        gain_ = 1;
        hold_ = 0;
        drive_ = driveTo;
        ceiling_ = ceilingTo;
    }
    const float recovery = release_(release, [&](float seconds) { return smoothingCoeff(seconds, sampleRate); });
    const float driveStep = (driveTo - drive_) / samples, ceilingStep = (ceilingTo - ceiling_) / samples;
    const float blendStep = (on ? 1.0f : -1.0f) / (kFadeSeconds * sampleRate);
    float lowest = 1;
    for (int i = 0; i < audio.samples; ++i) {
        drive_ += driveStep;
        ceiling_ += ceilingStep;
        blend_ = std::clamp(blend_ + blendStep, 0.0f, 1.0f);
        const float left = audio.left[i] * drive_, right = audio.right[i] * drive_;
        const float peak = std::max(std::fabs(left), std::fabs(right));
        const float allowed = peak > ceiling_ ? ceiling_ / peak : 1.0f;
        if (allowed <= gain_ * kSamePeak && allowed < 1)
            hold_ = static_cast<int>(kHoldSeconds * sampleRate);
        else if (hold_ > 0)
            --hold_;
        else
            gain_ += (1 - gain_) * recovery;
        gain_ = std::min(gain_, allowed);
        lowest = std::min(lowest, gain_);
        audio.left[i] = lerp(audio.left[i], left * gain_, blend_);
        audio.right[i] = lerp(audio.right[i], right * gain_, blend_);
    }
    drive_ = driveTo;
    ceiling_ = ceilingTo;
    reduction_ = -20 * std::log10(lowest);
}

// -------------------------------------------------------------------------------------------------------- MasterChain

void MasterChain::reset() {
    eq_.reset();
    compressor_.reset();
    limiter_.reset();
}

void MasterChain::process(const StereoChunk& audio, const ParamValues& knobs, float sampleRate) {
    const auto at = [&](int param) { return knobs[static_cast<size_t>(param)]; };
    const auto on = [&](int param) { return at(param) > 0.5f; };

    eq_.process(audio, on(p_eqOn), masterEqBands(at), sampleRate);

    MasterCompressor::Settings compressor;
    compressor.thresholdDb = units::thresholdDb(at(p_mThr));
    compressor.ratio = units::ratio(at(p_mRat));
    compressor.attack = units::attackSeconds(at(p_mAtk));
    compressor.release = units::releaseSeconds(at(p_mRel));
    compressor.gainDb = at(p_mMake) * units::kMasterGainDb;
    compressor.mix = at(p_mMix);
    compressor_.process(audio, on(p_cmpOn), compressor, sampleRate);

    limiter_.process(audio, on(p_limOn), at(p_mGain) * units::kMasterGainDb, units::ceilingDb(at(p_mCeil)),
                     units::releaseSeconds(at(p_mLRel)), sampleRate);

    for (int i = 0; i < audio.samples; ++i) { // a boost must not send more than full scale to the speakers either
        audio.left[i] = std::clamp(audio.left[i], -1.0f, 1.0f);
        audio.right[i] = std::clamp(audio.right[i], -1.0f, 1.0f);
    }
}

} // namespace elasto
