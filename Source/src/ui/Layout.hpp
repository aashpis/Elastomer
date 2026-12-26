/**
 * @file Layout.hpp
 * @brief Decides how the panels are arranged for a window size. Pure geometry, no drawing.
 *
 * The rules, in this order:
 *  1. Text never gets smaller than kSmallestScale of its normal size.
 *  2. If everything fits at that size, all panels are shown at once and grow with the window.
 *  3. Otherwise the panels of the screen are spread over pages, whichever plan needs the fewest.
 *  4. The on-screen keyboard is the first thing to go when height is short.
 */
#pragma once
#include "Geometry.hpp"
#include <string>
#include <vector>

namespace elasto::ui {

enum class PanelId {
    OscA,
    Mix,
    OscB,
    Pitch,
    Volume,
    Filter,
    Effects,
    Sequences,
    Lfos,
    Steps,
    Pad,
    Launcher,
    Arranger,
    MasterEq,
    MasterCompressor,
    MasterLimiter,
    Slot1,
    Slot2,
    Slot3,
    Slot4,
    Count
};

/// The parts of the interface: designing sounds, loading effects, and putting sequences together.
enum class Screen { Sound, Effects, Song };

inline constexpr int kScreens = 3;

inline constexpr int kPanels = static_cast<int>(PanelId::Count);

struct PanelSlot {
    PanelId id;
    Rect bounds;
};

struct Arrangement {
    float scale = 1;                ///< device pixels per logical pixel
    Rect window, header;            ///< all rectangles are in logical pixels
    Rect screens;                   ///< switch between the screens; empty if it belongs into the header
    Rect tabs;                      ///< empty if there is only one page
    Rect keyboard;                  ///< empty if hidden
    std::vector<std::string> pages; ///< page titles; one entry if everything is visible
    int page = 0;                   ///< the page shown, clamped to the available ones
    std::vector<PanelSlot> panels;  ///< the panels of that page
};

inline constexpr float kSwitchInHeaderFrom = 1000; ///< header width with room for the screen switch
inline constexpr float kSmallestScale = 0.9f;
inline constexpr float kFullWidth = 1240, kFullHeight = 876; ///< logical size at which every panel fits at once

/**
 * @param width, height  window size in device pixels
 * @param baseScale      display scaling times the user's text size
 * @param wantKeyboard   the user's setting; the keyboard may still be dropped for lack of space
 * @param page           page of that screen the user has selected
 */
Arrangement arrange(float width, float height, float baseScale, bool wantKeyboard, Screen screen, int page);

} // namespace elasto::ui
