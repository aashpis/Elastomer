#include "Overlays.hpp"
#include "Controls.hpp"

namespace elasto::ui {
namespace {

constexpr float kItemHeight = 21, kMenuPadding = 6, kMenuTextSize = 13;

/// Raised surface for everything that floats above the panels.
void drawFloating(Canvas& canvas, const Rect& r, float radius) {
    canvas.shadow({r.x, r.y + 3, r.w, r.h}, radius + 3, 2.2f);
    canvas.fill(r, radius, canvas.theme().isDark() ? canvas.theme().controlHover : canvas.theme().control);
    canvas.outline(r, radius, canvas.theme().line);
}

} // namespace

// ---------------------------------------------------------------------------------------------------------------- Menu

void Menu::open(const Rect& anchor, std::vector<MenuItem> items, std::function<void(int)> pick) {
    anchor_ = anchor;
    items_ = std::move(items);
    pick_ = std::move(pick);
    textWidth_ = 0;
    open_ = !items_.empty();
}

std::vector<Menu::Cell> Menu::flow(int rows) const {
    std::vector<Cell> cells;
    Cell next;
    for (size_t i = 0; i < items_.size(); ++i) {
        size_t groupEnd = i + 1;
        while (groupEnd < items_.size() && !items_[groupEnd].heading)
            ++groupEnd;
        const int groupSize = static_cast<int>(groupEnd - i);
        const int needed = !items_[i].heading ? 1 : groupSize <= rows ? groupSize : 2;
        if (next.row > 0 && next.row + needed > rows)
            next = {next.column + 1, 0};
        cells.push_back(next);
        ++next.row;
    }
    return cells;
}

Menu::Grid Menu::grid(const Rect& window) const {
    const auto count = static_cast<int>(items_.size());
    const Rect space = window.inset(8);
    const auto rowsIn = [&](float height) {
        return std::clamp(static_cast<int>((height - 2 * kMenuPadding) / kItemHeight), 1, count);
    };
    const auto columnsFor = [this](int rows) { return flow(rows).back().column + 1; };

    Grid g;
    g.columnWidth = std::max(textWidth_ + 22, 64.0f);
    // Prefer opening below the control; use the full window height if that would become too wide.
    int rows = rowsIn(space.bottom() - anchor_.bottom() - 4);
    if (static_cast<float>(columnsFor(rows)) * g.columnWidth > std::min(space.w, 620.0f))
        rows = rowsIn(space.h);
    g.columns = columnsFor(rows);
    while (g.columns > 1 && columnsFor(rows - 1) == g.columns) // equally high columns
        --rows;
    g.cells = flow(rows);

    g.columnWidth = std::min(g.columnWidth, (space.w - 2 * kMenuPadding) / static_cast<float>(g.columns));
    if (g.columns == 1)
        g.columnWidth = std::max(g.columnWidth, std::min(anchor_.w, 260.0f) - 2 * kMenuPadding);
    g.box = Rect{anchor_.x, anchor_.bottom() + 4, static_cast<float>(g.columns) * g.columnWidth + 2 * kMenuPadding,
                 static_cast<float>(rows) * kItemHeight + 2 * kMenuPadding}
                .keptInside(space);
    return g;
}

Rect Menu::cell(const Grid& g, int index) const {
    const Cell& c = g.cells[static_cast<size_t>(index)];
    return {g.box.x + kMenuPadding + static_cast<float>(c.column) * g.columnWidth,
            g.box.y + kMenuPadding + static_cast<float>(c.row) * kItemHeight, g.columnWidth, kItemHeight};
}

void Menu::click(Point at, const Rect& window) {
    if (!open_)
        return;
    open_ = false;
    const Grid g = grid(window);
    for (int i = 0; i < static_cast<int>(items_.size()); ++i) {
        const MenuItem& item = items_[static_cast<size_t>(i)];
        if (item.heading || !cell(g, i).contains(at))
            continue;
        const auto pick = std::move(pick_); // the action may open another menu
        pick(item.value);
        return;
    }
}

void Menu::draw(Canvas& canvas, const Rect& window, Point mouse) {
    if (textWidth_ <= 0)
        for (const MenuItem& item : items_)
            textWidth_ = std::max(textWidth_, canvas.textWidth(item.text, Font::Bold, kMenuTextSize) +
                                                  (item.swatch ? 17.0f : 0.0f));
    const Theme& theme = canvas.theme();
    const Grid g = grid(window);
    drawFloating(canvas, g.box, 9);
    for (int i = 0; i < static_cast<int>(items_.size()); ++i) {
        const MenuItem& item = items_[static_cast<size_t>(i)];
        const Rect r = cell(g, i);
        if (item.heading) {
            canvas.textIn(r.inset(7, 0), item.text, {Font::Regular, 12.5f, theme.softText});
            continue;
        }
        const bool over = r.contains(mouse);
        if (over || item.current)
            canvas.fill(r.inset(1, 0.5f), 5, over ? theme.role(Role::OscA) : theme.line);
        Rect inner = r.inset(7, 0);
        if (item.swatch)
            canvas.fillCircle({inner.takeLeft(12, 5).x + 6, r.centre().y}, 5.5f, *item.swatch);
        canvas.textIn(inner, item.text,
                      {Font::Bold, kMenuTextSize, over ? readableOn(theme.role(Role::OscA)) : theme.text});
    }
}

// ------------------------------------------------------------------------------------------------------------- Tooltip

void Tooltip::update(const void* target, const Rect& bounds, Tip tip, double now) {
    if (target == nullptr || tip.empty())
        return hide();
    if (target != target_ || tip.title != tip_.title) { // a large widget may explain several parts
        target_ = target;
        since_ = now;
    }
    bounds_ = bounds;
    tip_ = std::move(tip);
}

void Tooltip::hide() {
    target_ = nullptr;
    tip_ = {};
}

void Tooltip::draw(Canvas& canvas, const Rect& window, double now) const {
    if (!isDue(now))
        return;
    constexpr float kPad = 11, kTitleRow = 20, kTitleSize = 14.5f, kBodySize = 13.5f;
    const Theme& theme = canvas.theme();
    const float textWidth = tip_.body.empty() ? canvas.textWidth(tip_.title, Font::Bold, kTitleSize) + 1 : 228;
    const float width = textWidth + 2 * kPad;
    const float bodyHeight =
        tip_.body.empty() ? 0 : canvas.paragraphHeight(textWidth, tip_.body, Font::Regular, kBodySize);
    const float height = 2 * kPad + kTitleRow + bodyHeight - 4;
    const Rect space = window.inset(6);
    Rect box{bounds_.centre().x - width / 2, bounds_.bottom() + 6, width, height};
    if (box.bottom() > space.bottom()) // never cover the control itself
        box.y = bounds_.y - 6 - height;
    if (box.y < space.y) { // no room above or below: go beside it
        box.y = bounds_.y;
        box.x = bounds_.right() + 6 + width < space.right() ? bounds_.right() + 6 : bounds_.x - 6 - width;
    }
    box = box.keptInside(space);

    drawFloating(canvas, box, 8);
    const Rect inner = box.inset(kPad, kPad - 2);
    const Rect title{inner.x, inner.y, inner.w, kTitleRow};
    canvas.textIn(title, tip_.title, {Font::Bold, kTitleSize, theme.text});
    canvas.textIn(title, tip_.value, {Font::Bold, 13.5f, theme.softText, Align::Right});
    canvas.paragraph(inner.x, inner.y + kTitleRow, textWidth, tip_.body,
                     {Font::Regular, kBodySize, theme.text.mixed(theme.panel, 0.15f)});
}

// ------------------------------------------------------------------------------------------------------------- Message

void Message::draw(Canvas& canvas, const Rect& window, double now) const {
    if (!isVisible(now))
        return;
    const Theme& theme = canvas.theme();
    const float width = std::min(canvas.textWidth(text_, Font::Bold, 14) + 32, window.w - 20);
    const Rect box{window.centre().x - width / 2, 52, width, 30};
    const auto opacity = static_cast<float>(std::min(1.0, (until_ - now) * 4)); // fades out at the end
    canvas.fill(box, 15, theme.text, opacity);
    canvas.textIn(box.inset(14, 0), text_, {Font::Bold, 14, theme.panel, Align::Centre, opacity});
}

} // namespace elasto::ui
