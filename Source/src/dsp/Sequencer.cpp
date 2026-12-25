#include "Sequencer.hpp"
#include <cmath>
#include <utility>

namespace elasto {
namespace {

constexpr double kEarly = 1e-9;          ///< rounding tolerance when comparing song positions
constexpr double kLateStart = 0.35;      ///< a start later than this into a step waits for the next one
constexpr int kAllRolls = kMaxRolls + 1; ///< marks a step as finished

int wrap(int counter, int length) {
    return ((counter % length) + length) % length;
}

/// Number of whole units that fit before a position.
double unitsBefore(double position, double unit) {
    return std::floor((position + kEarly) / unit);
}

} // namespace

double Sequencer::stepBeats(int rate) {
    static constexpr double kBeats[6] = {1.0, 0.5, 1.0 / 3, 0.25, 1.0 / 6, 0.125};
    return kBeats[rate];
}

/// Start of a step in quarter notes. Swing delays every second step by up to half its length.
double Sequencer::startOf(const Settings& s, int counter) const {
    const double length = stepBeats(s.rate);
    return origin_ + counter * length + ((counter & 1) != 0 ? s.swing * 0.5 * length : 0.0);
}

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

bool Sequencer::follow(const Settings& settings, const Transport& transport) {
    constexpr double kJump = 0.05; ///< a difference this large means that the song position was moved
    if (!running_)
        return false;
    const double length = stepBeats(settings.rate);
    const bool host = settings.mode == SequencerMode::Host && transport.playing;
    barBeats_ = transport.barBeats > 0 ? transport.barBeats : 4;
    previous_ = std::exchange(followed_, position_);

    if (justStarted_) {
        justStarted_ = false;
        origin_ = 0;
        position_ = previous_ = followed_ = host ? transport.beat : 0.0;
        counter_ = static_cast<int>(std::floor(position_ / length)) - 1;
        if (host && position_ - (counter_ + 1) * length > kLateStart * length)
            ++counter_;
        rollsPlayed_ = kAllRolls;
        releaseAt_ = -1;
        rate_ = settings.rate;
        return true;
    }
    const bool jumped = host && std::fabs(transport.beat - position_) > kJump;
    if (host) {
        if (jumped) {
            origin_ = 0;
            counter_ = static_cast<int>(std::floor(transport.beat / length)) - 1;
            rollsPlayed_ = kAllRolls;
            releaseAt_ = releaseAt_ >= 0 ? transport.beat : -1; // measured in the old position
            previous_ = transport.beat;
        }
        position_ = followed_ = transport.beat;
    }
    if (settings.rate != rate_) { // steps are counted in another length now; wait for the next one
        rate_ = settings.rate;
        counter_ = static_cast<int>(unitsBefore(position_ - origin_, length));
        rollsPlayed_ = kAllRolls;
    }
    return jumped;
}

bool Sequencer::isDue(Launch launch, const Settings& settings) const {
    if (!running_)
        return true;
    switch (launch) {
    case Launch::AtOnce:
        return true;
    case Launch::Step:
        return position_ >= startOf(settings, counter_ + 1) - kEarly;
    case Launch::Beat:
        return unitsBefore(position_, 1) > unitsBefore(previous_, 1);
    case Launch::Bar:
        return unitsBefore(position_, barBeats_) > unitsBefore(previous_, barBeats_);
    case Launch::End:
        break;
    }
    return position_ >= startOf(settings, counter_ + 1) - kEarly && wrap(counter_ + 1, settings.length) == 0;
}

void Sequencer::relaunch(Launch launch, const Settings& before, const Pattern& pattern) {
    locked_ = -1;
    if (!running_)
        return;
    switch (launch) {
    case Launch::AtOnce:
        return; // keeps its place, as if the sequence had been playing all along
    case Launch::Step:
    case Launch::End:
        origin_ += (counter_ + 1) * stepBeats(before.rate);
        break;
    case Launch::Beat:
        origin_ = unitsBefore(position_, 1);
        break;
    case Launch::Bar:
        origin_ = unitsBefore(position_, barBeats_) * barBeats_;
        break;
    }
    counter_ = -1;
    beginPattern(pattern);
}

void Sequencer::beginPattern(const Pattern& pattern) {
    step_ = -1;
    rollsPlayed_ = kAllRolls;
    const bool continues = releaseAt_ < 0 && pattern[0].trigger && pattern[0].slide;
    if (!continues) // a tied note would otherwise wait for a step that never comes
        releaseAt_ = position_;
}

void Sequencer::enter(double origin, const Settings& settings, const Pattern& pattern) {
    const double length = stepBeats(settings.rate), passed = position_ - origin, steps = unitsBefore(passed, length);
    origin_ = origin;
    rate_ = settings.rate;
    counter_ = static_cast<int>(steps) - (passed - steps * length > kLateStart * length ? 0 : 1);
    locked_ = -1;
    beginPattern(pattern);
    if (counter_ >= 0) // the first step has passed, so nothing can be tied to it
        releaseAt_ = position_;
}

void Sequencer::rest(double beats) {
    step_ = -1;
    releaseAt_ = -1;
    position_ += beats;
}

void Sequencer::enterSteps(const Settings& settings, const Pattern& pattern) {
    constexpr int kMostPerCall = 4; // a chunk is far shorter than a step, so this only guards against bad input
    for (int i = 0; i < kMostPerCall && position_ >= startOf(settings, counter_ + 1) - kEarly; ++i) {
        ++counter_;
        step_ = wrap(counter_, settings.length);
        if (pattern[step_].isActive())
            locked_ = step_;
        rollsPlayed_ = 0;
    }
}

void Sequencer::playStep(const Settings& settings, const Pattern& pattern, Listener& listener) {
    const Step& step = pattern[step_];
    const double start = startOf(settings, counter_), rollLength = stepBeats(settings.rate) / step.rolls;
    while (step.trigger && rollsPlayed_ < step.rolls && position_ >= start + rollsPlayed_ * rollLength - kEarly) {
        listener.sequencerNote(step, step_);
        const Step& next = pattern[(step_ + 1) % settings.length];
        const bool tied = rollsPlayed_ == step.rolls - 1 && next.trigger && next.slide;
        releaseAt_ = tied || step.gate >= 100 ? -1 : start + (rollsPlayed_ + step.gate / 100.0) * rollLength;
        ++rollsPlayed_;
    }
}

void Sequencer::advance(const Settings& settings, const Pattern& pattern, double beats, Listener& listener) {
    if (!running_)
        return;
    enterSteps(settings, pattern);
    if (releaseAt_ >= 0 && position_ >= releaseAt_) {
        releaseAt_ = -1;
        listener.sequencerRelease();
    }
    if (step_ >= settings.length)
        step_ = 0; // the pattern was shortened while playing
    if (step_ >= 0)
        playStep(settings, pattern, listener);
    position_ += beats;
}

Sequencer::Place Sequencer::nearestStep(const Settings& settings) const {
    if (justStarted_ || counter_ < 0)
        return {0, true};
    const double middle = (startOf(settings, counter_) + startOf(settings, counter_ + 1)) / 2;
    const bool ahead = position_ > middle;
    return {wrap(counter_ + (ahead ? 1 : 0), settings.length), ahead};
}

} // namespace elasto
