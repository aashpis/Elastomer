/**
 * @file Presets.hpp
 * @brief Factory presets, the preset text format and .elasto files.
 */
#pragma once
#include "Params.hpp"
#include "Pattern.hpp"
#include "UserTable.hpp"
#include <array>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace elasto {

/// A value for every parameter, in knob units.
class ParamSet {
public:
    /// Starts with every parameter at its default.
    ParamSet();

    float& operator[](int id) { return values_[static_cast<size_t>(id)]; }

    float operator[](int id) const { return values_[static_cast<size_t>(id)]; }

    /**
     * Applies "key=value;key=value" on top of the current values.
     * Modulation targets are written as parameter keys (`l1Dest=pitch`). Unknown keys are ignored, values are clamped.
     */
    void apply(std::string_view text);

    /// The full set in the same format.
    std::string toText() const;

private:
    std::array<float, kNumParams> values_;
};

struct FactoryPreset {
    const char* category;
    const char* name;
    const char* params;  ///< text for ParamSet::apply()
    const char* pattern; ///< text for Pattern::parse(), may be empty
    int note;            ///< a key that suits the sound, used by the audio renderer
};

const std::vector<FactoryPreset>& factoryPresets();

/// Index of a factory preset by name, or -1.
int findFactoryPreset(std::string_view name);

/// Everything a preset file stores.
struct PresetFile {
    ParamSet params;
    Pattern pattern;
    std::array<UserTable, kUserTables> tables;

    /// Reads a .elasto file. On failure returns nothing and explains why in `error`.
    static std::optional<PresetFile> load(const std::string& path, std::string& error);
    bool save(const std::string& path, std::string& error) const;
};

inline constexpr const char* kPresetExtension = ".elasto";

} // namespace elasto
