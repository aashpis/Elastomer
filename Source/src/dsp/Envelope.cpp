#include "Envelope.hpp"
#include "core/Params.hpp"

namespace elasto {

float pitchGesture(const float* values, float seconds) {
    float offset = toBipolar(values[p_pitch]) * paramInfo(p_pitch).max;

    const float sweep = toBipolar(values[p_pAmt]) * units::kSweepSemis;
    if (sweep != 0.0f)
        offset += sweep * decayCurve(seconds / units::seconds(values[p_pTime]), curveSteepness(values[p_pCurve]));

    const float spring = toBipolar(values[p_sAmt]) * units::kSpringSemis;
    if (std::fabs(spring) > 0.01f) {
        const float hz = units::springHz(values[p_sRate]), damping = 0.05f + 3.0f * values[p_sDamp] * values[p_sDamp];
        offset += spring * std::cos(kTau * hz * seconds) * std::exp(-seconds * hz * damping);
    }
    return offset;
}

float quantisePitch(float semitones, int mode) {
    static constexpr float kStepSizes[7] = {0, 1, 2, 3, 5, 7, 12};
    static constexpr float kScales[2][8] = {{0, 2, 4, 5, 7, 9, 11, 12}, {0, 2, 3, 5, 7, 8, 10, 12}};
    if (mode <= 0)
        return semitones;
    if (mode < 7)
        return std::floor(semitones / kStepSizes[mode] + 0.5f) * kStepSizes[mode];
    const float octave = std::floor(semitones / 12) * 12, within = semitones - octave;
    const float* const scale = kScales[mode - 7];
    const float* nearest = scale;
    for (const float* note = scale + 1; note < scale + 8; ++note)
        if (std::fabs(*note - within) < std::fabs(*nearest - within))
            nearest = note;
    return octave + *nearest;
}

void AmpEnvelope::start() {
    enter(Stage::Attack);
    level_ = 0.0f;
}

void AmpEnvelope::release() {
    if (stage_ == Stage::Release || stage_ == Stage::Finished)
        return;
    releaseFrom_ = level_;
    enter(Stage::Release);
}

void AmpEnvelope::resume() {
    if (stage_ == Stage::Release)
        enter(Stage::Decay);
}

float AmpEnvelope::advance(const Settings& s, float seconds) {
    constexpr float kSilence = 1e-4f;
    time_ += seconds;

    if (stage_ == Stage::Attack) {
        if (time_ < s.attack)
            return level_ = time_ / s.attack;
        skipTo(Stage::Hold, s.attack);
    }
    if (stage_ == Stage::Hold) {
        if (s.holdForever || time_ < s.hold)
            return level_ = 1.0f;
        skipTo(Stage::Decay, s.hold);
    }
    if (stage_ == Stage::Decay) {
        if (time_ < s.decay)
            return level_ = s.sustain + (1.0f - s.sustain) * decayCurve(time_ / s.decay, s.steepness);
        stage_ = Stage::Sustain;
    }
    if (stage_ == Stage::Sustain) {
        if (s.sustain < kSilence)
            stage_ = Stage::Finished;
        return level_ = s.sustain;
    }
    if (stage_ == Stage::Release && time_ < s.release)
        return level_ = releaseFrom_ * decayCurve(time_ / s.release, std::max(s.steepness, 2.0f));

    stage_ = Stage::Finished;
    return level_ = 0.0f;
}

} // namespace elasto
