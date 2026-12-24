#include "Voice.hpp"
#include <type_traits>

namespace elasto {
namespace {

enum class DriveType { Soft, Hard, Fold, Rect };

constexpr float kVoiceGain = 0.62f;    ///< headroom for chords
constexpr float kEnvelopeCurve = 4.0f; ///< shape of the wave and filter envelopes
constexpr float kStageOff = 0.001f;    ///< attack knob values below this mean "no attack"
constexpr float kHoldOff = 0.004f, kHoldForever = 0.995f;
constexpr float kOctavesTracked = 15.875f; ///< filter range in key-track mode: 8 knob units per octave
constexpr float kBridgeSeconds = 0.0012f;
constexpr float kMaxDetuneSemis = 1.2f;

float driveShape(DriveType type, float x) {
    switch (type) {
    case DriveType::Soft:
        return fastTanh(x);
    case DriveType::Hard:
        return std::clamp(x, -1.0f, 1.0f) * 0.92f;
    case DriveType::Fold:
        return std::sin(std::clamp(x, -60.0f, 60.0f) * 1.35f) * 0.95f;
    case DriveType::Rect:
        break;
    }
    const float y = fastTanh(x);
    return y > 0 ? y : -0.75f * y * y + 0.25f * y;
}

/// Level of an attack/decay envelope that runs once per note.
float attackDecay(float time, float attackKnob, float decayKnob) {
    const float attack = attackKnob > kStageOff ? units::seconds(attackKnob) : 0.0f;
    if (time < attack)
        return time / attack;
    return decayCurve((time - attack) / units::seconds(decayKnob), kEnvelopeCurve);
}

float resonanceDamping(float knob) {
    return 1.35f * std::pow(1 - knob, 1.6f) + 0.025f;
}

float unit(float x) {
    return std::clamp(x, 0.0f, 1.0f);
}

} // namespace

Voice::Voice() = default;

void Voice::seed(int index) {
    const auto n = static_cast<float>(index + 1);
    noise_ = Noise(1234567u * static_cast<uint32_t>(index + 1));
    for (int u = 0; u < kMaxUnison; ++u) {
        phaseA_[static_cast<size_t>(u)] = wrap01(0.137f * static_cast<float>(u) * n);
        phaseB_[static_cast<size_t>(u)] = wrap01(0.311f * static_cast<float>(u));
    }
}

// --------------------------------------------------------------------------------------------------------------- notes

void Voice::setPitchTarget(const NoteStart& start) {
    note_ = start.note;
    velocity_ = start.velocity;
    glideFrom_ = start.glide ? start.glideFrom : static_cast<float>(start.note);
    gliding_ = start.glide;
    glideTime_ = 0;
    released_ = false;
}

void Voice::start(const NoteStart& start) {
    setPitchTarget(start);
    // Fade out from the last output instead of jumping, so that restarted notes do not click.
    bridge_ = active_ ? lastOutput_ : std::array<float, 2>{};
    active_ = starting_ = true;
    stereo_ = false;
    time_ = 0;
    envelope_.start();
    lfos_.restart();
    filter_.reset();
    noiseState_ = {};
    if (start.resetPhase) {
        phaseA_.fill(0.0f);
        phaseB_.fill(0.0f);
        subPhase_ = lastA_ = 0;
    }
}

void Voice::continueWith(const NoteStart& start) {
    setPitchTarget(start);
    envelope_.resume();
}

void Voice::release() {
    if (!active_ || released_)
        return;
    released_ = true;
    envelope_.release();
}

// ---------------------------------------------------------------------------------------------------------- modulation

void Voice::updateValues(const VoiceContext& context, float seconds) {
    time_ += seconds;
    glideTime_ += seconds;
    values_ = context.knobs;
    if (context.locks != nullptr)
        context.locks->applyTo(values_.data());
    if (context.touched >= 0)
        values_[static_cast<size_t>(context.touched)] = context.touchedValue;

    const ModTargets& targets = ModTargets::get();
    const auto modulate = [&](int selector, float amount) {
        const int param = targets.paramOf(choice(selector));
        if (param >= 0)
            values_[static_cast<size_t>(param)] += amount;
    };
    modulate(p_vDest, toBipolar(value(p_vAmt)) * velocity_);
    modulate(p_xDest, toBipolar(value(p_xAmt)) * toBipolar(value(p_padX)));
    modulate(p_yDest, toBipolar(value(p_yAmt)) * std::clamp(toBipolar(value(p_padY)) + context.modWheel, -1.0f, 1.0f));

    for (int i = 0; i < kLfos; ++i) { // in order, so that LFO 1 can shape LFOs 2 and 3
        const float out = lfos_.tick(i, values_.data(), seconds, context.bpm, context.clock, context.isLead, noise_);
        modulate(lfoParam(i, kLfoTarget), out * toBipolar(unit(value(lfoParam(i, kLfoDepth)))));
    }
    lfos_.endTick();

    applyEnvelopes();
    for (float& v : values_)
        v = unit(v);
}

void Voice::applyEnvelopes() {
    const auto add = [this](int param, float level, int amountParam) {
        values_[static_cast<size_t>(param)] += level * toBipolar(unit(value(amountParam)));
    };
    const float wave = attackDecay(time_, unit(value(p_wAtk)), unit(value(p_wDec)));
    add(p_aPos, wave, p_wAmtA);
    add(p_bPos, wave, p_wAmtB);
    const float filter = attackDecay(time_, unit(value(p_fAtk)), unit(value(p_fDec)));
    add(p_base, filter, p_bOfs);
    add(p_width, filter, p_wOfs);
}

AmpEnvelope::Settings Voice::envelopeSettings() {
    AmpEnvelope::Settings s;
    s.attack = value(p_atk) > kStageOff ? memo_.attack(value(p_atk), units::seconds) : 0.0f;
    s.hold = value(p_hold) > kHoldOff ? memo_.hold(value(p_hold), units::seconds) : 0.0f;
    s.holdForever = value(p_hold) > kHoldForever;
    s.decay = memo_.decay(value(p_dec), units::seconds);
    s.release = memo_.release(value(p_rel), units::seconds);
    s.sustain = value(p_sus) * value(p_sus);
    s.steepness = curveSteepness(value(p_snap));
    return s;
}

float Voice::currentPitch() {
    const auto target = static_cast<float>(note_);
    if (!gliding_)
        return target;
    const float progress = glideTime_ / memo_.glide(value(p_port), units::seconds);
    if (progress >= 1) {
        gliding_ = false;
        return target;
    }
    return lerp(glideFrom_, target, 1 - decayCurve(progress, 3.0f));
}

void Voice::advance(const VoiceContext& context, int samples, bool jump) {
    const float seconds = static_cast<float>(samples) / context.sampleRate;
    updateValues(context, seconds);
    envelope_.advance(envelopeSettings(), seconds);
    updateRamps(context, samples * kOversampling, jump);
}

void Voice::updateRamps(const VoiceContext& context, int oversampled, bool jump) {
    const float rate = context.sampleRate * kOversampling, highestHz = rate * 0.45f;
    const auto set = [&](Ramp& ramp, float target) {
        if (jump)
            ramp.jump(target);
        else
            ramp.glide(target, oversampled);
    };

    // pitch
    pitch_ = currentPitch();
    const float gesture = quantisePitch(pitchGesture(values_.data(), time_), choice(p_quant));
    const float bend = context.pitchBend * fromNorm(p_bend, value(p_bend));
    const float hz = noteToHz(pitch_ + gesture + toBipolar(value(p_fine)) + bend);
    const float semisB = std::floor(fromNorm(p_bSemi, value(p_bSemi)) + 0.5f) + toBipolar(value(p_bFine));
    const float hzB = hz * memo_.ratioB(semisB, [](float s) { return std::pow(2.0f, s / 12.0f); });
    set(ramps_.stepA, std::clamp(hz, 1.0f, highestHz) / rate);
    set(ramps_.stepB, std::clamp(hzB, 1.0f, highestHz) / rate);
    set(ramps_.subStep, std::min(hz * (choice(p_subOct) != 0 ? 0.25f : 0.5f) / rate, 0.4f));

    // sources
    set(ramps_.positionA, value(p_aPos));
    set(ramps_.positionB, value(p_bPos));
    set(ramps_.warpA, value(p_aWarp));
    set(ramps_.warpB, value(p_bWarp));
    const auto audible = [](float gain) { return gain < 1e-4f ? 0.0f : gain; };
    set(ramps_.gainA, audible(std::cos(value(p_mix) * kPi / 2)));
    set(ramps_.gainB, audible(std::sin(value(p_mix) * kPi / 2)));
    set(ramps_.sub, value(p_sub) * value(p_sub) * 1.2f);
    set(ramps_.noise, value(p_noise) * value(p_noise) * 1.2f);

    // filter; with key tracking a cutoff counts from two octaves below the note
    const int track = choice(p_track);
    const float reference = track != 0 ? noteToHz(pitch_) * 0.25f : 0.0f;
    const float base = value(p_base), top = base + value(p_width);
    const auto tracked = [](float knob) { return std::pow(2.0f, knob * kOctavesTracked); };
    const auto fixed = [](float knob) { return units::cutoffHz(std::min(knob, 1.1f)); };
    // The memo key encodes the mode as well: tracked values are stored as negative inputs.
    const auto cutoff = [&](Memo& memo, float knob, bool follows, float limit) {
        const float key = follows ? -1.0f - knob : knob;
        const float mapped = memo(key, [&](float) { return follows ? tracked(knob) : fixed(knob); });
        return Svf::coefficient(std::min(follows ? mapped * reference : mapped, limit), rate);
    };
    set(filter_.highPass, cutoff(memo_.baseHz, base, (track & 1) != 0, 20000.0f));
    set(filter_.lowPass, cutoff(memo_.widthHz, top, (track & 2) != 0, 32000.0f));
    set(filter_.highPassDamping, memo_.baseDamping(value(p_hpq), resonanceDamping));
    set(filter_.lowPassDamping, memo_.widthDamping(value(p_lpq), resonanceDamping));

    // drive and level
    const float driveDb = units::driveDb(value(p_drive));
    set(ramps_.drive, memo_.drive(driveDb, dbToGain));
    set(ramps_.makeup, memo_.makeup(driveDb, [](float db) { return db > 0 ? dbToGain(-db * 0.32f) : 1.0f; }));
    const float volume = memo_.volume(value(p_vol), [](float n) { return dbToGain(units::volumeDb(n)); });
    const float level = kVoiceGain * volume * (1 - value(p_vSens) * (1 - velocity_)) * envelope_.level();
    const float pan = value(p_pan);
    set(ramps_.left, level * std::min(1.0f, 2 * (1 - pan)));
    set(ramps_.right, level * std::min(1.0f, 2 * pan));
}

// --------------------------------------------------------------------------------------------------------------- sound

void Voice::Unison::update(int voices, float detune, float width) {
    if (voices == count && detune == detune_ && width == width_)
        return;
    count = voices;
    detune_ = detune;
    width_ = width;
    const float gain = 1 / std::sqrt(static_cast<float>(voices)), spread = kMaxDetuneSemis * detune * detune;
    for (int u = 0; u < voices; ++u) {
        const auto i = static_cast<size_t>(u);
        const float x = voices > 1 ? 2.0f * static_cast<float>(u) / static_cast<float>(voices - 1) - 1 : 0.0f;
        const float pan = 0.5f + 0.5f * width * ((u & 1) != 0 ? -x : x);
        ratio[i] = std::pow(2.0f, x * spread / 12.0f);
        left[i] = gain * std::sqrt(2 * (1 - pan));
        right[i] = gain * std::sqrt(2 * pan);
    }
}

void Voice::render(const VoiceContext& context, float* left, float* right, int samples) {
    if (starting_) {
        advance(context, 0, true);
        starting_ = false;
    }
    advance(context, samples, false);

    const int count = samples * kOversampling;
    const float rate = context.sampleRate * kOversampling;
    unison_.update(choice(p_uni) + 1, value(p_uDet), value(p_uWid));

    // A single unison voice without noise is identical on both sides, so half of the work can be skipped.
    const bool noisy = !ramps_.noise.isSilent();
    if (!stereo_ && (unison_.count > 1 || noisy)) {
        stereo_ = true;
        filter_.switchToStereo();
    }
    float bufferL[kVoiceChunk] = {}, bufferR[kVoiceChunk] = {};
    float* const second = stereo_ ? bufferR : nullptr;

    renderOscillators(context.tables, bufferL, second, count);
    if (noisy)
        addNoise(bufferL, bufferR, count, rate);
    filter_.process(bufferL, second, count, choice(p_slope) == 1);
    addSub(bufferL, second, count);
    applyDrive(bufferL, count);
    if (stereo_)
        applyDrive(bufferR, count);
    mixInto(left, right, bufferL, stereo_ ? bufferR : bufferL, count, rate);

    if (envelope_.isFinished())
        active_ = false;
}

void Voice::mixInto(float* left, float* right, float* bufferL, float* bufferR, int samples, float sampleRate) {
    const float fade = memo_.bridge(sampleRate, [](float hz) { return std::exp(-1.0f / (kBridgeSeconds * hz)); });
    const Ramp gainL = ramps_.left, gainR = ramps_.right;
    float mixedL[kVoiceChunk] = {}, mixedR[kVoiceChunk] = {};
    for (int i = 0; i < samples; ++i) {
        mixedL[i] = bufferL[i] * gainL.at(i);
        mixedR[i] = bufferR[i] * gainR.at(i);
    }
    if (std::fabs(bridge_[0]) + std::fabs(bridge_[1]) > 1e-9f) {
        for (int i = 0; i < samples; ++i) {
            bridge_[0] *= fade;
            bridge_[1] *= fade;
            mixedL[i] += bridge_[0];
            mixedR[i] += bridge_[1];
        }
    }
    lastOutput_ = {mixedL[samples - 1], mixedR[samples - 1]};
    if (!std::isfinite(lastOutput_[0] + lastOutput_[1])) { // a filter blew up: drop the note, keep the engine alive
        filter_.reset();
        lastOutput_ = bridge_ = {};
        active_ = false;
        return;
    }
    for (int i = 0; i < samples; ++i) {
        left[i] += mixedL[i];
        right[i] += mixedR[i];
    }
}

void Voice::renderOscillators(const TableSet& tables, float* left, float* right, int samples) {
    const bool digital = choice(p_digi) == 1;
    const float highestRatio = unison_.ratio[static_cast<size_t>(unison_.count - 1)];
    const auto setup = [&](int table, int warp, int bits, const Ramp& step, const Ramp& position, const Ramp& amount) {
        OscillatorSetup s;
        s.table = tables[static_cast<size_t>(choice(table))];
        s.warp = static_cast<Warp>(choice(warp));
        s.digital = digital;
        s.bits = value(bits);
        s.step = step;
        s.position = position;
        s.amount = amount;
        s.highestStep = step.highest() * highestRatio;
        s.highestWarp = amount.highest();
        return s;
    };
    const OscillatorSetup setupA = setup(p_aWave, p_aMode, p_aBits, ramps_.stepA, ramps_.positionA, ramps_.warpA);
    const OscillatorSetup setupB = setup(p_bWave, p_bMode, p_bBits, ramps_.stepB, ramps_.positionB, ramps_.warpB);
    const Oscillator a(setupA, samples), b(setupB, samples);
    const bool runA = !ramps_.gainA.isSilent(1e-9f) || needsPartner(setupB.warp);
    const bool runB = !ramps_.gainB.isSilent(1e-9f) || needsPartner(setupA.warp);
    const Ramp gainA = ramps_.gainA, gainB = ramps_.gainB;

    for (int u = 0; u < unison_.count; ++u) {
        const auto i = static_cast<size_t>(u);
        const float ratio = unison_.ratio[i];
        float waveA[kVoiceChunk] = {}, waveB[kVoiceChunk] = {};

        if (needsPartner(setupB.warp)) {
            // B listens to A and A may listen to B: one sample at a time, with A's previous output fed back.
            for (int s = 0; s < samples; ++s) {
                phaseA_[i] += setupA.step.at(s) * ratio;
                phaseA_[i] -= phaseA_[i] >= 1 ? 1.0f : 0.0f;
                phaseB_[i] += setupB.step.at(s) * ratio;
                phaseB_[i] -= phaseB_[i] >= 1 ? 1.0f : 0.0f;
                const float previous = s > 0 ? waveA[s - 1] : lastA_;
                waveB[s] = b.sample(phaseB_[i], setupB.position.at(s), setupB.amount.at(s), previous);
                waveA[s] = a.sample(phaseA_[i], setupA.position.at(s), setupA.amount.at(s), waveB[s]);
            }
        } else {
            if (runB)
                b.render(phaseB_[i], ratio, nullptr, waveB);
            if (runA)
                a.render(phaseA_[i], ratio, waveB, waveA);
        }
        if (u == unison_.count - 1)
            lastA_ = waveA[samples - 1];

        const float gainL = unison_.left[i], gainR = unison_.right[i];
        for (int s = 0; s < samples; ++s) {
            const float mixed = waveA[s] * gainA.at(s) + waveB[s] * gainB.at(s);
            left[s] += mixed * gainL;
            if (right != nullptr)
                right[s] += mixed * gainR;
        }
    }
}

void Voice::addNoise(float* left, float* right, int samples, float sampleRate) {
    const float color = toBipolar(value(p_nColor)), width = value(p_uWid);
    const bool dark = color < -0.01f, thin = color > 0.01f;
    const float cutoff = color < 0 ? 200 * std::pow(100.0f, 1 + color) : 40 * std::pow(200.0f, color);
    const float g = Svf::coefficient(cutoff, sampleRate), slew = g / (1 + g);
    const Ramp level = ramps_.noise;
    for (int i = 0; i < samples; ++i) {
        float x[2] = {noise_(), noise_()};
        for (size_t c = 0; c < 2; ++c) {
            const float v = (x[c] - noiseState_[c]) * slew, low = v + noiseState_[c];
            noiseState_[c] = low + v;
            if (dark)
                x[c] = low * (1 - color * 1.5f);
            else if (thin)
                x[c] -= low;
        }
        const float middle = 0.5f * (x[0] + x[1]);
        left[i] += (middle + (x[0] - middle) * width) * level.at(i);
        right[i] += (middle + (x[1] - middle) * width) * level.at(i);
    }
}

void Voice::addSub(float* left, float* right, int samples) {
    const bool audible = !ramps_.sub.isSilent();
    const Ramp step = ramps_.subStep, level = ramps_.sub;
    for (int i = 0; i < samples; ++i) {
        subPhase_ += step.at(i);
        subPhase_ -= subPhase_ >= 1 ? 1.0f : 0.0f;
        if (!audible)
            continue;
        const float y = std::sin(kTau * subPhase_) * level.at(i);
        left[i] += y;
        if (right != nullptr)
            right[i] += y;
    }
}

void Voice::applyDrive(float* audio, int samples) const {
    const Ramp drive = ramps_.drive, makeup = ramps_.makeup;
    const auto run = [&](auto type) {
        for (int i = 0; i < samples; ++i)
            audio[i] = driveShape(type(), audio[i] * drive.at(i)) * makeup.at(i);
    };
    // The type is a compile-time constant inside each loop, which lets the compiler vectorise it.
    switch (static_cast<DriveType>(choice(p_drvT))) {
    case DriveType::Soft:
        return run(std::integral_constant<DriveType, DriveType::Soft>{});
    case DriveType::Hard:
        return run(std::integral_constant<DriveType, DriveType::Hard>{});
    case DriveType::Fold:
        return run(std::integral_constant<DriveType, DriveType::Fold>{});
    case DriveType::Rect:
        return run(std::integral_constant<DriveType, DriveType::Rect>{});
    }
}

} // namespace elasto
