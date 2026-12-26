#include "Params.hpp"
#include "Math.hpp"
#include <array>
#include <cstdio>
#include <cstring>

namespace elasto {
namespace {

// clang-format off
const char* const kTableNames[] = {"Shapes", "Latex", "Bubble", "Elastic", "Vowel", "Squeak", "Sheet metal", "Glass",
                                   "Plastic", "Fizz", "Sugar", "Chip", "FM bell", "FM growl", "Sync saw", "Shards",
                                   "Folder", "Babble", "Hollow", "Zipper", "User 1", "User 2"};
const char* const kWarpNames[] = {"Off", "Sync", "Formant", "Bend", "Squeeze", "Mirror", "Steps", "Fold", "FM", "Ring"};
const char* const kSubNames[] = {"-1 octave", "-2 octaves"};
const char* const kUnisonNames[] = {"1", "2", "3", "4", "5", "6", "7"};
const char* const kPhaseNames[] = {"Free", "Reset"};
const char* const kCoreNames[] = {"Clean", "Digi"};
const char* const kGlideNames[] = {"Off", "Legato", "Always"};
const char* const kQuantizeNames[] = {"Off", "1 st", "2 st", "3 st", "5 st", "7 st", "12 st", "Major", "Minor"};
const char* const kVoiceNames[] = {"Mono", "Legato", "Poly"};
const char* const kTrackNames[] = {"Off", "Base", "Width", "Both"};
const char* const kSlopeNames[] = {"12 dB", "24 dB"};
const char* const kDriveNames[] = {"Soft", "Hard", "Fold", "Rect"};
const char* const kMaterialNames[] = {"Rubber", "Plastic", "Glass", "Metal", "Skin"};
const char* const kLfoTriggerNames[] = {"Free", "Trig", "Hold", "One", "Half"};
const char* const kLfoShapeNames[] = {"Sine", "Tri", "Tri -", "Saw", "Saw -", "Square", "Square -", "Exp", "Exp -", "Ramp", "Ramp -", "Random"};
const char* const kLfoMultNames[] = {"1x", "2x", "4x", "8x", "16x", "32x", "64x", "128x", "256x"};
const char* const kSequencerNames[] = {"Off", "Key", "Host"};
const char* const kRateNames[] = {"1/4", "1/8", "1/8T", "1/16", "1/16T", "1/32"};
const char* const kOffOnNames[] = {"Off", "On"};
const char* const kLaunchNames[] = {"At once", "Next step", "Next beat", "Next bar", "Sequence end"};
// clang-format on

const std::array<ParamInfo, kNumParams>& table() {
    using enum_kind = ParamKind;
    using enum_unit = ParamUnit;
    static const std::array<ParamInfo, kNumParams> infos = {
        {
#define P(id, label, name, kind, min, max, def, unit, choices, flags, help)                                            \
    { #id, label, name, enum_kind::kind, min, max, def, enum_unit::unit, choices, flags, help }                        \
    ,
#include "ParamTable.inc"
#undef P
        }
    };
    return infos;
}

template <class... Args>
std::string print(const char* format, Args... args) {
    char buffer[48];
    std::snprintf(buffer, sizeof buffer, format, args...);
    std::string text = buffer;
    if ((text[0] == '-' || text[0] == '+') && text.find_first_of("123456789") == std::string::npos)
        text.erase(0, 1); // "0 dB" rather than "-0 dB"
    return text;
}

std::string printTime(float seconds) {
    if (seconds < 0.0995f)
        return print("%.1f ms", seconds * 1000);
    if (seconds < 1.0f)
        return print("%.0f ms", seconds * 1000);
    return print("%.2f s", seconds);
}

std::string printHz(float hz) {
    return hz < 1000 ? print("%.0f Hz", hz) : print("%.1f kHz", hz / 1000);
}

} // namespace

const ParamInfo& paramInfo(int id) {
    return table()[static_cast<size_t>(id)];
}

int findParam(std::string_view key) {
    for (int i = 0; i < kNumParams; ++i)
        if (key == paramInfo(i).key)
            return i;
    return -1;
}

float toNorm(int id, float value) {
    const ParamInfo& info = paramInfo(id);
    return std::clamp((value - info.min) / (info.max - info.min), 0.0f, 1.0f);
}

float fromNorm(int id, float normalised) {
    const ParamInfo& info = paramInfo(id);
    const float value = info.min + normalised * (info.max - info.min);
    return info.isStepped() ? std::floor(value + 0.5f) : value;
}

float sanitise(int id, float value) {
    const ParamInfo& info = paramInfo(id);
    if (!std::isfinite(value))
        return info.def;
    value = std::clamp(value, info.min, info.max);
    return info.isStepped() ? std::floor(value + 0.5f) : value;
}

int namedCount(const ParamInfo& info) {
    int count = 0;
    while (info.choices[count] != nullptr)
        ++count;
    return count;
}

int namedIndex(const ParamInfo& info, float normalised) {
    const int count = namedCount(info);
    return std::clamp(static_cast<int>(normalised * static_cast<float>(count)), 0, count - 1);
}

std::string formatValue(int id, float value) {
    value = sanitise(id, value);
    if (selectsTarget(id)) {
        const int param = ModTargets::get().paramOf(static_cast<int>(value));
        return param < 0 ? "None" : paramInfo(param).name;
    }
    if (id == p_hold && toNorm(id, value) > 0.995f)
        return "Until release";
    return formatValue(paramInfo(id), value);
}

std::string formatValue(const ParamInfo& info, float value) {
    const float n = std::clamp((value - info.min) / (info.max - info.min), 0.0f, 1.0f), b = toBipolar(n);
    if (info.kind == ParamKind::Choice)
        return info.choices[static_cast<int>(value)];

    switch (info.unit) {
    case ParamUnit::Percent:
        return print("%.0f %%", n * 100);
    case ParamUnit::Time:
        return printTime(units::seconds(n));
    case ParamUnit::Cutoff:
        return printHz(units::cutoffHz(n));
    case ParamUnit::Semitones:
        return print("%+.1f st", value);
    case ParamUnit::Cents:
        return print("%+.0f ct", b * 100);
    case ParamUnit::EqGain:
        return print("%+.1f dB", b * units::kEqDb);
    case ParamUnit::SweepSemis:
        return print("%+.1f st", b * units::kSweepSemis);
    case ParamUnit::SpringSemis:
        return print("%+.1f st", b * units::kSpringSemis);
    case ParamUnit::SpringHz:
        return print("%.1f Hz", units::springHz(n));
    case ParamUnit::Bits:
        return n < 0.004f ? "Off" : print("%.1f bit", units::bitDepth(n));
    case ParamUnit::Beats:
        return print("%.0f/64", std::max(value, 0.5f));
    case ParamUnit::FlangerHz:
        return print("%.2f Hz", units::flangerHz(n));
    case ParamUnit::SampleRate:
        return n < 0.004f ? "Off" : print("%.1f kHz", units::reducedRateHz(n) / 1000);
    case ParamUnit::DriveDb:
        return print("%+.1f dB", units::driveDb(n));
    case ParamUnit::ClipDb:
        return print("+%.1f dB", n * units::kClipDb);
    case ParamUnit::VolumeDb:
        return n < 0.001f ? "-inf" : print("%+.1f dB", units::volumeDb(n));
    case ParamUnit::Note: {
        static constexpr const char* kNames[] = {"C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"};
        const auto note = static_cast<int>(value);
        return kNames[note % 12] + std::to_string(note / 12 - 2); // middle C is C3, as in Ableton Live
    }
    case ParamUnit::MasterEqDb:
        return print("%+.1f dB", b * units::kMasterEqDb);
    case ParamUnit::ThresholdDb:
        return print("%.1f dB", units::thresholdDb(n));
    case ParamUnit::Ratio:
        return print("%.1f : 1", units::ratio(n));
    case ParamUnit::AttackTime:
        return printTime(units::attackSeconds(n));
    case ParamUnit::ReleaseTime:
        return printTime(units::releaseSeconds(n));
    case ParamUnit::GainDb:
        return print("%+.1f dB", n * units::kMasterGainDb);
    case ParamUnit::CeilingDb:
        return print("%.1f dB", units::ceilingDb(n));
    case ParamUnit::Named:
        return info.choices[namedIndex(info, n)];
    case ParamUnit::SignedPercent:
        return print("%+.0f %%", b * 100);
    case ParamUnit::DoublePercent:
        return print("%.0f %%", n * 200);
    case ParamUnit::ShiftHz:
        return print("%+.1f Hz", units::shiftHz(n));
    case ParamUnit::FormantSemis:
        return print("%+.1f st", b * units::kFormantSemis);
    case ParamUnit::ChorusMs:
        return print("%.1f ms", units::chorusMs(n));
    case ParamUnit::PreDelayMs:
        return print("%.0f ms", n * units::kPreDelayMs);
    case ParamUnit::Number:
        break;
    }
    return print(info.kind == ParamKind::Bipolar ? "%+.0f" : "%.0f", value);
}

// ------------------------------------------------------------------------------------------------ modulation targets

ModTargets::ModTargets() : params_{-1}, targets_(kNumParams, 0) {
    for (int i = 0; i < kNumParams; ++i) {
        if (!paramInfo(i).canModulate())
            continue;
        targets_[static_cast<size_t>(i)] = count();
        params_.push_back(i);
    }
}

const ModTargets& ModTargets::get() {
    static const ModTargets targets;
    return targets;
}

bool selectsTarget(int id) {
    switch (id) {
    case p_l1Dest:
    case p_l2Dest:
    case p_l3Dest:
    case p_vDest:
    case p_xDest:
    case p_yDest:
        return true;
    default:
        return false;
    }
}

// ------------------------------------------------------------------------------------------------------ unit mappings

namespace units {
float seconds(float n) {
    return 0.0005f * std::pow(20000.0f, n);
}

float cutoffHz(float n) {
    return 20.0f * std::pow(1000.0f, n);
}

float springHz(float n) {
    return std::pow(80.0f, n);
}

float driveDb(float n) {
    return toBipolar(n) * (n < 0.5f ? 24.0f : 42.0f);
}

float bitDepth(float n) {
    return 12.0f - 11.0f * n;
}

float reducedRateHz(float n) {
    return 2800.0f * std::pow(24000.0f / 2800.0f, 1.0f - n);
}

float flangerHz(float n) {
    return 0.03f * std::pow(300.0f, n);
}

float volumeDb(float n) {
    return n <= 0.0001f ? -120.0f : 40.0f * std::log10(n * 1.27f);
}

float delayBeats(float n) {
    return std::max(n * 127.0f, 0.5f) / 64.0f;
}

float thresholdDb(float n) {
    return -60.0f * (1 - n);
}

float ratio(float n) {
    return 1.0f / (1.0f - 0.95f * n);
}

float attackSeconds(float n) {
    return 0.0003f * std::pow(1000.0f / 3, n);
}

float releaseSeconds(float n) {
    return 0.01f * std::pow(100.0f, n);
}

float ceilingDb(float n) {
    return -12.0f * (1 - n);
}

float shiftHz(float n) {
    const float b = toBipolar(n);
    return 2000.0f * b * b * b;
}

float chorusMs(float n) {
    return 1.0f + 39.0f * n;
}
} // namespace units

// ------------------------------------------------------------------------------------------- locale-independent
// numbers

float parseNumber(std::string_view text) {
    size_t i = 0;
    while (i < text.size() && text[i] == ' ')
        ++i;
    const bool negative = i < text.size() && text[i] == '-';
    if (i < text.size() && (text[i] == '-' || text[i] == '+'))
        ++i;
    const auto isDigit = [&] { return i < text.size() && text[i] >= '0' && text[i] <= '9'; };
    double value = 0.0;
    for (; isDigit(); ++i)
        value = value * 10 + (text[i] - '0');
    if (i < text.size() && (text[i] == '.' || text[i] == ',')) {
        ++i;
        for (double place = 0.1; isDigit(); ++i, place *= 0.1)
            value += (text[i] - '0') * place;
    }
    return static_cast<float>(negative ? -value : value);
}

std::string formatNumber(float value, int decimals) {
    std::string text = print("%.*f", decimals, static_cast<double>(value));
    std::replace(text.begin(), text.end(), ',', '.');
    return text;
}

} // namespace elasto
