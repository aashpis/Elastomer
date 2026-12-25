#include "BlockLane.hpp"
#include "Controls.hpp"
#include "SequenceSlots.hpp"
#include <utility>

namespace elasto::ui {
namespace {

constexpr float kGap = 4, kMinBlock = 58, kAddWidth = 40;
constexpr float kMostPerBeat = 26; ///< pixels, so that a short arrangement doesn't fill the whole row
constexpr float kDragThreshold = 5;

} // namespace

int BlockLane::selected() const {
    return selected_ >= 0 && selected_ < static_cast<int>(session().song().blocks.size()) ? selected_ : kNothing;
}

int BlockLane::playing() const {
    const int block = session().isRunning() ? Telemetry::read(session().telemetry()->songBlock) : kNothing;
    return block < static_cast<int>(session().song().blocks.size()) ? block : kNothing;
}

std::vector<Rect> BlockLane::cells() const {
    const auto& blocks = session().song().blocks;
    std::vector<float> widths;
    double total = 0;
    for (const SongBlock& b : blocks)
        total += b.repeats * session().sequenceBeats(b.slot);
    const auto count = static_cast<float>(blocks.size());
    const float spare = std::max(0.0f, bounds.w - kAddWidth - count * (kMinBlock + kGap));
    std::vector<Rect> result;
    float x = bounds.x - offset_;
    for (const SongBlock& b : blocks) {
        const auto beats = static_cast<float>(b.repeats * session().sequenceBeats(b.slot));
        const float wanted = kMinBlock + spare * beats / static_cast<float>(total);
        const float width = std::min(wanted, std::max(kMinBlock, beats * kMostPerBeat));
        result.push_back({x, bounds.y, width, bounds.h});
        x += width + kGap;
    }
    result.push_back({x, bounds.y, kAddWidth, bounds.h});
    return result;
}

float BlockLane::overflow() const {
    return std::max(0.0f, cells().back().right() + offset_ - bounds.right());
}

int BlockLane::blockAt(Point at) const {
    const std::vector<Rect> list = cells();
    for (size_t i = 0; i < list.size(); ++i)
        if (list[i].contains(at))
            return i + 1 == list.size() ? kAddTile : static_cast<int>(i);
    return kNothing;
}

int BlockLane::gapAt(float x) const {
    const std::vector<Rect> list = cells();
    int gap = 0;
    while (gap + 1 < static_cast<int>(list.size()) && x > list[static_cast<size_t>(gap)].centre().x)
        ++gap;
    return gap;
}

/// Keeps the playing block in view, but only when it changes: scrolling by hand stays possible.
void BlockLane::followPlaying() {
    const int block = playing();
    if (block == followed_ || moving_)
        return;
    followed_ = block;
    if (block < 0)
        return;
    const Rect r = cells()[static_cast<size_t>(block)];
    if (r.x < bounds.x || r.right() > bounds.right())
        offset_ += r.x - bounds.x - bounds.w * 0.1f;
}

// ------------------------------------------------------------------------------------------------------------- drawing

void BlockLane::draw(Canvas& canvas, const DrawState& state) {
    followPlaying();
    offset_ = std::clamp(offset_, 0.0f, overflow());
    const Theme& theme = canvas.theme();
    const std::vector<Rect> list = cells();
    const int over = state.hovered ? blockAt(hover_) : kNothing, count = static_cast<int>(list.size()) - 1;
    const auto clip = canvas.clip(bounds.inset(-3));
    for (int i = 0; i < count; ++i)
        if (!(moving_ && i == grabbed_))
            drawBlock(canvas, list[static_cast<size_t>(i)], i, i == over);
    drawAddTile(canvas, list.back(), over == kAddTile);
    if (count == 0)
        canvas.textIn({list[0].right() + 12, bounds.y, bounds.right() - list[0].right() - 12, bounds.h},
                      "Click + to add your first sequence", {Font::Regular, 13.5f, theme.softText});
    if (!moving_ || grabbed_ >= count)
        return;
    const int gap = gapAt(pointer_.x);
    const float x = list[static_cast<size_t>(gap)].x - kGap / 2;
    canvas.line({x, bounds.y}, {x, bounds.bottom()}, theme.text, 3);
    Rect floating = list[static_cast<size_t>(grabbed_)];
    floating.x = pointer_.x - grabbedAt_;
    drawBlock(canvas, floating, grabbed_, true);
}

void BlockLane::drawBlock(Canvas& canvas, const Rect& r, int block, bool hovered) const {
    const Theme& theme = canvas.theme();
    const SongBlock& b = session().song().blocks[static_cast<size_t>(block)];
    const bool used = session().bank()[b.slot].used;
    const Rgb accent = used ? sequenceColor(theme, session().bank()[b.slot].color) : theme.display;
    const Rgb face = hovered ? accent.mixed(Rgb(0xffffff), 0.12f) : accent,
              ink = used ? readableOn(accent) : theme.softText;
    canvas.shadow(r, 7, hovered ? 1.5f : 1.0f);
    canvas.fill(r, 7, face);
    for (int i = 1; i < b.repeats && r.w / static_cast<float>(b.repeats) > 7; ++i) { // where it starts over
        const float x = r.x + r.w * static_cast<float>(i) / static_cast<float>(b.repeats);
        canvas.line({x, r.bottom() - 11}, {x, r.bottom() - 5}, ink, 1, 0.6f);
    }
    if (block == playing()) {
        const float at = r.x + r.w * Telemetry::read(session().telemetry()->songProgress);
        const auto clip = canvas.clip({r.x, r.y, at - r.x, r.h});
        canvas.fill(r, 7, readableOn(ink), 0.22f); // away from the ink, so that the text stays readable
        canvas.line({at - 1, r.y + 2}, {at - 1, r.bottom() - 2}, ink, 2);
    }
    if (block == selected())
        canvas.outline(r.inset(1), 6, theme.text, 2.5f);

    Rect inner = r.inset(9, 7);
    canvas.textIn(inner.takeTop(18), sequenceTitle(session(), b.slot), {Font::Bold, 13.5f, ink});
    std::string detail = "x" + std::to_string(b.repeats);
    if (b.transpose != 0)
        detail += "  " + std::string(b.transpose > 0 ? "+" : "") + std::to_string(b.transpose);
    if (inner.h >= 15)
        canvas.textIn(inner.takeTop(18, 4), detail, {Font::Regular, 12.5f, ink});
    constexpr float kRoomForSteps = 24, kNarrowest = 20;
    if (!used || inner.h < kRoomForSteps + 8)
        return;
    const Rect steps{r.x + 4, inner.y, r.w - 8, inner.h - 8};
    const int shown = steps.w / static_cast<float>(b.repeats) < kNarrowest ? 1 : b.repeats;
    for (int i = 0; i < shown; ++i)
        drawStepMarks(canvas, session(), b.slot, steps.column(i, shown).inset(2, 0), ink);
}

void BlockLane::drawAddTile(Canvas& canvas, const Rect& r, bool hovered) const {
    const Theme& theme = canvas.theme();
    canvas.shadow(r, 7, hovered ? 1.5f : 1.0f);
    canvas.fill(r, 7, hovered ? theme.controlHover : theme.control);
    canvas.textIn(r, "+", {Font::Bold, 20, theme.text, Align::Centre});
}

// --------------------------------------------------------------------------------------------------------------- mouse

void BlockLane::press(const Mouse& mouse) {
    const int block = blockAt(mouse.at);
    if (block == kAddTile)
        return openAddMenu();
    selected_ = block;
    grabbed_ = block;
    pointer_ = mouse.at;
    if (block < 0)
        return;
    grabbedAt_ = mouse.at.x - cells()[static_cast<size_t>(block)].x;
    const int slot = session().song().blocks[static_cast<size_t>(block)].slot;
    if (!session().isRunning() && session().bank()[slot].used && slot != session().shown())
        session().launch(slot); // so that its steps and sound are at hand
}

void BlockLane::drag(const Mouse& mouse) {
    if (grabbed_ < 0)
        return;
    const float start = cells()[static_cast<size_t>(grabbed_)].x + grabbedAt_;
    moving_ = moving_ || std::fabs(mouse.at.x - start) > kDragThreshold;
    pointer_ = mouse.at;
}

void BlockLane::release() {
    const int from = grabbed_, count = static_cast<int>(session().song().blocks.size());
    grabbed_ = kNothing;
    if (!std::exchange(moving_, false) || from < 0 || from >= count)
        return;
    int to = gapAt(pointer_.x);
    to -= to > from ? 1 : 0; // the gap closes where the block came from
    if (to == from)
        return;
    session().editSong([&](Song& song) {
        const SongBlock moved = song.blocks[static_cast<size_t>(from)];
        song.blocks.erase(song.blocks.begin() + from);
        song.blocks.insert(song.blocks.begin() + to, moved);
    });
    selected_ = to;
}

bool BlockLane::scroll(const Mouse&, float amount) {
    if (overflow() <= 0)
        return false;
    offset_ = std::clamp(offset_ - amount * 60, 0.0f, overflow());
    return true;
}

void BlockLane::secondaryClick(const Mouse& mouse) {
    enum Choice { Duplicate, Remove };

    const int block = blockAt(mouse.at);
    if (block < 0)
        return;
    selected_ = block;
    ui.shell.openMenu(cells()[static_cast<size_t>(block)],
                      {{"Block " + std::to_string(block + 1), 0, true}, {"Duplicate", Duplicate}, {"Delete", Remove}},
                      [this](int choice) { choice == Duplicate ? duplicateSelected() : removeSelected(); });
}

void BlockLane::openAddMenu() {
    std::vector<MenuItem> items{{"Add", 0, true}};
    for (int slot = 0; slot < kSequences; ++slot) {
        if (!session().bank()[slot].used)
            continue;
        MenuItem item{sequenceTitle(session(), slot), slot, false, slot == session().shown()};
        item.swatch = sequenceColor(ui.settings.theme(), session().bank()[slot].color);
        items.push_back(std::move(item));
    }
    ui.shell.openMenu(cells().back(), std::move(items), [this](int slot) {
        if (!session().addBlock(slot))
            return ui.shell.showMessage("The arrangement is full");
        selected_ = static_cast<int>(session().song().blocks.size()) - 1;
        offset_ = overflow();
    });
}

void BlockLane::duplicateSelected() {
    const int block = selected();
    if (block < 0)
        return;
    if (session().song().isFull())
        return ui.shell.showMessage("The arrangement is full");
    session().editSong([&](Song& song) {
        const SongBlock copy = song.blocks[static_cast<size_t>(block)];
        song.blocks.insert(song.blocks.begin() + block + 1, copy);
    });
    selected_ = block + 1;
}

void BlockLane::removeSelected() {
    const int block = selected();
    if (block < 0)
        return;
    session().editSong([&](Song& song) { song.blocks.erase(song.blocks.begin() + block); });
    selected_ = std::min(block, static_cast<int>(session().song().blocks.size()) - 1);
}

Tip BlockLane::tip(Point at) const {
    const int block = blockAt(at);
    if (block == kAddTile)
        return {"Add a block", "", "Puts one of your sequences at the end of the arrangement."};
    if (block < 0)
        return {"Arrangement", "", "The blocks play from left to right."};
    const SongBlock& b = session().song().blocks[static_cast<size_t>(block)];
    if (!session().bank()[b.slot].used)
        return {"Block " + std::to_string(block + 1), "", "This sequence was deleted. The block is a bar of silence."};
    return {"Block " + std::to_string(block + 1), sequenceTitle(session(), b.slot),
            "Drag it to another place, or click it to set repeats and transposition below. Right-click for more."};
}

} // namespace elasto::ui
