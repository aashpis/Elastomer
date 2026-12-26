/**
 * @file EffectsChain.hpp
 * @brief Runs the built-in effects in their fixed order, with the slots between them. The lead voice has the settings.
 */
#pragma once
#include "../Voice.hpp"
#include "../rack/EffectRack.hpp"
#include "Effects.hpp"

namespace elasto {

class EffectsChain {
public:
    /// Allocates for a sample rate. Not for the audio thread.
    void prepare(float sampleRate);
    void reset();

    /**
     * @param values   normalised parameters of the lead voice, after locks and modulation
     * @param context  tempo, position, and the note that tuned effects follow
     * @param levelDb  output level; taken from the knob directly, because it is neither locked nor modulated
     */
    void process(const StereoChunk& audio, const ParamValues& values, const EffectContext& context, float levelDb);

    EffectRack& rack() { return rack_; }

private:
    float sampleRate_ = 48000;
    SampleRateReducer reducer_;
    Body body_;
    BellEq eq_;
    Flanger flanger_;
    Squash squash_;
    EffectRack rack_;
    TempoDelay delay_;
    Reverb reverb_;
    OutputStage output_;
    Memo bodyHz_, eqHz_;
};

} // namespace elasto
