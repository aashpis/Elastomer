/**
 * @file Pattern.hpp
 * @brief The steps of a sequence with per-step parameter locks, and its text form.
 */
#pragma once
#include "Params.hpp"
#include <array>
#include <cstdint>
#include <string>
#include <string_view>

namespace elasto {

inline constexpr int kPageSteps = 16; ///< steps shown at once
inline constexpr int kPages = 4;
inline constexpr int kSteps = kPages * kPageSteps;
inline constexpr int kMaxStepNote = 36; ///< note offset range in semitones, both ways
inline constexpr int kMaxRolls = 8;

/// The switch of a section, 1..kPages-1. The first section always plays.
constexpr int sectionParam(int page) {
    return p_sec2 + page - 1;
}

/// One value per parameter in normalised units; kUnlocked where the step leaves the knob alone.
class LockRow {
public:
    static constexpr float kUnlocked = -1000.0f; ///< a sentinel instead of NaN, so it survives fast-math builds

    LockRow() { clear(); }

    void clear() { values_.fill(kUnlocked); }

    bool has(int param) const { return at(param) > kUnlocked; }

    float at(int param) const { return values_[static_cast<size_t>(param)]; }

    void set(int param, float normalised) { values_[static_cast<size_t>(param)] = normalised; }

    void remove(int param) { set(param, kUnlocked); }

    int count() const;

    bool any() const { return count() > 0; }

    /// Overwrites the locked entries of `values` (kNumParams floats).
    void applyTo(float* values) const {
        for (int p = 0; p < kNumParams; ++p)
            values[p] = has(p) ? at(p) : values[p];
    }

private:
    std::array<float, kNumParams> values_;
};

struct Step {
    bool trigger = false; ///< starts a note
    bool slide = false;   ///< glides from the previous step without restarting the envelopes
    int note = 0;         ///< semitones relative to the held key
    int velocity = 100;   ///< 1..127
    int gate = 50;        ///< note length in percent of the step; 100 ties into the next one
    int rolls = 1;        ///< evenly spaced repeats inside the step
    LockRow locks;

    /// True if the step changes the sound, with or without a note.
    bool isActive() const { return trigger || locks.any(); }

    /// True if nothing about the step was ever changed.
    bool isUntouched() const {
        return !isActive() && !slide && note == 0 && velocity == 100 && gate == 50 && rolls == 1;
    }
};

/**
 * Which steps play, in what order: those up to the length, without the sections that are turned off.
 *
 * A section is a page of sixteen steps. The first one always plays, so there is always at least one step.
 */
class StepOrder {
public:
    /// @param length last step that plays, 1..kSteps  @param sections bit n is set if section n is on; bit 0 is ignored
    StepOrder(int length, unsigned sections) {
        for (int page = 0; page < kPages; ++page) {
            const bool on = page == 0 || (sections >> page & 1u) != 0;
            const int reached = length - page * kPageSteps;
            played_[static_cast<size_t>(page)] = !on || reached < 0 ? 0 : reached < kPageSteps ? reached : kPageSteps;
        }
        played_[0] = played_[0] < 1 ? 1 : played_[0];
    }

    /// Steps in one pass.
    int count() const { return played_[0] + played_[1] + played_[2] + played_[3]; }

    /// The step that a running counter stands for. It may be negative or beyond the end.
    int at(int counter) const {
        const int total = count();
        int left = ((counter % total) + total) % total, page = 0;
        while (left >= played_[static_cast<size_t>(page)])
            left -= played_[static_cast<size_t>(page++)];
        return page * kPageSteps + left;
    }

    /// Number of steps that play before `step` in one pass.
    int before(int step) const {
        int sum = 0;
        for (int page = 0; page < step / kPageSteps; ++page)
            sum += played_[static_cast<size_t>(page)];
        return sum + step % kPageSteps;
    }

    bool plays(int step) const { return step % kPageSteps < played_[static_cast<size_t>(step / kPageSteps)]; }

    /// True if any step of a section plays.
    bool reaches(int page) const { return played_[static_cast<size_t>(page)] > 0; }

    /// True if a pass contains one of the steps in `mask`, see Pattern::triggers().
    bool playsAny(uint64_t mask) const {
        for (int page = 0; page < kPages; ++page) {
            const int played = played_[static_cast<size_t>(page)];
            const uint64_t steps = (uint64_t{1} << played) - 1;
            if ((mask >> (page * kPageSteps) & steps) != 0)
                return true;
        }
        return false;
    }

private:
    std::array<int, kPages> played_{}; ///< steps of each section
};

/**
 * The steps of one sequence.
 *
 * Text form, used in presets and host projects:
 *     trigger,note,velocity,gate,slide,rolls;key=value;key=value|next step|...
 * Untouched steps at the end are left out. Lock values are in knob units. Unknown keys are skipped, so newer files
 * still load.
 */
class Pattern {
public:
    static Pattern parse(std::string_view text);
    std::string toText() const;

    Step& operator[](int i) { return steps_[static_cast<size_t>(i)]; }

    const Step& operator[](int i) const { return steps_[static_cast<size_t>(i)]; }

    /// Bit n is set if step n plays a note.
    uint64_t triggers() const;

    /// True if any step does anything.
    bool isEmpty() const;

private:
    std::array<Step, kSteps> steps_;
};

} // namespace elasto
