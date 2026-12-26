#include "EffectsChain.hpp"

namespace elasto {

void EffectsChain::prepare(float sampleRate) {
    sampleRate_ = sampleRate;
    flanger_.prepare(sampleRate);
    delay_.prepare(sampleRate);
    reverb_.prepare(sampleRate);
    rack_.prepare(sampleRate);
    reset();
}

void EffectsChain::reset() {
    reducer_.reset();
    body_.reset();
    eq_.reset();
    flanger_.reset();
    squash_.reset();
    rack_.reset();
    delay_.reset();
    reverb_.reset();
    output_.reset();
}

void EffectsChain::process(const StereoChunk& audio, const ParamValues& values, const EffectContext& context,
                           float levelDb) {
    const auto at = [&](int param) { return values[static_cast<size_t>(param)]; };

    reducer_.process(audio, at(p_srr), sampleRate_);

    const float bodyNote = context.pitch + fromNorm(p_bodyT, at(p_bodyT));
    const float bodyHz = std::clamp(bodyHz_(bodyNote, noteToHz), 20.0f, 12000.0f);
    body_.process(audio, at(p_bodyM), stepIndex(p_body, at(p_body)), bodyHz, at(p_bodyD), sampleRate_);

    eq_.process(audio, eqHz_(at(p_eqF), units::cutoffHz), toBipolar(at(p_eqG)) * units::kEqDb, sampleRate_);
    flanger_.process(audio, at(p_flM), at(p_flR), at(p_flD), toBipolar(at(p_flF)) * 0.96f, sampleRate_);
    squash_.process(audio, at(p_squash), sampleRate_);
    rack_.process(audio, values, context);

    TempoDelay::Settings delay;
    delay.send = toBipolar(at(p_dSnd));
    delay.seconds = units::delayBeats(at(p_dTim)) * 60 / context.bpm;
    delay.feedback = at(p_dFb);
    delay.base = at(p_dBas);
    delay.width = at(p_dWid);
    delay_.process(audio, delay, sampleRate_);

    reverb_.process(audio, at(p_rMix), at(p_rSize), at(p_rDec), sampleRate_);
    output_.process(audio, at(p_clip) * units::kClipDb, levelDb, sampleRate_);
}

} // namespace elasto
