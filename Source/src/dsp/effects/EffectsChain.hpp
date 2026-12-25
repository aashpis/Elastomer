/**
 * @file EffectsChain.hpp
 * @brief Runs the effects in their fixed order, taking the settings from the lead voice.
 */
#pragma once
#include "../Voice.hpp"
#include "Effects.hpp"

namespace elasto {

class EffectsChain {
public:
    /// Allocates for a sample rate. Not for the audio thread.
    void prepare(float sampleRate);
    void reset();

    /**
     * @param values   normalised parameters of the lead voice, after locks and modulation
     * @param pitch    MIDI note the body resonates at
     * @param levelDb  output level; taken from the knob directly, because it is neither locked nor modulated
     */
    void process(const StereoChunk& audio, const ParamValues& values, float pitch, float bpm, float levelDb);

private:
    float sampleRate_ = 48000;
    SampleRateReducer reducer_;
    Body body_;
    BellEq eq_;
    Flanger flanger_;
    Squash squash_;
    TempoDelay delay_;
    Reverb reverb_;
    OutputStage output_;
    Memo bodyHz_, eqHz_;
};

} // namespace elasto
