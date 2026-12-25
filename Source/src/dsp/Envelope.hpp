/**
 * @file Envelope.hpp
 * @brief Amplitude envelope, pitch gesture (sweep and spring) and the curves they share.
 */
#pragma once
#include "core/Math.hpp"

namespace elasto {

/// Falls from 1 to 0 while `x` goes from 0 to 1. `steepness` near 0 is a straight line, 14 a sharp pluck.
inline float decayCurve(float x, float steepness) {
    if (x >= 1.0f)
        return 0.0f;
    const float end = std::exp(-steepness);
    return (std::exp(-steepness * x) - end) / (1.0f - end);
}

/// Steepness of a 0..1 curve knob.
inline float curveSteepness(float n) {
    return 0.02f + n * n * 14.0f;
}

/// Pitch offset in semitones `seconds` after a note began: the sweep plus the damped spring. `values` is normalised.
float pitchGesture(const float* values, float seconds);

/// Snaps a pitch offset to steps or a scale. `mode` is an index of the Quantize parameter.
float quantisePitch(float semitones, int mode);

/// Attack, hold, decay, sustain, release.
class AmpEnvelope {
public:
    enum class Stage { Attack, Hold, Decay, Sustain, Release, Finished };

    /// Settings for one advance(), derived from the knobs.
    struct Settings {
        float attack = 0, hold = 0, decay = 0, release = 0; ///< seconds; zero skips the stage
        float sustain = 0;                                  ///< level
        float steepness = 1;
        bool holdForever = false;
    };

    void start();
    void release();

    /// Continues with the decay if the envelope is already releasing (used by legato notes).
    void resume();

    /// Moves on by `seconds` and returns the level.
    float advance(const Settings& settings, float seconds);

    float level() const { return level_; }

    bool isReleasing() const { return stage_ == Stage::Release; }

    bool isFinished() const { return stage_ == Stage::Finished; }

private:
    void enter(Stage stage) {
        stage_ = stage;
        time_ = 0.0f;
    }

    /// Goes to the next stage, keeping the time that ran over.
    void skipTo(Stage stage, float used) {
        stage_ = stage;
        time_ -= used;
    }

    Stage stage_ = Stage::Finished;
    float time_ = 0.0f, level_ = 0.0f, releaseFrom_ = 0.0f;
};

} // namespace elasto
