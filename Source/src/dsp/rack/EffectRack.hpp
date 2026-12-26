/**
 * @file EffectRack.hpp
 * @brief Runs the loaded effects one after the other, and exchanges them without clicks.
 */
#pragma once
#include "../Voice.hpp"
#include "SlotEffect.hpp"
#include "core/Handoff.hpp"
#include <atomic>

namespace elasto {

class EffectRack {
public:
    // ---- control thread
    /// Allocates for a sample rate. Must not overlap with process().
    void prepare(float sampleRate);

    /// Loads another effect; it takes over once the present one has faded out. EffectType::None empties the slot.
    void load(int slot, EffectType type);

    void setOn(int slot, bool on) { slots_[static_cast<size_t>(slot)].on.store(on, std::memory_order_relaxed); }

    // ---- audio thread
    void reset();
    void process(const StereoChunk& audio, const ParamValues& values, const EffectContext& context);

private:
    struct Slot {
        std::unique_ptr<SlotEffect> effect = makeEffect(EffectType::None);
        Handoff<SlotEffect> box;
        std::atomic<bool> on{true};
        KnobValues knobs{}; ///< as last used
        float fade = 0;     ///< 0: not heard, 1: fully there
        float amount = 0;   ///< mix after the fade, at the end of the last chunk
        bool rests = true;  ///< was not heard in the last chunk, so it starts from silence
    };

    void processSlot(Slot& slot, int index, const StereoChunk& audio, const ParamValues& values,
                     const EffectContext& context);

    std::array<Slot, kRackSlots> slots_;
    std::atomic<float> sampleRate_{48000};
};

} // namespace elasto
