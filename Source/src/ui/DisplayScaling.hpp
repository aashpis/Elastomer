/**
 * @file DisplayScaling.hpp
 * @brief Detects when Windows enlarges the plugin window as a picture, which blurs it.
 */
#pragma once
#include <cstdint>

namespace elasto::ui {

/**
 * True if the operating system draws the window at 96 dpi and stretches the result to the display's real scale.
 *
 * That happens when the host opens the plugin as "not aware of display scaling", for example Ableton Live with
 * "Auto-Scale Plug-In Window". The plugin cannot draw sharper pixels in that case, only the user can switch it off.
 */
bool isWindowStretched(uintptr_t nativeWindow);

} // namespace elasto::ui
