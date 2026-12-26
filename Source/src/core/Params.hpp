/**
 * @file Params.hpp
 * @brief Parameter identifiers, metadata, unit mappings and value formatting.
 *
 * Two number ranges are used throughout the code:
 *  - **knob units**: what the host, the presets and the user see, e.g. 0..127 or -64..64;
 *  - **normalised**: the same value mapped to 0..1, used by the engine and for modulation.
 */
#pragma once
#include <string>
#include <string_view>
#include <vector>

namespace elasto {

enum class ParamKind {
    Unipolar, ///< continuous, 0..127
    Bipolar,  ///< continuous, centred on zero
    Choice,   ///< index into a list of names
    Integer,  ///< whole numbers
};

/// How a value is written out for people.
enum class ParamUnit {
    Number,
    Percent,
    Time,
    Cutoff,
    Semitones,
    Cents,
    EqGain,
    SweepSemis,
    SpringSemis,
    SpringHz,
    Bits,
    Beats,
    FlangerHz,
    SampleRate,
    DriveDb,
    ClipDb,
    VolumeDb,
    Note,
    MasterEqDb,
    ThresholdDb,
    Ratio,
    AttackTime,
    ReleaseTime,
    GainDb,
    CeilingDb,
    Named,         ///< a knob whose range is divided into the names in `choices`, which ends with a null pointer
    SignedPercent, ///< -100 .. 100
    DoublePercent, ///< 0 .. 200
    ShiftHz,
    FormantSemis,
    ChorusMs,
    PreDelayMs,
};

/// What may change a parameter besides the knob itself.
enum ParamFlags : unsigned {
    kFixed = 0,
    kModulate = 1u << 0, ///< can be a target of LFOs, velocity and the pad
    kLock = 1u << 1,     ///< can hold a separate value on each sequencer step
    kGlobal = 1u << 2,   ///< belongs to the instrument; everything else is part of each sequence's own sound
};

/// Parameter index. The order is part of the file format, see ParamTable.inc.
enum ParamId : int {

#define P(id, ...) p_##id,
#include "ParamTable.inc"
#undef P
    kNumParams
};

/// True for parameters of the instrument, which all sequences share. Usable in tight loops.
inline bool isGlobalParam(int id) {
#define P(id, label, name, kind, min, max, def, unit, choices, flags, help)                                            \
    (static_cast<unsigned>(flags) & kGlobal) != 0,
    static constexpr bool kTable[] = {
#include "ParamTable.inc"
    };
#undef P
    return kTable[id];
}

struct ParamInfo {
    const char* key;   ///< stable identifier in preset files
    const char* label; ///< short name in the interface
    const char* name;  ///< full name shown by the host
    ParamKind kind;
    float min, max, def; ///< in knob units
    ParamUnit unit;
    const char* const* choices; ///< names for ParamKind::Choice, otherwise null
    unsigned flags;
    const char* help; ///< tooltip text

    bool isStepped() const { return kind == ParamKind::Choice || kind == ParamKind::Integer; }

    bool canModulate() const { return (flags & kModulate) != 0; }

    bool canLock() const { return (flags & kLock) != 0; }
};

/// Metadata of one parameter. `id` must be in 0..kNumParams-1.
const ParamInfo& paramInfo(int id);

/// Looks a parameter up by its key; returns -1 if there is none.
int findParam(std::string_view key);

/// Knob units to 0..1, clamped.
float toNorm(int id, float value);

/// 0..1 to knob units, rounded for stepped parameters.
float fromNorm(int id, float normalised);

/// Clamps to the parameter's range and rounds stepped parameters. Safe for any input, including NaN.
float sanitise(int id, float value);

/// Writes a value (knob units) the way a person would read it, e.g. "120 ms" or "Latex".
std::string formatValue(int id, float value);

/// The same for a description that is not in the table, such as a knob of a loaded effect.
std::string formatValue(const ParamInfo& info, float value);

/// Number of names of a ParamUnit::Named knob, and the one that a position stands for.
int namedCount(const ParamInfo& info);
int namedIndex(const ParamInfo& info, float normalised);

/// Index of a choice or integer parameter from its normalised value.
inline int stepIndex(int id, float normalised) {
    return static_cast<int>(fromNorm(id, normalised));
}

// ------------------------------------------------------------------------------------------------ modulation targets

/// Numbers every modulatable parameter. Target 0 means "none"; the others follow the table order.
class ModTargets {
public:
    static const ModTargets& get();

    int count() const { return static_cast<int>(params_.size()); }

    /// Parameter behind a target number, or -1 for "none" and unknown numbers.
    int paramOf(int target) const { return target > 0 && target < count() ? params_[static_cast<size_t>(target)] : -1; }

    /// Target number of a parameter, or 0 if it cannot be modulated.
    int targetOf(int param) const { return targets_[static_cast<size_t>(param)]; }

private:
    ModTargets();
    std::vector<int> params_;
    std::vector<int> targets_;
};

/// True for parameters whose value is itself a modulation target number.
bool selectsTarget(int id);

// ------------------------------------------------------------------------------- unit mappings, input normalised 0..1

namespace units {
float seconds(float n);        ///< 0.5 ms .. 10 s
float cutoffHz(float n);       ///< 20 Hz .. 20 kHz
float springHz(float n);       ///< 1 .. 80 Hz
float driveDb(float n);        ///< -24 .. +42 dB, zero in the middle
float bitDepth(float n);       ///< 12 .. 1 bits
float reducedRateHz(float n);  ///< 24 .. 2.8 kHz
float flangerHz(float n);      ///< 0.03 .. 9 Hz
float volumeDb(float n);       ///< knob value 100 is 0 dB
float delayBeats(float n);     ///< 64 knob units are one beat
float thresholdDb(float n);    ///< -60 .. 0 dB
float ratio(float n);          ///< 1 .. 20
float attackSeconds(float n);  ///< 0.3 .. 100 ms
float releaseSeconds(float n); ///< 10 ms .. 1 s
float ceilingDb(float n);      ///< -12 .. 0 dB
float shiftHz(float n);        ///< -2 .. 2 kHz, fine around zero in the middle
float chorusMs(float n);       ///< 1 .. 40 ms
inline constexpr float kFormantSemis = 12.0f;
inline constexpr float kPreDelayMs = 200.0f;
inline constexpr float kSweepSemis = 64.0f;
inline constexpr float kSpringSemis = 24.0f;
inline constexpr float kEqDb = 24.0f;
inline constexpr float kClipDb = 30.0f;
inline constexpr float kMasterEqDb = 12.0f;
inline constexpr float kMasterGainDb = 24.0f;
} // namespace units

// ------------------------------------------------------------------------------------------- locale-independent
// numbers

/// Parses a decimal number with '.' or ','. Unlike atof() it ignores the locale the host has set.
float parseNumber(std::string_view text);

/// Formats with a fixed number of decimals and always '.'.
std::string formatNumber(float value, int decimals);

} // namespace elasto
