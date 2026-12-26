/**
 * @file Rack.hpp
 * @brief The effect slots: what is loaded where, and what the knobs of each effect mean.
 *
 * All sequences share the loaded effects, because an echo could not survive a change of sequence otherwise. The knob
 * positions are ordinary parameters, so each sequence has its own, steps can lock them and hosts can automate them.
 */
#pragma once
#include "Params.hpp"
#include <array>
#include <string>
#include <string_view>

namespace elasto {

inline constexpr int kRackSlots = 4;
inline constexpr int kSlotKnobs = 8;
inline constexpr int kMixKnob = kSlotKnobs - 1; ///< the last knob blends every effect with the dry signal

/// Stored by key, so the order may change.
enum class EffectType { None, Vowel, Shifter, Comb, Stutter, Chorus, Phaser, Transient, Widener, Delay, Reverb };

inline constexpr int kEffectTypes = static_cast<int>(EffectType::Reverb) + 1;

struct EffectInfo {
    const char* key;  ///< stable identifier in files
    const char* name; ///< shown to the user
    const char* help;
    std::array<ParamInfo, kSlotKnobs> knobs; ///< unused ones have no label

    bool uses(int knob) const { return knobs[static_cast<size_t>(knob)].label != nullptr; }
};

const EffectInfo& effectInfo(EffectType type);

/// The parameter behind a knob of a slot.
constexpr int slotParam(int slot, int knob) {
    return p_s1k1 + slot * kSlotKnobs + knob;
}

constexpr bool isSlotParam(int param) {
    return param >= p_s1k1 && param < p_s1k1 + kRackSlots * kSlotKnobs;
}

constexpr int slotOf(int param) {
    return (param - p_s1k1) / kSlotKnobs;
}

constexpr int knobOf(int param) {
    return (param - p_s1k1) % kSlotKnobs;
}

struct RackSlot {
    EffectType type = EffectType::None;
    bool on = true; ///< switched off, an effect stays loaded but costs nothing

    bool operator==(const RackSlot& o) const { return type == o.type && on == o.on; }
};

struct Rack {
    std::array<RackSlot, kRackSlots> slots;

    RackSlot& operator[](int slot) { return slots[static_cast<size_t>(slot)]; }

    const RackSlot& operator[](int slot) const { return slots[static_cast<size_t>(slot)]; }

    bool operator==(const Rack& o) const { return slots == o.slots; }

    bool isEmpty() const;

    /// "chorus;none;off:reverb;none" on a single line. Unknown effects are read as empty slots.
    std::string toText() const;
    static Rack parse(std::string_view text);
};

} // namespace elasto
