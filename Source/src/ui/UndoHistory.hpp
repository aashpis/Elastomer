/**
 * @file UndoHistory.hpp
 * @brief Remembers sequences, the arrangement and the loaded effects as they were before each user action.
 */
#pragma once
#include "core/Sequence.hpp"
#include <functional>
#include <optional>
#include <vector>

namespace elasto::ui {

class UndoHistory {
public:
    struct Saved {
        int slot;
        Sequence content;
    };

    /// All sequences that one user action changed.
    struct Step {
        int current = 0; ///< the sequence that was shown
        std::vector<Saved> sequences;
        std::optional<Song> song; ///< only if the action changed it
        std::optional<Rack> rack; ///< the same
    };

    using Capture = std::function<Step(const Step& like)>; ///< the present state of the same slots

    /// What follows belongs to a new action.
    void beginStep() { open_ = false; }

    /// True if `slot` still has to be remembered for the current action.
    bool needs(int slot) const;
    void remember(int current, int slot, Sequence content);

    /// The same for the arrangement. Only the first call of an action counts.
    void remember(int current, const Song& song);
    void remember(int current, const Rack& rack);

    bool canUndo() const { return !past_.empty(); }

    bool canRedo() const { return !future_.empty(); }

    /// Moves one step and returns what to restore, or null. Valid until the next call.
    const Step* undo(const Capture& capture) { return move(past_, future_, capture); }

    const Step* redo(const Capture& capture) { return move(future_, past_, capture); }

    void clear();

private:
    Step& openStep(int current); ///< the step of the present action
    const Step* move(std::vector<Step>& from, std::vector<Step>& to, const Capture& capture);

    static constexpr size_t kMostSteps = 100;
    std::vector<Step> past_, future_;
    Step restored_;
    bool open_ = false; ///< the newest step still collects changes
};

} // namespace elasto::ui
