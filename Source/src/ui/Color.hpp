/**
 * @file Color.hpp
 * @brief Colours as edited by the user and stored in the settings file.
 */
#pragma once
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>

namespace elasto::ui {

struct Hsv {
    float h = 0, s = 0, v = 0; ///< all 0..1
};

struct Rgb {
    uint8_t r = 0, g = 0, b = 0;

    constexpr Rgb() = default;

    constexpr explicit Rgb(uint32_t hex)
        : r(static_cast<uint8_t>(hex >> 16)), g(static_cast<uint8_t>(hex >> 8)), b(static_cast<uint8_t>(hex)) {}

    bool operator==(const Rgb& o) const { return r == o.r && g == o.g && b == o.b; }

    bool operator!=(const Rgb& o) const { return !(*this == o); }

    static Rgb fromHsv(Hsv hsv);
    Hsv toHsv() const;

    /// "#rrggbb"
    std::string toHex() const;
    static std::optional<Rgb> fromHex(std::string_view text);

    /// Blends towards `other`; 0 keeps this colour, 1 gives the other.
    Rgb mixed(Rgb other, float amount) const;

    /// Relative luminance as defined by WCAG, 0..1.
    float luminance() const;
};

/// WCAG contrast ratio, 1..21.
float contrast(Rgb a, Rgb b);

/// Black or white, whichever is easier to read on `background`.
Rgb readableOn(Rgb background);

} // namespace elasto::ui
