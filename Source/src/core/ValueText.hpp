/**
 * @file ValueText.hpp
 * @brief Understands values that people type, such as "1.2k", "-6 dB", "C#3" or "1/16".
 */
#pragma once
#include "Params.hpp"

namespace elasto {

struct TypedValue {
    bool ok = false;
    float value = 0;     ///< in knob units
    std::string problem; ///< what to tell the user if it is not ok; always says what would be right
};

/**
 * Reads a value in the unit the parameter is shown in. The unit may be left out.
 *
 * Nothing is clamped or guessed: text that is no number, has a foreign unit or lies outside the range is refused.
 */
TypedValue parseValue(const ParamInfo& info, std::string_view text);

/// The same for a whole number that is not a parameter.
TypedValue parseWhole(int low, int high, std::string_view text);

/// What may be typed, e.g. "from 20 Hz to 20.0 kHz".
std::string describeRange(const ParamInfo& info);

} // namespace elasto
