/**
 * @file HeldNotes.hpp
 * @brief Which keys are down, in the order they were pressed, plus the notes the sustain pedal keeps alive.
 */
#pragma once
#include <algorithm>
#include <array>
#include <bitset>

namespace elasto {

class HeldNotes {
public:
    /// Registers a key press; a repeated note moves to the top.
    void press(int note) {
        lift(note);
        sustained_.reset(index(note));
        stack_[static_cast<size_t>(count_++)] = note;
    }

    void lift(int note) {
        const auto end = stack_.begin() + count_;
        count_ = static_cast<int>(std::remove(stack_.begin(), end, note) - stack_.begin());
    }

    bool empty() const { return count_ == 0; }

    int newest() const { return stack_[static_cast<size_t>(count_ - 1)]; }

    bool contains(int note) const {
        return std::find(stack_.begin(), stack_.begin() + count_, note) != stack_.begin() + count_;
    }

    // ---- sustain pedal
    bool pedal() const { return pedal_; }

    void setPedal(bool down) { pedal_ = down; }

    void sustain(int note) { sustained_.set(index(note)); }

    bool isSustained(int note) const { return sustained_.test(index(note)); }

    void clearSustained() { sustained_.reset(); }

    void clear() {
        count_ = 0;
        pedal_ = false;
        sustained_.reset();
    }

private:
    static constexpr int kNotes = 128;

    static size_t index(int note) { return static_cast<size_t>(std::clamp(note, 0, kNotes - 1)); }

    std::array<int, kNotes + 1> stack_{};
    int count_ = 0;
    bool pedal_ = false;
    std::bitset<kNotes> sustained_;
};

} // namespace elasto
