/**
 * @file Overlays.hpp
 * @brief Things that appear on top of the panels: menu, tooltip and message.
 */
#pragma once
#include "Widget.hpp"

namespace elasto::ui {

/// Drop-down menu that spreads over several columns instead of scrolling.
class Menu {
public:
    void open(const Rect& anchor, std::vector<MenuItem> items, std::function<void(int)> pick);

    void close() { open_ = false; }

    bool isOpen() const { return open_; }

    /// Handles a click anywhere in the window. Always closes the menu.
    void click(Point at, const Rect& window);
    void draw(Canvas& canvas, const Rect& window, Point mouse);

private:
    /// Column and row of an item.
    struct Cell {
        int column = 0, row = 0;
    };

    struct Grid {
        Rect box;
        float columnWidth = 0;
        int columns = 1;
        std::vector<Cell> cells; ///< one per item
    };

    /// Fills columns of at most `rows` items. Groups stay together if they fit; a heading is never alone at the end.
    std::vector<Cell> flow(int rows) const;
    Grid grid(const Rect& window) const;
    Rect cell(const Grid& grid, int index) const;

    bool open_ = false;
    Rect anchor_;
    std::vector<MenuItem> items_;
    std::function<void(int)> pick_;
    float textWidth_ = 0; ///< widest entry; measured on the first draw
};

/// Explains the control under the mouse after a short pause.
class Tooltip {
public:
    /// Call on every mouse movement. `target` identifies the control, null for none.
    void update(const void* target, const Rect& bounds, Tip tip, double now);
    void hide();

    /// True while a tooltip is showing or about to.
    bool isPending() const { return !tip_.empty(); }

    bool isDue(double now) const { return isPending() && now - since_ >= kDelay; }

    void draw(Canvas& canvas, const Rect& window, double now) const;

private:
    static constexpr double kDelay = 0.55;
    const void* target_ = nullptr;
    Rect bounds_;
    Tip tip_;
    double since_ = 0;
};

/// Short message that disappears on its own.
class Message {
public:
    void show(std::string text, double now) {
        text_ = std::move(text);
        until_ = now + kSeconds;
    }

    bool isVisible(double now) const { return now < until_; }

    void draw(Canvas& canvas, const Rect& window, double now) const;

private:
    static constexpr double kSeconds = 2.8;
    std::string text_;
    double until_ = 0;
};

} // namespace elasto::ui
