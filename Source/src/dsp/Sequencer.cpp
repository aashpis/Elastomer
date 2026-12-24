#include "Sequencer.hpp"
#include <cmath>

namespace elasto {
namespace {

constexpr double kEarly = 1e-9;          ///< rounding tolerance when comparing song positions
constexpr int kAllRolls = kMaxRolls + 1; ///< marks a step as finished

double stepBeats(int rate) {
    static constexpr double kBeats[6] = {1.0, 0.5, 1.0 / 3, 0.25, 1.0 / 6, 0.125};
    return kBeats[rate];
}

/// Start of a step in quarter notes. Swing delays every second step by up to half its length.
double stepStart(const Sequencer::Settings& s, int counter) {
    const double length = stepBeats(s.rate);
    return counter * length + ((counter & 1) != 0 ? s.swing * 0.5 * length : 0.0);
}

} // namespace

void Sequencer::start() {
    running_ = justStarted_ = true;
    locked_ = -1;
}

void Sequencer::stop() {
    running_ = false;
    step_ = -1;
}

void Sequencer::clear() {
    stop();
    locked_ = -1;
}

void Sequencer::locate(const Settings& settings, const Transport& transport) {
    constexpr double kLateStart = 0.35; ///< a key pressed later than this into a step waits for the next one
    constexpr double kJump = 0.05;      ///< a difference this large means that the song position was moved
    const double length = stepBeats(settings.rate);
    const bool host = settings.mode == SequencerMode::Host && transport.playing;

    if (justStarted_) {
        justStarted_ = false;
        position_ = host ? transport.beat : 0.0;
        counter_ = static_cast<int>(std::floor(position_ / length)) - 1;
        if (host && position_ - (counter_ + 1) * length > kLateStart * length)
            ++counter_;
        rollsPlayed_ = kAllRolls;
        releaseAt_ = -1;
    } else if (host) {
        if (std::fabs(transport.beat - position_) > kJump) {
            counter_ = static_cast<int>(std::floor(transport.beat / length)) - 1;
            rollsPlayed_ = kAllRolls;
        }
        position_ = transport.beat;
    }
}

void Sequencer::enterSteps(const Settings& settings, const Pattern& pattern) {
    constexpr int kMostPerCall = 4; // a chunk is far shorter than a step, so this only guards against bad input
    for (int i = 0; i < kMostPerCall && position_ >= stepStart(settings, counter_ + 1) - kEarly; ++i) {
        ++counter_;
        step_ = ((counter_ % settings.length) + settings.length) % settings.length;
        if (pattern[step_].isActive())
            locked_ = step_;
        rollsPlayed_ = 0;
    }
}

void Sequencer::playStep(const Settings& settings, const Pattern& pattern, Listener& listener) {
    if (releaseAt_ >= 0 && position_ >= releaseAt_) {
        releaseAt_ = -1;
        listener.sequencerRelease();
    }
    const Step& step = pattern[step_];
    const double start = stepStart(settings, counter_), rollLength = stepBeats(settings.rate) / step.rolls;
    while (step.trigger && rollsPlayed_ < step.rolls && position_ >= start + rollsPlayed_ * rollLength - kEarly) {
        listener.sequencerNote(step);
        const Step& next = pattern[(step_ + 1) % settings.length];
        const bool tied = rollsPlayed_ == step.rolls - 1 && next.trigger && next.slide;
        releaseAt_ = tied || step.gate >= 100 ? -1 : start + (rollsPlayed_ + step.gate / 100.0) * rollLength;
        ++rollsPlayed_;
    }
}

void Sequencer::advance(const Settings& settings, const Pattern& pattern, double beats, const Transport& transport,
                        Listener& listener) {
    if (!running_)
        return;
    locate(settings, transport);
    enterSteps(settings, pattern);
    if (step_ >= settings.length)
        step_ = 0; // the pattern was shortened while playing
    if (step_ >= 0)
        playStep(settings, pattern, listener);
    position_ += beats;
}

} // namespace elasto
