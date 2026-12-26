#include "Rack.hpp"
#include "Text.hpp"
#include <algorithm>

namespace elasto {
namespace {

constexpr const char* kOffPrefix = "off:";

// clang-format off
const char* const kSliceNames[] = {"1/4", "1/8", "1/8T", "1/16", "1/16T", "1/32", "1/64", nullptr};
const char* const kRepeatNames[] = {"2", "4", "8", "16", "Hold", nullptr};
const char* const kActiveNames[] = {"Off", "On", nullptr};
const char* const kVoiceCounts[] = {"1", "2", "3", nullptr};
const char* const kStageNames[] = {"4", "6", "8", "12", nullptr};
const char* const kCombShapes[] = {"Full", "Hollow", nullptr};
const char* const kCombPitches[] = {"Follow notes", "Fixed C3", nullptr};
const char* const kDelayTimes[] = {"1/64", "1/32", "1/16T", "1/16", "1/8T", "1/16D", "1/8", "1/4T", "1/8D", "1/4", "1/4D", "1/2", "1/1", nullptr};
const char* const kDelayModes[] = {"Stereo", "Ping-pong", nullptr};
// clang-format on

/// A knob that covers the whole range. `def` is in percent of it.
ParamInfo knob(const char* label, float def, ParamUnit unit, const char* help, const char* const* names = nullptr) {
    return {label, label, label, ParamKind::Unipolar, 0, 127, def * 1.27f, unit, names, kModulate | kLock, help};
}

/// A knob with its zero in the middle.
ParamInfo centred(const char* label, float def, ParamUnit unit, const char* help) {
    ParamInfo info = knob(label, def, unit, help);
    info.kind = ParamKind::Bipolar;
    return info;
}

ParamInfo none() {
    return {nullptr, nullptr, nullptr, ParamKind::Unipolar, 0, 127, 0, ParamUnit::Number, nullptr, kFixed, ""};
}

ParamInfo mix(float def) {
    return knob("Mix", def, ParamUnit::Percent, "Blends the effect with the untouched sound.");
}

using U = ParamUnit;

const std::array<EffectInfo, kEffectTypes>& table() {
    // The first five knobs of a slot can be moved by LFOs, so the most playable ones come first.
    static const std::array<EffectInfo, kEffectTypes> infos{{
        {"none", "Empty", "", {none(), none(), none(), none(), none(), none(), none(), none()}},
        {"vowel",
         "Vowel filter",
         "Makes anything speak: sweeps through A, E, I, O and U.",
         {knob("Vowel", 0, U::Percent, "Moves through A, E, I, O and U."),
          centred("Size", 50, U::FormantSemis, "Shifts the voice from giant to doll without changing the note."),
          knob("Focus", 60, U::Percent, "How clearly the vowel stands out."),
          knob("Wobble", 0, U::Percent, "How far the vowel swings back and forth on its own."),
          knob("Speed", 60, U::FlangerHz, "How fast the wobble is."),
          centred("Follow", 50, U::SignedPercent, "Louder sounds move the vowel up or down."), none(), mix(100)}},
        {"shifter",
         "Frequency shifter",
         "Moves every frequency by the same amount, which turns tones into metal and clangs.",
         {centred("Shift", 65, U::ShiftHz, "How far the frequencies move. Small amounts swirl, large ones clang."),
          knob("Feedback", 0, U::Percent, "Shifts the result again and again, for endless rising or falling."),
          knob("Delay", 10, U::PreDelayMs, "The time between two rounds of the feedback."),
          knob("Spread", 0, U::Percent, "Shifts the right side less, and beyond the middle the other way."), none(),
          none(), none(), mix(100)}},
        {"comb",
         "Comb",
         "A tuned resonator that rings like a string or a pipe.",
         {centred("Tune", 50, U::SpringSemis, "Moves the ringing note, in semitones."),
          knob("Decay", 70, U::Time, "How long it rings."),
          knob("Bright", 85, U::Cutoff, "How much of the highs keeps ringing."),
          knob("Spread", 15, U::Percent, "Detunes the left side against the right."),
          knob("Shape", 0, U::Named, "Full rings like a string, Hollow like a closed pipe.", kCombShapes),
          knob("Pitch", 0, U::Named, "Rings at the note you play, or always at the same one.", kCombPitches), none(),
          mix(50)}},
        {"stutter",
         "Stutter",
         "Catches a slice of the sound and repeats it in time with the song.",
         {knob("Slice", 50, U::Named, "The length of the slice that repeats.", kSliceNames),
          knob("Repeats", 30, U::Named, "How often a slice plays before a new one is caught.", kRepeatNames),
          knob("Fade", 0, U::Percent, "Makes each repeat quieter than the one before."),
          centred("Pitch", 50, U::FormantSemis, "Moves each repeat up or down, in semitones."),
          knob("Gate", 100, U::Percent, "How much of each slice is heard."),
          knob("Active", 100, U::Named, "Lock this to On for single steps to stutter only there.", kActiveNames),
          none(), mix(100)}},
        {"chorus",
         "Chorus",
         "Thickens the sound with slowly moving copies.",
         {knob("Rate", 45, U::FlangerHz, "How fast the copies move."),
          knob("Depth", 40, U::Percent, "How far the copies drift in pitch."),
          knob("Delay", 25, U::ChorusMs, "How far the copies lag behind."),
          knob("Width", 100, U::Percent, "Spreads the copies between left and right."),
          centred("Feedback", 50, U::SignedPercent, "Feeds the copies back, for a hollow or metallic edge."),
          knob("Voices", 90, U::Named, "The number of copies.", kVoiceCounts),
          knob("Tone", 90, U::Cutoff, "Removes the highs of the copies."), mix(50)}},
        {"phaser",
         "Phaser",
         "Sweeps soft notches through the sound.",
         {knob("Rate", 35, U::FlangerHz, "How fast the notches move."),
          knob("Depth", 60, U::Percent, "How far the notches move."),
          knob("Center", 55, U::Cutoff, "The frequency the notches move around."),
          centred("Feedback", 70, U::SignedPercent, "Sharpens the notches."),
          knob("Stereo", 40, U::Percent, "Lets the right side run ahead of the left."),
          knob("Stages", 30, U::Named, "More stages make more notches.", kStageNames), none(), mix(50)}},
        {"transient",
         "Transient shaper",
         "Makes hits sharper or softer, and tails longer or shorter.",
         {centred("Attack", 65, U::SignedPercent, "Raises or lowers the start of each hit."),
          centred("Sustain", 50, U::SignedPercent, "Raises or lowers what follows the start."),
          knob("Speed", 40, U::Percent, "Where the start ends. Low is a click, high is a whole thump."),
          centred("Output", 50, U::MasterEqDb, "Evens out the level."), none(), none(), none(), mix(100)}},
        {"widener",
         "Stereo widener",
         "Makes the sound wider while the low end stays in the middle.",
         {knob("Width", 65, U::DoublePercent, "0 % is mono, 100 % is unchanged, 200 % is very wide."),
          knob("Spread", 30, U::Percent, "Gives mono sounds a stereo image. It disappears cleanly in mono."),
          knob("Mono below", 27, U::Cutoff, "Everything below this stays in the middle."),
          centred("Balance", 50, U::SignedPercent, "Leans the sound to the left or right."), none(), none(), none(),
          mix(100)}},
        {"delay",
         "Delay",
         "Echoes in time with the song, apart from the built-in ones.",
         {knob("Feedback", 40, U::Percent, "How long the echoes go on. Above the middle they build up."),
          knob("Low cut", 30, U::Cutoff, "Removes the lows of the echoes."),
          knob("High cut", 85, U::Cutoff, "Removes the highs of the echoes."),
          knob("Send", 100, U::Percent, "How much goes into the echo. Lock it for echoes on single steps."),
          knob("Time", 65, U::Named, "The time between two echoes. T is a triplet, D is dotted.", kDelayTimes),
          knob("Mode", 100, U::Named, "Ping-pong echoes jump from side to side.", kDelayModes), none(), mix(35)}},
        {"reverb",
         "Reverb",
         "A second room, apart from the built-in one.",
         {knob("Size", 60, U::Percent, "From a metal tube to a hall."),
          knob("Decay", 45, U::Percent, "How long it rings out."),
          knob("Low cut", 35, U::Cutoff, "Removes the lows of the room."),
          knob("High cut", 90, U::Cutoff, "Removes the highs of the room."),
          knob("Pre-delay", 5, U::PreDelayMs, "A gap before the room answers."), none(), none(), mix(35)}},
    }};
    return infos;
}

} // namespace

const EffectInfo& effectInfo(EffectType type) {
    return table()[static_cast<size_t>(type)];
}

bool Rack::isEmpty() const {
    return std::all_of(slots.begin(), slots.end(), [](const RackSlot& s) { return s.type == EffectType::None; });
}

std::string Rack::toText() const {
    std::string text;
    for (const RackSlot& s : slots)
        text += (text.empty() ? "" : ";") + std::string(s.on ? "" : kOffPrefix) + effectInfo(s.type).key;
    return text;
}

Rack Rack::parse(std::string_view text) {
    Rack rack;
    for (RackSlot& s : rack.slots) {
        std::string_view entry = trim(takeUntil(text, ';'));
        const std::string_view prefix = kOffPrefix;
        s.on = entry.substr(0, prefix.size()) != prefix;
        if (!s.on)
            entry.remove_prefix(prefix.size());
        for (int type = 0; type < kEffectTypes; ++type)
            if (entry == effectInfo(static_cast<EffectType>(type)).key)
                s.type = static_cast<EffectType>(type);
    }
    return rack;
}

} // namespace elasto
