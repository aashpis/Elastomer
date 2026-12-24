/**
 * @file Engine.hpp
 * @brief The complete synthesizer, independent of any plugin framework.
 *
 * Threading: the methods in the "any thread" group may be called while the audio thread is inside process().
 * Everything else belongs to the audio thread, except prepare(), which must not overlap with process().
 */
#pragma once
#include "HalfBand.hpp"
#include "HeldNotes.hpp"
#include "Sequencer.hpp"
#include "Telemetry.hpp"
#include "Voice.hpp"
#include "core/Handoff.hpp"
#include "effects/EffectsChain.hpp"
#include <array>
#include <atomic>
#include <memory>

namespace elasto {

class Engine final : private Sequencer::Listener {
public:
    static constexpr int kVoices = 8;

    Engine();
    Engine(const Engine&) = delete;
    Engine& operator=(const Engine&) = delete;

    /// Sets the sample rate and allocates buffers. Also silences everything.
    void prepare(double sampleRate);

    /// Silences everything without touching the parameters.
    void reset();

    // ---- any thread
    /// Sets a parameter in knob units. Out-of-range values are clamped.
    void setParam(int id, float value);
    float getParam(int id) const;

    void setPattern(std::unique_ptr<Pattern> pattern) { patternBox_.publish(std::move(pattern)); }

    void setUserTable(int slot, std::unique_ptr<Wavetable> table);

    const Telemetry& telemetry() const { return telemetry_; }

    // ---- audio thread
    void noteOn(int note, int velocity);
    void noteOff(int note);
    void allNotesOff();
    void sustainPedal(bool down);

    void pitchBend(float amount) { pitchBend_ = std::clamp(amount, -1.0f, 1.0f); } ///< -1..1

    void modWheel(float amount) { modWheel_ = std::clamp(amount, 0.0f, 1.0f); } ///< 0..1

    /// Renders `samples` samples, replacing the contents of both buffers.
    void process(float* left, float* right, int samples, const Transport& transport);

private:
    enum class VoiceMode { Mono, Legato, Poly };

    // Sequencer::Listener
    void sequencerNote(const Step& step) override;

    void sequencerRelease() override { voices_[0].release(); }

    void collectPublished();
    void followModeChanges();
    void updateKnobs(int samples);
    void renderChunk(const StereoChunk& out, const Transport& transport);
    void sleep(const StereoChunk& out);
    void publish(const StereoChunk& block, bool asleep);

    void startVoice(int index, int note, int velocity, bool legato, bool overlapping);
    int pickPolyVoice() const;
    void releaseAll();
    bool anyVoiceActive() const;

    /// Newest value of a stepped parameter, including the lock of the current step.
    int currentChoice(int id) const;
    const LockRow* activeLocks() const;

    SequencerMode sequencerMode() const { return static_cast<SequencerMode>(targetChoice(p_seqM)); }

    VoiceMode voiceMode() const { return static_cast<VoiceMode>(targetChoice(p_voice)); }

    int targetChoice(int id) const { return stepIndex(id, target(id)); }

    float target(int id) const { return targets_[static_cast<size_t>(id)].load(std::memory_order_relaxed); }

    VoiceContext contextFor(int voice);

    // parameters
    std::array<std::atomic<float>, kNumParams> targets_; ///< what the knobs say, normalised
    ParamValues knobs_{};                                ///< the same, smoothed
    bool knobsSettled_ = false;

    // data shared with control threads
    std::unique_ptr<Pattern> pattern_ = std::make_unique<Pattern>();
    std::array<std::unique_ptr<Wavetable>, kUserTables> userTables_;
    Handoff<Pattern> patternBox_;
    std::array<Handoff<Wavetable>, kUserTables> tableBoxes_;
    TableSet tables_{};

    // playing
    std::array<Voice, kVoices> voices_;
    HeldNotes held_;
    Sequencer sequencer_;
    FreeLfoClock lfoClock_;
    SequencerMode lastSequencerMode_ = SequencerMode::Off;
    VoiceMode lastVoiceMode_ = VoiceMode::Mono;
    int lead_ = 0; ///< the voice started last; its modulation also drives the effects
    int lastVelocity_ = 100;
    uint32_t voiceCounter_ = 0;
    float sampleRate_ = 48000, bpm_ = 130, pitchBend_ = 0, modWheel_ = 0;

    // output
    std::array<Decimator, 2> decimators_;
    EffectsChain effects_;
    int quietSamples_ = 0; ///< since the output was last audible; enough of them put the engine to sleep
    float peakLeft_ = 0, peakRight_ = 0;
    int scopeHead_ = 0, silentScopeSamples_ = 0;
    Telemetry telemetry_;
};

} // namespace elasto
