/**
 * @file Sequencer.hpp
 * @brief Plays a Pattern in time, either from the moment a key goes down or locked to the host's song position.
 */
#pragma once
#include "core/Pattern.hpp"

namespace elasto {

/// Song position handed over by the host.
struct Transport {
    bool playing = false;
    double beat = 0;     ///< quarter notes since the start of the song
    double bpm = 0;      ///< zero or less if the host has no tempo
    double barBeats = 4; ///< length of a bar in quarter notes
};

enum class SequencerMode { Off, Key, Host };

/// When a queued sequence takes over. The order is that of the Launch parameter.
enum class Launch { AtOnce, Step, Beat, Bar, End };

/**
 * Time runs in quarter notes: from the first key press in Key mode, from the start of the song in Host mode.
 *
 * A sequence repeats from its origin. That is zero until another sequence is launched, which then starts with its first
 * step at the moment of the launch. When the song position jumps, the origin returns to zero, so that a given place in
 * the song always sounds the same.
 */
class Sequencer {
public:
    /// Receives what the pattern does. Called on the audio thread.
    class Listener {
    public:
        virtual void sequencerNote(const Step& step, int index) = 0;
        virtual void sequencerRelease() = 0;

    protected:
        ~Listener() = default;
    };

    struct Settings {
        SequencerMode mode = SequencerMode::Key;
        int rate = 3; ///< index of the Rate parameter
        StepOrder order{kPageSteps, ~0u};
        float swing = 0; ///< 0..1
    };

    /// Begins at the first step (or at the song position) with the next follow().
    void start();
    void stop();

    /// Stops and forgets the locks of the last step.
    void clear();

    // ---- once per chunk, in this order
    /// Finds out where the song is. True after a start or a jump to another position.
    bool follow(const Settings& settings, const Transport& transport);

    /// True if a sequence queued with `launch` takes over now. Settings are those of the sequence that still plays.
    bool isDue(Launch launch, const Settings& settings) const;

    /// Continues with another pattern from its first step. `launch` is what isDue() was asked for.
    void relaunch(Launch launch, const Settings& before, const Pattern& pattern);

    /// Begins a block of the arrangement that started at `origin`, wherever the position is inside it.
    void enter(double origin, const Settings& settings, const Pattern& pattern);

    /// Lets `beats` quarter notes pass without playing anything. Go on with enter().
    void rest(double beats);

    /// Plays everything that falls into the next `beats` quarter notes.
    void advance(const Settings& settings, const Pattern& pattern, double beats, Listener& listener);

    // ---- state
    bool isRunning() const { return running_; }

    double position() const { return position_; } ///< quarter notes, of the next audio to be played

    int step() const { return step_; } ///< the step being played, or -1

    int lockedStep() const { return locked_; } ///< the step whose locks apply, or -1; outlives a stop for the release

    /// Forgets the locks, for a pattern that was exchanged without a relaunch.
    void forgetLocks() { locked_ = -1; }

    struct Place {
        int step = 0;
        bool ahead = false; ///< the step has not begun yet
    };

    /// The step closest to now, for recording.
    Place nearestStep(const Settings& settings) const;

    static double stepBeats(int rate); ///< quarter notes per step

private:
    void beginPattern(const Pattern& pattern);
    double startOf(const Settings& settings, int counter) const;
    void enterSteps(const Settings& settings, const Pattern& pattern);
    void playStep(const Settings& settings, const Pattern& pattern, Listener& listener);

    bool running_ = false, justStarted_ = false;
    double position_ = 0; ///< of the next audio to be played
    double followed_ = 0; ///< position at the last follow(), when the last chunk began
    double previous_ = 0; ///< and at the one before; launches look at what lies between the two
    double barBeats_ = 4;
    double origin_ = 0;     ///< where step counting begins
    double releaseAt_ = -1; ///< negative while no release is due
    int counter_ = 0;       ///< steps since the origin, not wrapped
    int rollsPlayed_ = 0;
    int rate_ = -1; ///< that counter_ is measured in
    int step_ = -1, locked_ = -1;
};

} // namespace elasto
