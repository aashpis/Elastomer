/**
 * @file Voice.hpp
 * @brief One synthesizer voice: modulation, two oscillators, sub, noise, filter, drive and volume.
 */
#pragma once
#include "Block.hpp"
#include "Envelope.hpp"
#include "Lfo.hpp"
#include "Oscillator.hpp"
#include "VoiceFilter.hpp"
#include "core/Pattern.hpp"
#include "core/Wavetable.hpp"
#include <array>

namespace elasto {

using ParamValues = std::array<float, kNumParams>; ///< one normalised value per parameter
using TableSet = std::array<const Wavetable*, kTables>;

/// What a voice needs to know about the rest of the engine during one chunk.
struct VoiceContext {
    const ParamValues& knobs; ///< smoothed knob positions
    const LockRow* locks;     ///< locks of the current step, or null
    const TableSet& tables;
    float sampleRate; ///< of the host; the voice itself runs kOversampling times faster
    float bpm;
    float pitchBend; ///< -1..1
    float modWheel;  ///< 0..1
    FreeLfoClock& clock;
    bool isLead;        ///< the most recent voice: drives the shared LFO clock and the effects
    int touched;        ///< parameter held by a recording hand, stronger than any lock, or -1
    float touchedValue; ///< normalised
};

/// How a note begins.
struct NoteStart {
    int note = 60;
    float velocity = 1.0f; ///< 0..1
    bool glide = false;
    float glideFrom = 60; ///< pitch to slide from, in (fractional) MIDI notes
    bool resetPhase = true;
};

class Voice {
public:
    Voice();

    /// Makes the free-running phases and the noise of each voice different.
    void seed(int index);

    /// Starts a note from silence, bridging the jump from whatever was playing.
    void start(const NoteStart& start);

    /// Changes the pitch of the running note without restarting the envelopes.
    void continueWith(const NoteStart& start);

    void release();

    /// Adds `samples` samples of the host rate (twice as many oversampled ones) to the buffers.
    void render(const VoiceContext& context, float* left, float* right, int samples);

    /// Keeps the modulation running while the voice is silent, so that the effects behind it stay animated.
    void runSilently(const VoiceContext& context, float seconds) { updateValues(context, seconds); }

    bool isActive() const { return active_; }

    bool isReleased() const { return released_; }

    bool hasPlayed() const { return age_ != 0; }

    int note() const { return note_; }

    float pitch() const { return pitch_; } ///< including glide, without modulation

    float level() const { return active_ ? envelope_.level() : 0.0f; }

    const ParamValues& values() const { return values_; } ///< every parameter after locks and modulation

    float lfo(int index) const { return lfos_.output(index); }

    uint32_t age() const { return age_; }

    void setAge(uint32_t age) { age_ = age; }

private:
    static constexpr int kMaxUnison = 7;

    /// Detune ratios and pan gains of the unison voices, recomputed only when a setting changes.
    class Unison {
    public:
        void update(int count, float detune, float width);
        int count = 1;
        std::array<float, kMaxUnison> ratio{}, left{}, right{};

    private:
        float detune_ = -1, width_ = -1;
    };

    /// Everything that glides within a chunk, apart from the filter.
    struct Ramps {
        Ramp stepA, stepB, positionA, positionB, warpA, warpB, gainA, gainB, sub, subStep, noise, drive, makeup, left,
            right;
    };

    void setPitchTarget(const NoteStart& start);
    /// Evaluates the modulation `samples` host samples later. `jump` skips the glide from the previous values.
    void advance(const VoiceContext& context, int samples, bool jump);
    void updateValues(const VoiceContext& context, float seconds);
    void applyEnvelopes();
    AmpEnvelope::Settings envelopeSettings();
    float currentPitch();
    void updateRamps(const VoiceContext& context, int oversampled, bool jump);

    void renderOscillators(const TableSet& tables, float* left, float* right, int samples);
    void addNoise(float* left, float* right, int samples, float sampleRate);
    void addSub(float* left, float* right, int samples);
    void applyDrive(float* audio, int samples) const;

    /// Applies volume and pan and adds the result to the output, unless something went wrong numerically.
    void mixInto(float* left, float* right, float* bufferL, float* bufferR, int samples, float sampleRate);

    int choice(int param) const { return stepIndex(param, values_[static_cast<size_t>(param)]); }

    float value(int param) const { return values_[static_cast<size_t>(param)]; }

    // note
    bool active_ = false, released_ = false, starting_ = false, gliding_ = false, stereo_ = false;
    int note_ = 60;
    uint32_t age_ = 0;
    float velocity_ = 1, pitch_ = 60, glideFrom_ = 60, glideTime_ = 0, time_ = 0;

    // modulation
    ParamValues values_{};
    AmpEnvelope envelope_;
    LfoBank lfos_;
    Noise noise_;

    // sound
    Unison unison_;
    std::array<float, kMaxUnison> phaseA_{}, phaseB_{};
    float subPhase_ = 0, lastA_ = 0;
    Ramps ramps_;
    VoiceFilter filter_;
    std::array<float, 2> noiseState_{}, lastOutput_{}, bridge_{};

    // cached mappings, see Memo
    struct {
        Memo attack, hold, decay, release, glide, ratioB, baseHz, widthHz, baseDamping, widthDamping, volume, drive,
            makeup, bridge;
    } memo_;
};

} // namespace elasto
