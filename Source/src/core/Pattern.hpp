/**
 * @file Pattern.hpp
 * @brief The steps of a sequence with per-step parameter locks, and its text form.
 */
#pragma once
#include "Params.hpp"
#include <array>
#include <string>
#include <string_view>

namespace elasto {

inline constexpr int kPageSteps = 16; ///< steps shown at once
inline constexpr int kPages = 4;
inline constexpr int kSteps = kPages * kPageSteps;
inline constexpr int kMaxStepNote = 36; ///< note offset range in semitones, both ways
inline constexpr int kMaxRolls = 8;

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

    /// Index of the first step that plays a note, or kSteps.
    int firstTrigger() const;

    /// True if any step does anything.
    bool isEmpty() const;

private:
    std::array<Step, kSteps> steps_;
};

} // namespace elasto
