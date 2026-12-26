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
#include "LiveState.hpp"
#include "Sequencer.hpp"
#include "Voice.hpp"
#include "core/Handoff.hpp"
#include "effects/EffectsChain.hpp"
#include "effects/Master.hpp"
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
    /// Sets a parameter of the current sequence, or a global one, in knob units. Out-of-range values are clamped.
    void setParam(int id, float value);
    float getParam(int id) const;

    /// Gives a sequence new steps.
    void setPattern(int slot, std::unique_ptr<Pattern> pattern);

    /// Gives a sequence a drawn table for oscillator A (0) or B (1). Null brings back the plain wave.
    void setUserTable(int slot, int oscillator, std::unique_ptr<Wavetable> table);

    /// Gives the instrument another arrangement.
    void setSong(std::unique_ptr<Song> song);

    /// Loads and switches the effects in the slots. Only slots that changed are touched.
    void setRack(const Rack& rack);

    /// Sounds, sequence selection, recording and display data.
    LiveState& live() { return live_; }

    const LiveState& live() const { return live_; }

    const Telemetry& telemetry() const { return live_.telemetry; }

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

    /// What one sequence needs apart from its sound. Owned by the audio thread.
    struct Slot {
        std::unique_ptr<Pattern> pattern; ///< null for no steps
        std::array<std::unique_ptr<Wavetable>, kUserTables> tables;
    };

    struct SlotBoxes {
        Handoff<Pattern> pattern;
        std::array<Handoff<Wavetable>, kUserTables> tables;
    };

    // Sequencer::Listener
    void sequencerNote(const Step& step, int index) override;
    void sequencerRelease() override;

    void collectPublished();

    /// Switches to the current sequence if another one played so far.
    void followSelection();

    /// Makes sure that nothing hangs when keys start or stop running the sequencer.
    void followPlayStyle();

    /// Starts and stops with the song of the host, if nothing has to be held down.
    void followTransport(const Transport& transport);
    void runSequencer(int samples, const Transport& transport);

    /// Switches sequences when Launch says so.
    void followLaunches(const Sequencer::Settings& settings);

    /// Switches sequences where the arrangement says so. `moved` after a start or a jump.
    void followSong(bool moved);
    SongPlace songPlaceAt(double beat) const;
    double beatsIn(int samples) const;

    /// True if nothing can sound before the end of this block, because the song is over.
    bool isSongOver(int samples, const Transport& transport) const;
    Sequencer::Settings sequencerSettings() const;
    void stopSequencer();

    void directNoteOn(int note, int velocity, bool first);
    void directNoteOff(int note);
    void recordNoteOn(int note, int velocity);
    void recordNoteOff(int note);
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

    const Pattern& pattern() const { return *slots_[static_cast<size_t>(playing_)].pattern; }

    SequencerMode sequencerMode() const { return static_cast<SequencerMode>(targetChoice(p_seqM)); }

    /// True if keys run the sequencer. Otherwise they play notes, also while a sequence without notes runs.
    bool isStepped() const {
        return sequencerMode() != SequencerMode::Off && (hasNotes() || isRecording() || playsSong());
    }

    /// True if the arrangement decides which sequence plays.
    bool playsSong() const {
        return targetChoice(p_song) != 0 && !song_->blocks.empty() && !isRecording() &&
               sequencerMode() != SequencerMode::Off;
    }

    bool hasNotes() const { return stepOrder(playing_).playsAny(triggers_); } ///< of the playing sequence

    StepOrder stepOrder(int slot) const { return live_.sounds.stepOrder(slot); }

    /// True if the sequencer keeps running without a key.
    bool isLatched() const {
        return targetChoice(p_latch) != 0 || isRecording() || (playsSong() && sequencerMode() == SequencerMode::Host);
    }

    bool isRecording() const { return live_.recording.load(std::memory_order_relaxed); }

    /// The note that a step without transposition plays.
    int rootNote() const;

    VoiceMode voiceMode() const { return static_cast<VoiceMode>(targetChoice(p_voice)); }

    int targetChoice(int id) const { return stepIndex(id, target(id)); }

    /// What a knob of the playing sequence says, normalised.
    float target(int id) const { return live_.sounds.get(playing_, id); }

    VoiceContext contextFor(int voice);

    // parameters
    LiveState live_;
    ParamValues knobs_{}; ///< what the knobs say, smoothed
    bool knobsSettled_ = false;

    // data shared with control threads
    std::array<Slot, kSequences> slots_;
    std::array<SlotBoxes, kSequences> boxes_;
    TableSet tables_{};
    std::unique_ptr<Song> song_ = std::make_unique<Song>();
    Handoff<Song> songBox_;
    Rack rack_; ///< as last loaded; belongs to the control thread

    // playing
    std::array<Voice, kVoices> voices_;
    HeldNotes held_;
    Sequencer sequencer_;
    FreeLfoClock lfoClock_;
    int playing_ = 0;       ///< the sequence that sounds; follows LiveState::current
    uint64_t triggers_ = 0; ///< steps with a note in the playing sequence
    bool wasStepped_ = false, songWasPlaying_ = false;
    int lastKey_ = -1;     ///< root for a latched sequence, or -1 for the Root parameter
    int recordedKey_ = -1; ///< key being recorded
    Sequencer::Place recordedAt_;
    double recordedSince_ = 0; ///< seconds
    SongPlace place_;          ///< block of the arrangement being played
    bool inSong_ = false;      ///< the arrangement was in charge in the last chunk
    bool isResting_ = false;   ///< in a block without a sequence, or after the end
    bool rootChosen_ = false;  ///< by the first note of this recording
    int skippedStep_ = -1;     ///< recorded ahead of time, so it has been heard already
    VoiceMode lastVoiceMode_ = VoiceMode::Mono;
    int lead_ = 0; ///< the voice started last; its modulation also drives the effects
    int lastVelocity_ = 100;
    uint32_t voiceCounter_ = 0;
    float sampleRate_ = 48000, bpm_ = 130, pitchBend_ = 0, modWheel_ = 0;

    // output
    std::array<Decimator, 2> decimators_;
    EffectsChain effects_; ///< its rack is also reached by control threads
    MasterChain master_;
    int quietSamples_ = 0; ///< since the output was last audible; enough of them put the engine to sleep
    float peakLeft_ = 0, peakRight_ = 0;
    int scopeHead_ = 0, silentScopeSamples_ = 0;
};

} // namespace elasto
