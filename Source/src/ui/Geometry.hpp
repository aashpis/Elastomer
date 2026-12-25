/**
 * @file Geometry.hpp
 * @brief Points and rectangles in logical pixels, with the slicing helpers the responsive layout is built from.
 */
#pragma once
#include <algorithm>

namespace elasto::ui {

struct Point {
    float x = 0, y = 0;
};

struct Rect {
    float x = 0, y = 0, w = 0, h = 0;

    float right() const { return x + w; }

    float bottom() const { return y + h; }

    Point centre() const { return {x + w / 2, y + h / 2}; }

    bool contains(Point p) const { return p.x >= x && p.x < right() && p.y >= y && p.y < bottom(); }

    bool empty() const { return w <= 0 || h <= 0; }

    /// Smaller by `dx` and `dy` on every side.
    Rect inset(float dx, float dy) const {
        return {x + dx, y + dy, std::max(0.0f, w - 2 * dx), std::max(0.0f, h - 2 * dy)};
    }

    Rect inset(float d) const { return inset(d, d); }

    // ---- slicing: returns a strip and shrinks this rectangle by the strip plus `gap`
    Rect takeTop(float height, float gap = 0) {
        height = std::min(height, h);
        const Rect strip{x, y, w, height};
        const float used = std::min(h, height + gap);
        y += used;
        h -= used;
        return strip;
    }

    Rect takeBottom(float height, float gap = 0) {
        height = std::min(height, h);
        const Rect strip{x, bottom() - height, w, height};
        h -= std::min(h, height + gap);
        return strip;
    }

    Rect takeLeft(float width, float gap = 0) {
        width = std::min(width, w);
        const Rect strip{x, y, width, h};
        const float used = std::min(w, width + gap);
        x += used;
        w -= used;
        return strip;
    }

    Rect takeRight(float width, float gap = 0) {
        width = std::min(width, w);
        const Rect strip{right() - width, y, width, h};
        w -= std::min(w, width + gap);
        return strip;
    }

    /// The `index`-th of `count` equal columns.
    Rect column(int index, int count, float gap = 0) const {
        const float width = (w - gap * static_cast<float>(count - 1)) / static_cast<float>(count);
        return {x + static_cast<float>(index) * (width + gap), y, width, h};
    }

    /// The `index`-th of `count` equal rows.
    Rect row(int index, int count, float gap = 0) const {
        const float height = (h - gap * static_cast<float>(count - 1)) / static_cast<float>(count);
        return {x, y + static_cast<float>(index) * (height + gap), w, height};
    }

    /// Moved as little as possible so that it lies inside `outer`.
    Rect keptInside(const Rect& outer) const {
        Rect r = *this;
        r.x = std::max(outer.x, std::min(r.x, outer.right() - r.w));
        r.y = std::max(outer.y, std::min(r.y, outer.bottom() - r.h));
        return r;
    }
};

/// Number of columns that lets `count` cells of at least `minWidth` x `minHeight` fit, preferring wide rows.
inline int fittingColumns(const Rect& area, int count, float minWidth, float minHeight) {
    int best = 1;
    float bestFit = 0;
    for (int columns = 1; columns <= count; ++columns) {
        const int rows = (count + columns - 1) / columns;
        const float fit = std::min(area.w / (static_cast<float>(columns) * minWidth),
                                   area.h / (static_cast<float>(rows) * minHeight));
        if (fit > bestFit) {
            best = columns;
            bestFit = fit;
        }
    }
    return best;
}

} // namespace elasto::ui
