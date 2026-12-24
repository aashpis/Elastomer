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
    double beat = 0; ///< quarter notes since the start of the song
    double bpm = 0;  ///< zero or less if the host has no tempo
};

enum class SequencerMode { Off, Key, Host };

class Sequencer {
public:
    /// Receives what the pattern does. Called on the audio thread.
    class Listener {
    public:
        virtual void sequencerNote(const Step& step) = 0;
        virtual void sequencerRelease() = 0;

    protected:
        ~Listener() = default;
    };

    struct Settings {
        SequencerMode mode = SequencerMode::Key;
        int rate = 3; ///< index of the Rate parameter
        int length = kSteps;
        float swing = 0; ///< 0..1
    };

    /// Begins at the first step (or at the song position) with the next advance().
    void start();
    void stop();

    /// Stops and forgets the locks of the last step.
    void clear();

    /// Plays everything that falls into the next `beats` quarter notes.
    void advance(const Settings& settings, const Pattern& pattern, double beats, const Transport& transport,
                 Listener& listener);

    bool isRunning() const { return running_; }

    int step() const { return step_; } ///< the step being played, or -1

    int lockedStep() const { return locked_; } ///< the step whose locks apply, or -1; outlives a stop for the release

private:
    void locate(const Settings& settings, const Transport& transport);
    void enterSteps(const Settings& settings, const Pattern& pattern);
    void playStep(const Settings& settings, const Pattern& pattern, Listener& listener);

    bool running_ = false, justStarted_ = false;
    double position_ = 0;   ///< in quarter notes
    double releaseAt_ = -1; ///< negative while no release is due
    int counter_ = 0;       ///< steps since position zero, not wrapped
    int rollsPlayed_ = 0;
    int step_ = -1, locked_ = -1;
};

} // namespace elasto
