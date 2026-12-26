#include "UndoHistory.hpp"
#include <algorithm>

namespace elasto::ui {

bool UndoHistory::needs(int slot) const {
    if (!open_)
        return true;
    const auto& saved = past_.back().sequences;
    return std::none_of(saved.begin(), saved.end(), [slot](const Saved& s) { return s.slot == slot; });
}

UndoHistory::Step& UndoHistory::openStep(int current) {
    if (!open_) {
        if (past_.size() == kMostSteps)
            past_.erase(past_.begin());
        past_.push_back({current, {}, {}, {}});
        open_ = true;
    }
    future_.clear();
    return past_.back();
}

void UndoHistory::remember(int current, int slot, Sequence content) {
    openStep(current).sequences.push_back({slot, std::move(content)});
}

void UndoHistory::remember(int current, const Song& song) {
    Step& step = openStep(current);
    if (!step.song)
        step.song = song;
}

void UndoHistory::remember(int current, const Rack& rack) {
    Step& step = openStep(current);
    if (!step.rack)
        step.rack = rack;
}

const UndoHistory::Step* UndoHistory::move(std::vector<Step>& from, std::vector<Step>& to, const Capture& capture) {
    open_ = false;
    if (from.empty())
        return nullptr;
    restored_ = std::move(from.back());
    from.pop_back();
    to.push_back(capture(restored_));
    return &restored_;
}

void UndoHistory::clear() {
    past_.clear();
    future_.clear();
    open_ = false;
}

} // namespace elasto::ui
