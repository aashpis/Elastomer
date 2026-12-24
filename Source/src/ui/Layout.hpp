/**
 * @file Layout.hpp
 * @brief Decides how the panels are arranged for a window size. Pure geometry, no drawing.
 *
 * The rules, in this order:
 *  1. Text never gets smaller than kSmallestScale of its normal size.
 *  2. If everything fits at that size, all panels are shown at once and grow with the window.
 *  3. Otherwise the panels are spread over 2, 5 or 10 pages, whichever needs the fewest pages.
 *  4. The on-screen keyboard is the first thing to go when height is short.
 */
#pragma once
#include "Geometry.hpp"
#include <string>
#include <vector>

namespace elasto::ui {

enum class PanelId { OscA, Mix, OscB, Pitch, Volume, Filter, Effects, Sequences, Lfos, Steps, Pad, Count };

inline constexpr int kPanels = static_cast<int>(PanelId::Count);

struct PanelSlot {
    PanelId id;
    Rect bounds;
};

struct Arrangement {
    float scale = 1;                ///< device pixels per logical pixel
    Rect window, header;            ///< all rectangles are in logical pixels
    Rect tabs;                      ///< empty if there is only one page
    Rect keyboard;                  ///< empty if hidden
    std::vector<std::string> pages; ///< page titles; one entry if everything is visible
    int page = 0;                   ///< the page shown, clamped to the available ones
    std::vector<PanelSlot> panels;  ///< the panels of that page
};

inline constexpr float kSmallestScale = 0.9f;
inline constexpr float kFullWidth = 1240, kFullHeight = 876; ///< logical size at which every panel fits at once

/**
 * @param width, height  window size in device pixels
 * @param baseScale      display scaling times the user's text size
 * @param wantKeyboard   the user's setting; the keyboard may still be dropped for lack of space
 * @param page           page the user has selected
 */
Arrangement arrange(float width, float height, float baseScale, bool wantKeyboard, int page);

} // namespace elasto::ui
