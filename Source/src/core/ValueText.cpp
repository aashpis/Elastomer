#include "ValueText.hpp"
#include "Math.hpp"
#include "Text.hpp"
#include <cctype>
#include <vector>

namespace elasto {
namespace {

std::string lower(std::string_view text) {
    std::string result(text);
    for (char& c : result)
        c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return result;
}

bool isDigit(char c) {
    return c >= '0' && c <= '9';
}

/// How a unit is typed, and what it is worth in the number that reading() returns.
struct Suffix {
    const char* text;
    float factor;
};

/// The first entry is the unit itself.
const std::vector<Suffix>& suffixes(ParamUnit unit) {
    static const std::vector<Suffix> kNone, kPercent{{"%", 1}}, kTime{{"ms", 1}, {"s", 1000}, {"sec", 1000}},
        kHz{{"hz", 1}, {"khz", 1000}, {"k", 1000}}, kSemis{{"st", 1}, {"semitones", 1}, {"semitone", 1}},
        kCents{{"ct", 1}, {"cents", 1}, {"cent", 1}}, kDb{{"db", 1}}, kBits{{"bit", 1}, {"bits", 1}},
        kBeats{{"/64", 1}}, kRatio{{": 1", 1}, {":1", 1}};
    switch (unit) {
    case ParamUnit::Percent:
    case ParamUnit::SignedPercent:
    case ParamUnit::DoublePercent:
        return kPercent;
    case ParamUnit::Time:
    case ParamUnit::AttackTime:
    case ParamUnit::ReleaseTime:
    case ParamUnit::ChorusMs:
    case ParamUnit::PreDelayMs:
        return kTime;
    case ParamUnit::Cutoff:
    case ParamUnit::SpringHz:
    case ParamUnit::FlangerHz:
    case ParamUnit::SampleRate:
    case ParamUnit::ShiftHz:
        return kHz;
    case ParamUnit::Semitones:
    case ParamUnit::SweepSemis:
    case ParamUnit::SpringSemis:
    case ParamUnit::FormantSemis:
        return kSemis;
    case ParamUnit::Cents:
        return kCents;
    case ParamUnit::EqGain:
    case ParamUnit::DriveDb:
    case ParamUnit::ClipDb:
    case ParamUnit::VolumeDb:
    case ParamUnit::MasterEqDb:
    case ParamUnit::ThresholdDb:
    case ParamUnit::GainDb:
    case ParamUnit::CeilingDb:
        return kDb;
    case ParamUnit::Bits:
        return kBits;
    case ParamUnit::Beats:
        return kBeats;
    case ParamUnit::Ratio:
        return kRatio;
    case ParamUnit::Number:
    case ParamUnit::Note:
    case ParamUnit::Named:
        break;
    }
    return kNone;
}

/// The number that formatValue() writes, always in the smaller unit: ms and Hz. Rises or falls steadily with `n`.
float reading(const ParamInfo& info, float n) {
    const float b = toBipolar(n);
    switch (info.unit) {
    case ParamUnit::Percent:
        return n * 100;
    case ParamUnit::SignedPercent:
    case ParamUnit::Cents:
        return b * 100;
    case ParamUnit::DoublePercent:
        return n * 200;
    case ParamUnit::Time:
        return units::seconds(n) * 1000;
    case ParamUnit::AttackTime:
        return units::attackSeconds(n) * 1000;
    case ParamUnit::ReleaseTime:
        return units::releaseSeconds(n) * 1000;
    case ParamUnit::ChorusMs:
        return units::chorusMs(n);
    case ParamUnit::PreDelayMs:
        return n * units::kPreDelayMs;
    case ParamUnit::Cutoff:
        return units::cutoffHz(n);
    case ParamUnit::SpringHz:
        return units::springHz(n);
    case ParamUnit::FlangerHz:
        return units::flangerHz(n);
    case ParamUnit::SampleRate:
        return units::reducedRateHz(n);
    case ParamUnit::ShiftHz:
        return units::shiftHz(n);
    case ParamUnit::SweepSemis:
        return b * units::kSweepSemis;
    case ParamUnit::SpringSemis:
        return b * units::kSpringSemis;
    case ParamUnit::FormantSemis:
        return b * units::kFormantSemis;
    case ParamUnit::EqGain:
        return b * units::kEqDb;
    case ParamUnit::DriveDb:
        return units::driveDb(n);
    case ParamUnit::ClipDb:
        return n * units::kClipDb;
    case ParamUnit::VolumeDb:
        return units::volumeDb(n);
    case ParamUnit::MasterEqDb:
        return b * units::kMasterEqDb;
    case ParamUnit::ThresholdDb:
        return units::thresholdDb(n);
    case ParamUnit::GainDb:
        return n * units::kMasterGainDb;
    case ParamUnit::CeilingDb:
        return units::ceilingDb(n);
    case ParamUnit::Bits:
        return units::bitDepth(n);
    case ParamUnit::Ratio:
        return units::ratio(n);
    default: // shown in knob units
        return info.min + n * (info.max - info.min);
    }
}

/// A word for one end of the range that is no number.
struct Word {
    const char* text;  ///< as formatValue() writes it, or null
    float norm;        ///< the position it stands for
    float numbersFrom; ///< position from which numbers are shown again
};

Word wordOf(const ParamInfo& info) {
    switch (info.unit) {
    case ParamUnit::Bits:
    case ParamUnit::SampleRate:
        return {"Off", 0, 0.005f};
    case ParamUnit::VolumeDb:
        return {"-inf", 0, 0.01f};
    default:
        return {nullptr, 0, 0};
    }
}

float toKnob(const ParamInfo& info, float n) {
    return info.min + std::clamp(n, 0.0f, 1.0f) * (info.max - info.min);
}

/// Reads "12", "-3.5" or "+7" at the start of `text` and removes it.
bool takeNumber(std::string_view& text, float& number) {
    size_t i = !text.empty() && (text[0] == '-' || text[0] == '+') ? 1 : 0;
    const size_t first = i;
    int separators = 0, digits = 0;
    for (; i < text.size() && (isDigit(text[i]) || text[i] == '.' || text[i] == ','); ++i)
        isDigit(text[i]) ? ++digits : ++separators;
    if (digits == 0 || digits > 9 || separators > 1 || i == first)
        return false;
    number = parseNumber(text.substr(0, i));
    text = trim(text.substr(i));
    return true;
}

TypedValue accept(float value) {
    return {true, value, {}};
}

TypedValue refuse(const ParamInfo& info, const char* why) {
    return {false, 0, std::string(why) + " Type a value " + describeRange(info) + "."};
}

TypedValue parseName(const ParamInfo& info, std::string_view text) {
    const int count = info.kind == ParamKind::Choice ? static_cast<int>(info.max) + 1 : namedCount(info);
    std::string names;
    for (int i = 0; i < count; ++i) {
        if (lower(text) == lower(info.choices[i]))
            return accept(info.kind == ParamKind::Choice
                              ? static_cast<float>(i)
                              : toKnob(info, (static_cast<float>(i) + 0.5f) / static_cast<float>(count)));
        names += (i == 0 ? "" : i == count - 1 ? " or " : ", ") + std::string(info.choices[i]);
    }
    return {false, 0, "Type " + names + "."};
}

/// "C#3", or a MIDI note number.
bool parseNote(std::string_view text, float& note) {
    static constexpr int kSemitones[] = {9, 11, 0, 2, 4, 5, 7}; // of a, b, c, d, e, f and g
    const std::string name = lower(text);
    if (name.empty() || name[0] < 'a' || name[0] > 'g')
        return false;
    int semitone = kSemitones[name[0] - 'a'];
    std::string_view rest = std::string_view(name).substr(1);
    if (!rest.empty() && (rest[0] == '#' || rest[0] == 'b')) {
        semitone += rest[0] == '#' ? 1 : -1;
        rest.remove_prefix(1);
    }
    float octave = 0;
    if (!takeNumber(rest, octave) || !rest.empty() || octave != std::floor(octave))
        return false;
    note = (octave + 2) * 12 + static_cast<float>(semitone); // middle C is C3
    return true;
}

} // namespace

std::string describeRange(const ParamInfo& info) {
    const Word word = wordOf(info);
    const auto text = [&](float n) { return formatValue(info, toKnob(info, n)); };
    std::string low = text(word.numbersFrom), high = text(1);
    if (reading(info, word.numbersFrom) > reading(info, 1))
        std::swap(low, high);
    return "from " + low + " to " + high + (word.text != nullptr ? std::string(", or ") + word.text : "");
}

TypedValue parseValue(const ParamInfo& info, std::string_view text) {
    text = trim(text);
    if (info.kind == ParamKind::Choice || info.unit == ParamUnit::Named)
        return parseName(info, text);
    if (text.empty())
        return refuse(info, "Nothing typed.");
    const Word word = wordOf(info);
    if (word.text != nullptr && lower(text) == lower(word.text))
        return accept(toKnob(info, word.norm));

    float number = 0;
    const bool isNote = info.unit == ParamUnit::Note && parseNote(text, number);
    if (!isNote) {
        if (!takeNumber(text, number))
            return refuse(info, "That is not a number.");
        if (!text.empty()) {
            const std::string typed = lower(text);
            const Suffix* found = nullptr;
            for (const Suffix& s : suffixes(info.unit))
                if (typed == s.text)
                    found = &s;
            if (found == nullptr)
                return refuse(info, "That unit doesn't fit here.");
            number *= found->factor;
        }
    }
    if (info.isStepped() && number != std::floor(number))
        return refuse(info, "Only whole numbers work here.");

    float from = word.numbersFrom, to = 1;
    const bool falling = reading(info, from) > reading(info, to);
    const float lowest = std::min(reading(info, from), reading(info, to)),
                highest = std::max(reading(info, from), reading(info, to));
    // The limits can be typed the way they are shown, which is rounded.
    const float rounding = info.isStepped() ? 0.0f : info.unit == ParamUnit::FlangerHz ? 0.005f : 0.051f;
    const auto slack = [rounding](float limit) {
        return std::max(rounding, rounding > 0 ? std::fabs(limit) * 0.004f : 0.0f);
    };
    if (number < lowest - slack(lowest))
        return refuse(info, "That is too low.");
    if (number > highest + slack(highest))
        return refuse(info, "That is too high.");
    if (info.isStepped())
        return accept(std::clamp(number, info.min, info.max));
    for (int i = 0; i < 40; ++i) { // the scales are curved, but all of them are steady
        const float middle = (from + to) / 2;
        ((reading(info, middle) < number) != falling ? from : to) = middle;
    }
    return accept(toKnob(info, (from + to) / 2));
}

TypedValue parseWhole(int low, int high, std::string_view text) {
    const std::string range = "Type a whole number from " + std::to_string(low) + " to " + std::to_string(high) + ".";
    text = trim(text);
    float number = 0;
    if (!takeNumber(text, number) || !text.empty())
        return {false, 0, "That is not a number. " + range};
    if (number != std::floor(number))
        return {false, 0, "Only whole numbers work here. " + range};
    if (number < static_cast<float>(low) || number > static_cast<float>(high))
        return {false, 0, (number < static_cast<float>(low) ? "That is too low. " : "That is too high. ") + range};
    return accept(number);
}

} // namespace elasto
