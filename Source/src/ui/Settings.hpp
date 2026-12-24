/**
 * @file Settings.hpp
 * @brief Interface preferences. They belong to the user, not to a song, so they live in a file in the user's folder.
 */
#pragma once
#include "Theme.hpp"
#include <string>
#include <string_view>

namespace elasto::ui {

struct Settings {
    enum class Animation { Smooth, Reduced };

    static constexpr int kMinTextSize = 80, kMaxTextSize = 160, kTextSizeStep = 10; ///< percent
    static constexpr int kMinWidth = 560, kMinHeight = 430;                         ///< smallest window, logical pixels
    static constexpr int kDefaultWidth = 1180, kDefaultHeight = 800;

    bool dark = false;
    Palette light = colorSchemes().front().light;
    Palette night = colorSchemes().front().dark;
    int textSize = 100;
    bool tooltips = true;
    bool keyboard = true;
    Animation animation = Animation::Smooth;
    bool scalingNoticeDismissed = false;
    int width = kDefaultWidth, height = kDefaultHeight; ///< last window size, logical pixels

    Palette& activePalette() { return dark ? night : light; }

    Theme theme() const { return Theme(dark ? night : light, dark); }

    /// "key=value" lines. Unknown keys and damaged values are skipped, so old and new versions can share a file.
    static Settings parse(std::string_view text);
    std::string toText() const;

    /// Reads the user's file; returns the defaults if there is none.
    static Settings load();

    /// Writes the user's file. Returns false if the folder is not writable.
    bool save() const;

    /// Full path of the settings file, or empty if the system has no suitable folder.
    static std::string filePath();
};

} // namespace elasto::ui
