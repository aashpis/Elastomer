/**
 * @file SlotEffect.hpp
 * @brief The contract of an effect that can be loaded into a slot.
 */
#pragma once
#include "../effects/Effects.hpp"
#include "core/Rack.hpp"
#include <array>
#include <memory>

namespace elasto {

using KnobValues = std::array<float, kSlotKnobs>; ///< normalised, after locks and modulation

struct EffectContext {
    float sampleRate = 48000;
    float bpm = 120;
    double beat = -1; ///< song or sequence position in quarter notes, negative if nothing runs
    float pitch = 60; ///< MIDI note played last, including glides
};

/**
 * An effect in a slot.
 *
 * process() replaces the audio with the pure effect; the EffectRack blends it with the dry sound by the Mix knob and
 * fades it when it is loaded, exchanged or switched. Effects must not add delay, because nobody would compensate it.
 */
class SlotEffect {
public:
    virtual ~SlotEffect() = default;

    /// Allocates for a sample rate and forgets everything. Not for the audio thread.
    virtual void prepare(float sampleRate) = 0;

    /// Forgets all sound. Must not allocate.
    virtual void reset() = 0;

    virtual void process(const StereoChunk& audio, const KnobValues& knobs, const EffectContext& context) = 0;

    /// True only for the stand-in of an empty slot, which is never processed.
    virtual bool isNothing() const { return false; }
};

/// Index 0..count-1 of a ParamUnit::Named knob.
inline int pickNamed(float knob, int count) {
    return std::clamp(static_cast<int>(knob * static_cast<float>(count)), 0, count - 1);
}

/// Creates an effect, unprepared. Never null: EffectType::None gives one that does nothing.
std::unique_ptr<SlotEffect> makeEffect(EffectType type);

// One per file; makeEffect() uses these.
std::unique_ptr<SlotEffect> makeVowelFilter();
std::unique_ptr<SlotEffect> makeFrequencyShifter();
std::unique_ptr<SlotEffect> makeCombFilter();
std::unique_ptr<SlotEffect> makeStutter();
std::unique_ptr<SlotEffect> makeChorus();
std::unique_ptr<SlotEffect> makePhaser();
std::unique_ptr<SlotEffect> makeTransientShaper();
std::unique_ptr<SlotEffect> makeWidener();
std::unique_ptr<SlotEffect> makeSlotDelay();
std::unique_ptr<SlotEffect> makeSlotReverb();

} // namespace elasto
