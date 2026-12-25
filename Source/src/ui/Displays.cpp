#include "Displays.hpp"
#include "core/Math.hpp"
#include "dsp/Envelope.hpp"
#include "dsp/Lfo.hpp"
#include <array>

namespace elasto::ui {
namespace {

constexpr float kLineWidth = 2.4f, kTint = 0.13f;

std::string printMs(float seconds) {
    return seconds < 1 ? formatNumber(seconds * 1000, 0) + " ms" : formatNumber(seconds, 1) + " s";
}

} // namespace

// --------------------------------------------------------------------------------------------------------------- pitch

PitchDisplay::PitchDisplay(UiContext& context)
    : Display(context, Role::Pitch, {"Pitch path", "", "How the pitch of a note moves: the sweep plus the spring."}) {}

void PitchDisplay::draw(Canvas& canvas, const DrawState&) {
    std::array<float, kNumParams> values;
    for (int p = 0; p < kNumParams; ++p)
        values[static_cast<size_t>(p)] = live(p);
    const auto at = [&](int p) { return values[static_cast<size_t>(p)]; };

    const bool springs = std::fabs(at(p_sAmt) - 0.5f) > 0.01f;
    const float sweep = units::seconds(at(p_pTime)) * 1.3f, wobble = springs ? 7 / units::springHz(at(p_sRate)) : 0.0f;
    const float span = std::clamp(std::max(sweep, wobble), 0.05f, 4.0f);

    std::array<float, kPoints> path;
    float highest = 14; // semitones; keeps small movements looking small
    for (size_t i = 0; i < path.size(); ++i) {
        path[i] = pitchGesture(values.data(), span * static_cast<float>(i) / (kPoints - 1));
        highest = std::max(highest, std::fabs(path[i]) * 1.15f);
    }
    for (float& y : path)
        y /= highest;

    canvas.display(bounds);
    const Rect area = bounds.inset(10, 8);
    const Theme& theme = canvas.theme();
    canvas.line({area.x, area.centre().y}, {area.right(), area.centre().y}, theme.grid);
    canvas.curve(path.data(), kPoints, area, theme.role(role_), kLineWidth, kTint);
    canvas.text(area.right(), area.bottom() - 5, printMs(span), {Font::Regular, 11.5f, theme.softText, Align::Right});
}

// -------------------------------------------------------------------------------------------------------------- volume

VolumeDisplay::VolumeDisplay(UiContext& context)
    : Display(context, Role::Volume,
              {"Volume path", "", "How loud a note is over time: attack, hold, decay, sustain and release."}) {}

void VolumeDisplay::draw(Canvas& canvas, const DrawState&) {
    const float attack = live(p_atk) < .001f ? 0 : units::seconds(live(p_atk));
    const float hold = live(p_hold) > .995f ? .5f : units::seconds(live(p_hold));
    const float decay = units::seconds(live(p_dec)), release = units::seconds(live(p_rel));
    const float sustain = live(p_sus) * live(p_sus), steepness = curveSteepness(live(p_snap));

    // Square roots compress the times, so that a 5 ms attack is still visible next to a 5 s release.
    constexpr float kSustainWidth = 0.25f;
    const float widths[5] = {std::sqrt(attack), std::sqrt(hold), std::sqrt(decay), kSustainWidth, std::sqrt(release)};
    float total = 0;
    for (float w : widths)
        total += w;

    std::array<float, kPoints> path;
    for (size_t i = 0; i < path.size(); ++i) {
        float x = total * static_cast<float>(i) / (kPoints - 1);
        int stage = 0;
        while (stage < 4 && x > widths[stage])
            x -= widths[stage++];
        const float progress = widths[stage] > 0 ? x / widths[stage] : 1.0f;
        float level = 1;
        switch (stage) {
        case 0:
            level = progress;
            break;
        case 1:
            break;
        case 2:
            level = sustain + (1 - sustain) * decayCurve(progress, steepness);
            break;
        case 3:
            level = sustain;
            break;
        default:
            level = sustain * decayCurve(progress, std::max(steepness, 2.0f));
            break;
        }
        path[i] = level;
    }

    canvas.display(bounds);
    Rect area = bounds.inset(10, 9);
    const Theme& theme = canvas.theme();
    const Telemetry* const telemetry = session().telemetry();
    const float level = telemetry != nullptr ? Telemetry::read(telemetry->level) : 0.0f;
    const Rect meter = area.takeRight(4, 8);
    canvas.fill(meter, 2, theme.grid);
    canvas.fill({meter.x, meter.bottom() - meter.h * level, meter.w, meter.h * level}, 2, theme.role(role_));
    // The curve is drawn around the middle of its area, so doubling the height puts zero on the bottom edge.
    canvas.curve(path.data(), kPoints, {area.x, area.y, area.w, area.h * 2}, theme.role(role_), kLineWidth, kTint);
}

// -------------------------------------------------------------------------------------------------------------- filter

FilterDisplay::FilterDisplay(UiContext& context)
    : Display(context, Role::Filter,
              {"Filter curve", "", "Which frequencies pass, from 20 Hz on the left to 20 kHz on the right."}) {}

void FilterDisplay::draw(Canvas& canvas, const DrawState&) {
    constexpr float kOctaves = 15.875f, kReferenceHz = 32.7f; // key tracking is drawn for C3
    const int track = session().liveChoice(p_track);
    const float base = live(p_base), top = base + live(p_width);
    const float highHz = (track & 1) != 0 ? kReferenceHz * std::pow(2.0f, base * kOctaves) : units::cutoffHz(base);
    const float lowHz =
        (track & 2) != 0 ? kReferenceHz * std::pow(2.0f, top * kOctaves) : units::cutoffHz(std::min(top, 1.1f));
    const auto damping = [](float knob) { return 1.35f * std::pow(1 - knob, 1.6f) + .025f; };
    const float highK = damping(live(p_hpq)), lowK = damping(live(p_lpq));
    const bool steep = session().liveChoice(p_slope) == 1;
    const auto denominator = [](float w, float k) { return std::sqrt((1 - w * w) * (1 - w * w) + k * k * w * w); };

    std::array<float, kPoints> path;
    for (size_t i = 0; i < path.size(); ++i) {
        const float hz = units::cutoffHz(static_cast<float>(i) / (kPoints - 1)), a = hz / highHz, b = hz / lowHz;
        float gain = a * a / denominator(a, highK) / denominator(b, lowK);
        if (steep)
            gain *= a * a / denominator(a, 1.3f) / denominator(b, 1.3f);
        const float db = 20 * std::log10(gain + 1e-6f);
        path[i] = std::clamp((db + 40) / 64, 0.0f, 1.0f); // -40 dB on the bottom edge, +24 dB at the top
    }
    canvas.display(bounds);
    const Rect area = bounds.inset(10, 8);
    const Theme& theme = canvas.theme();
    for (float hz : {100.0f, 1000.0f, 10000.0f}) {
        const float x = area.x + area.w * std::log10(hz / 20) / 3;
        canvas.line({x, area.y}, {x, area.bottom()}, theme.grid);
    }
    canvas.curve(path.data(), kPoints, {area.x, area.y, area.w, area.h * 2}, theme.role(role_), kLineWidth, kTint);
}

// ----------------------------------------------------------------------------------------------------------------- LFO

LfoDisplay::LfoDisplay(UiContext& context, int index)
    : Display(context, Role::Modulation,
              {"LFO movement", "", "Two cycles of this LFO. The dot shows where it is right now."}),
      index_(index) {}

void LfoDisplay::draw(Canvas& canvas, const DrawState&) {
    const auto choice = [&](LfoField f) { return static_cast<int>(session().value(lfoParam(index_, f))); };
    const float depth = toBipolar(session().norm(lfoParam(index_, kLfoDepth)));
    const float interlace = session().norm(lfoParam(index_, kLfoInterlace));
    const auto trigger = static_cast<LfoTrigger>(choice(kLfoTrigger));
    const auto shape = static_cast<LfoShape>(choice(kLfoShape));
    const float size = (0.25f + 0.72f * std::fabs(depth)) * (depth < 0 ? -1.0f : 1.0f);

    std::array<float, kPoints> path;
    for (size_t i = 0; i < path.size(); ++i) {
        const float x = static_cast<float>(i) / (kPoints - 1);
        float cycles = x * 2;
        if (trigger >= LfoTrigger::One)
            cycles = std::min(cycles, trigger == LfoTrigger::One ? .999f : .5f);
        float y = lfoValue(shape, wrap01(cycles), std::sin(std::floor(cycles * 4 + 1) * 12.9f));
        if (interlace > .002f && wrap01(x * (2 + interlace * 30)) > .5f)
            y = 0;
        path[i] = y * size;
    }
    canvas.display(bounds);
    const Theme& theme = canvas.theme();
    const Rect area = bounds.inset(8, 6);
    const bool used = std::fabs(depth) > .01f && choice(kLfoTarget) > 0;
    canvas.curve(path.data(), kPoints, area, used ? theme.role(role_) : theme.faintText, 2, used ? kTint : 0.0f,
                 used ? 1.0f : 0.6f);
    if (used && session().isSounding()) {
        const float out = Telemetry::read(session().telemetry()->lfos[static_cast<size_t>(index_)]);
        canvas.fillCircle({area.right() - 1, area.y + area.h * (0.5f - 0.5f * out * size)}, 3, theme.text);
    }
}

// --------------------------------------------------------------------------------------------------------------- scope

Scope::Scope(UiContext& context)
    : Display(context, Role::OscA, {"Output", "", "The sound leaving the plugin, with left and right level."}) {}

void Scope::draw(Canvas& canvas, const DrawState&) {
    const Theme& theme = canvas.theme();
    canvas.display(bounds);
    const Telemetry* const t = session().telemetry();
    if (t == nullptr)
        return;
    Rect area = bounds.inset(9, 5);
    for (const auto* peak : {&t->peakRight, &t->peakLeft}) {
        const float db = 20 * std::log10(Telemetry::read(*peak) + 1e-5f),
                    level = std::clamp((db + 48) / 48, 0.0f, 1.0f);
        const Rect meter = area.takeRight(4, 3);
        canvas.fill(meter, 2, theme.grid);
        canvas.fill({meter.x, meter.bottom() - meter.h * level, meter.w, meter.h * level}, 2,
                    level > 0.97f ? theme.danger : theme.role(Role::Volume));
    }
    area.takeRight(4);

    constexpr int kMask = Telemetry::kScopeSize - 1, kShown = 500;
    const int head = Telemetry::read(t->scopeHead);
    const auto sample = [&](int i) { return Telemetry::read(t->scope[static_cast<size_t>((head + i) & kMask)]); };
    int start = 0; // begin at an upward zero crossing, so that the picture stands still
    while (start < 480 && !(sample(start) <= 0 && sample(start + 1) > 0))
        ++start;
    std::array<float, kPoints> path;
    for (size_t i = 0; i < path.size(); ++i)
        path[i] = sample(start + static_cast<int>(i) * kShown / kPoints) * 1.15f;
    canvas.curve(path.data(), kPoints, area, theme.role(role_), 1.8f);
}

} // namespace elasto::ui
