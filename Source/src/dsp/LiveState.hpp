/**
 * @file LiveState.hpp
 * @brief Everything the interface, the host and the audio thread exchange directly, without locks.
 *
 * Every member may be used from any thread, except where noted. Large objects travel through a Handoff instead.
 */
#pragma once
#include "Telemetry.hpp"
#include "core/Sequence.hpp"
#include <array>
#include <atomic>
#include <cstdint>

namespace elasto {

/**
 * The sound of all sequences, one value per parameter in normalised units.
 *
 * This is the only place where current values live. A parameter change from the host goes to the sequence that is
 * current at that moment, so knobs, automation and the saved project can never disagree.
 */
class SoundBank {
public:
    SoundBank() {
        for (int slot = 0; slot < kSequences; ++slot)
            resetSlot(slot);
        resetGlobals();
    }

    float get(int slot, int id) const { return cell(slot, id).load(std::memory_order_relaxed); }

    void set(int slot, int id, float normalised) { cell(slot, id).store(normalised, std::memory_order_relaxed); }

    /// Sets a whole sound. Global parameters stay as they are.
    void load(int slot, const ParamSet& sound) {
        for (int id = 0; id < kNumParams; ++id)
            if (!isGlobalParam(id))
                set(slot, id, toNorm(id, sanitise(id, sound[id])));
    }

    void resetSlot(int slot) { load(slot, ParamSet()); }

    void resetGlobals() {
        for (int id = 0; id < kNumParams; ++id)
            if (isGlobalParam(id))
                set(0, id, toNorm(id, paramInfo(id).def));
    }

    /// The steps that a sequence plays.
    StepOrder stepOrder(int slot) const {
        const auto choice = [&](int id) { return stepIndex(id, get(slot, id)); };
        unsigned sections = 1;
        for (int page = 1; page < kPages; ++page)
            sections |= choice(sectionParam(page)) != 0 ? 1u << page : 0u;
        return {choice(p_seqL), sections};
    }

    /// The sound in knob units, with the global parameters filled in.
    ParamSet snapshot(int slot) const {
        ParamSet sound;
        for (int id = 0; id < kNumParams; ++id)
            sound[id] = fromNorm(id, get(slot, id));
        return sound;
    }

private:
    using Cell = std::atomic<float>;

    /// Global parameters exist once, in the first row.
    static size_t rowOf(int slot, int id) { return isGlobalParam(id) ? 0 : static_cast<size_t>(slot); }

    Cell& cell(int slot, int id) { return values_[rowOf(slot, id)][static_cast<size_t>(id)]; }

    const Cell& cell(int slot, int id) const { return values_[rowOf(slot, id)][static_cast<size_t>(id)]; }

    std::array<std::array<Cell, kNumParams>, kSequences> values_{};
};

/// A key played while recording. Two events per note: the start, and the length once the key is released.
struct RecordedNote {
    int slot = 0, step = 0;
    int note = 0;     ///< semitones from the root
    int velocity = 0; ///< zero for the end of a note
    int gate = 0;     ///< percent of a step, only for the end of a note
};

/// Fixed-size queue from the audio thread (push) to the interface (pop).
class RecordQueue {
public:
    /// Audio thread. A full queue drops the note rather than waiting.
    void push(const RecordedNote& note) {
        const uint32_t head = head_.load(std::memory_order_relaxed);
        if (head - tail_.load(std::memory_order_acquire) == kSize)
            return;
        notes_[head % kSize] = note;
        head_.store(head + 1, std::memory_order_release);
    }

    /// One control thread. False if there is nothing.
    bool pop(RecordedNote& note) {
        const uint32_t tail = tail_.load(std::memory_order_relaxed);
        if (tail == head_.load(std::memory_order_acquire))
            return false;
        note = notes_[tail % kSize];
        tail_.store(tail + 1, std::memory_order_release);
        return true;
    }

private:
    static constexpr uint32_t kSize = 64;
    std::array<RecordedNote, kSize> notes_{};
    std::atomic<uint32_t> head_{0}, tail_{0};
};

struct LiveState {
    static constexpr int kNone = -1;

    Telemetry telemetry;
    SoundBank sounds;
    RecordQueue recorded;

    std::atomic<int> current{0};    ///< the sequence that plays and that knobs edit; storing it switches at once
    std::atomic<int> queued{kNone}; ///< takes over at the moment set by the Launch parameter
    std::atomic<unsigned> used{1};  ///< bit n is set if slot n holds a sequence
    std::atomic<bool> recording{false};

    // While a knob is being recorded it is heard at once, although its lock only takes effect on the next pass.
    std::atomic<int> touched{kNone};
    std::atomic<float> touchedValue{0};

    /// Switches when Launch says so, or at once if nothing is running.
    void launch(int slot) { queued.store(slot, std::memory_order_relaxed); }

    /// For requests from outside, which may name an empty slot or the sequence that plays already.
    void request(int slot) {
        if (isUsed(slot))
            launch(slot == current.load(std::memory_order_relaxed) ? kNone : slot);
    }

    bool isUsed(int slot) const { return (used.load(std::memory_order_relaxed) >> slot & 1u) != 0; }

    /// The sequence that plays or is about to.
    int requested() const {
        const int next = queued.load(std::memory_order_relaxed);
        return next != kNone ? next : current.load(std::memory_order_relaxed);
    }

    void select(int slot) {
        queued.store(kNone, std::memory_order_relaxed);
        current.store(slot, std::memory_order_relaxed);
    }
};

} // namespace elasto
