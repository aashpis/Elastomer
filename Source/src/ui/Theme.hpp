/**
 * @file Theme.hpp
 * @brief Colour roles, light and dark palettes, and the tokens derived from them.
 *
 * Drawing code never names a colour. It asks the Theme for a role or a derived token, which is what makes every colour
 * adjustable and keeps light and dark mode consistent.
 */
#pragma once
#include "Color.hpp"
#include <array>
#include <vector>

namespace elasto::ui {

/// The colours a user can change. The order is only used in memory; files store the names from roleInfo().
enum class Role { OscA, OscB, Pitch, Volume, Filter, Effects, Modulation, Locks, Background, Panels, Text, Count };

inline constexpr size_t kRoles = static_cast<size_t>(Role::Count);

struct RoleInfo {
    const char* key;   ///< name in the settings file
    const char* label; ///< name in the settings panel
};

const RoleInfo& roleInfo(Role role);

/// One colour per role.
struct Palette {
    std::array<Rgb, kRoles> colors{};

    Rgb& operator[](Role role) { return colors[static_cast<size_t>(role)]; }

    Rgb operator[](Role role) const { return colors[static_cast<size_t>(role)]; }

    bool operator==(const Palette& o) const { return colors == o.colors; }
};

/// A named pair of palettes to start from.
struct ColorScheme {
    const char* name;
    Palette light, dark;
};

const std::vector<ColorScheme>& colorSchemes();

/// Everything the drawing code needs, computed from a palette.
class Theme {
public:
    Theme(const Palette& palette, bool dark);

    bool isDark() const { return dark_; }

    Rgb role(Role role) const { return palette_[role]; }

    Rgb background, panel, text;
    Rgb softText;  ///< labels
    Rgb faintText; ///< hints and disabled controls
    Rgb control;   ///< face of knobs, buttons and selectors
    Rgb controlHover;
    Rgb line;     ///< hairlines and empty knob tracks
    Rgb display;  ///< background of graphs
    Rgb grid;     ///< lines inside graphs
    Rgb danger;   ///< overload
    float shadow; ///< opacity of the shadow under interactive parts

private:
    Palette palette_;
    bool dark_;
};

} // namespace elasto::ui
