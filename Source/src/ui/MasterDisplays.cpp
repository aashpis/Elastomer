#include "MasterDisplays.hpp"
#include "core/Math.hpp"
#include "dsp/effects/Master.hpp"
#include <array>

namespace elasto::ui {
namespace {

constexpr float kLowestDb = -48;

/// Position of a level on a meter, 0..1.
float meterPosition(float db) {
    return std::clamp((db - kLowestDb) / -kLowestDb, 0.0f, 1.0f);
}

std::string printReduction(float db) {
    return db < 0.05f ? "0 dB" : "-" + formatNumber(db, 1) + " dB";
}

} // namespace

// ------------------------------------------------------------------------------------------------------------ EqCurve

EqCurve::EqCurve(UiContext& context) : Display(context, Role::Effects, {}) {}

Point EqCurve::handle(int band) const {
    const Rect r = area();
    return {r.x + r.w * session().norm(frequencyParam(band)), r.bottom() - r.h * session().norm(gainParam(band))};
}

int EqCurve::nearest(Point at) const {
    const auto distance = [&](int band) {
        const Point p = handle(band);
        return std::hypot(p.x - at.x, p.y - at.y);
    };
    int best = 0;
    for (int band = 1; band < MasterEq::kBands; ++band)
        if (distance(band) < distance(best))
            best = band;
    return best;
}

void EqCurve::draw(Canvas& canvas, const DrawState& state) {
    const Theme& theme = canvas.theme();
    canvas.display(bounds);
    const Rect r = area();
    const bool on = session().knob(p_eqOn) > 0.5f;
    for (float hz : {100.0f, 1000.0f, 10000.0f}) {
        const float x = r.x + r.w * std::log10(hz / 20) / 3;
        canvas.line({x, bounds.y + 1}, {x, bounds.bottom() - 1}, theme.grid);
        canvas.text(x + 4, bounds.bottom() - 9,
                    hz < 1000   ? "100 Hz"
                    : hz < 5000 ? "1 kHz"
                                : "10 kHz",
                    {Font::Regular, 11.5f, theme.softText});
    }
    canvas.line({r.x, r.centre().y}, {r.right(), r.centre().y}, theme.grid);

    const MasterEq::Bands bands = masterEqBands([this](int param) { return session().norm(param); });
    std::array<float, kPoints> path;
    for (size_t i = 0; i < path.size(); ++i)
        path[i] =
            MasterEq::responseDb(bands, units::cutoffHz(static_cast<float>(i) / (kPoints - 1))) / units::kMasterEqDb;
    const auto clip = canvas.clip(bounds.inset(1));
    canvas.curve(path.data(), kPoints, r, on ? theme.role(role_) : theme.faintText, 2.4f, on ? 0.13f : 0.0f);
    const int over = state.pressed ? grabbed_ : state.hovered ? nearest(hover_) : -1;
    for (int band = 0; band < MasterEq::kBands; ++band) {
        const Point p = handle(band);
        const float radius = band == over ? 7.5f : 6;
        canvas.shadow({p.x - radius, p.y - radius, 2 * radius, 2 * radius}, radius);
        canvas.fillCircle(p, radius, on ? theme.role(role_) : theme.softText);
        canvas.fillCircle(p, radius - 2.5f, theme.control);
    }
}

void EqCurve::press(const Mouse& mouse) {
    grabbed_ = nearest(mouse.at);
    x_ = session().norm(frequencyParam(grabbed_));
    y_ = session().norm(gainParam(grabbed_));
    if (session().knob(p_eqOn) < 0.5f)
        session().set(p_eqOn, 1); // nobody shapes a curve in order not to hear it
    session().beginEdit(frequencyParam(grabbed_));
    session().beginEdit(gainParam(grabbed_));
}

void EqCurve::drag(const Mouse& mouse) {
    if (grabbed_ < 0)
        return;
    const float speed = mouse.fine ? 0.1f : 1.0f;
    x_ += mouse.moved.x / area().w * speed;
    y_ -= mouse.moved.y / area().h * speed;
    const auto move = [this](int param, float position) {
        session().edit(param, fromNorm(param, std::clamp(position, 0.0f, 1.0f)));
    };
    move(frequencyParam(grabbed_), x_);
    move(gainParam(grabbed_), y_);
}

void EqCurve::release() {
    if (grabbed_ < 0)
        return;
    session().endEdit(gainParam(grabbed_));
    session().endEdit(frequencyParam(grabbed_));
    grabbed_ = -1;
}

bool EqCurve::doubleClick(const Mouse& mouse) {
    session().set(gainParam(nearest(mouse.at)), 0);
    return true;
}

Tip EqCurve::tip(Point at) const {
    static constexpr const char* kNames[] = {"Low band", "Mid band", "High band"};
    const int band = nearest(at);
    return {kNames[band], session().text(gainParam(band)) + " at " + session().text(frequencyParam(band)),
            "Drag up or down for the gain and sideways for the frequency. Double-click to make it flat."};
}

// ---------------------------------------------------------------------------------------------------- CompressorCurve

CompressorCurve::CompressorCurve(UiContext& context)
    : Display(context, Role::Effects,
              {"Compressor curve", "",
               "Quiet input is on the left, loud on the right. The bar shows how far the sound is turned down now."}) {}

void CompressorCurve::draw(Canvas& canvas, const DrawState&) {
    constexpr float kRange = 60, kMostReduction = 24;
    const Theme& theme = canvas.theme();
    canvas.display(bounds);
    const bool on = session().knob(p_cmpOn) > 0.5f;
    Rect r = bounds.inset(10, 8);

    const float reduction = Telemetry::read(session().telemetry()->compression);
    const Rect column = r.takeRight(46, 10);
    const Rect meter{column.right() - 8, column.y, 8, column.h};
    canvas.fill(meter, 3, theme.grid);
    canvas.fill({meter.x, meter.y, meter.w, meter.h * std::clamp(reduction / kMostReduction, 0.0f, 1.0f)}, 3,
                theme.role(role_));
    canvas.text(meter.x - 6, r.bottom() - 5, printReduction(reduction),
                {Font::Regular, 11.5f, theme.softText, Align::Right});

    const float threshold = units::thresholdDb(session().norm(p_mThr)), ratio = units::ratio(session().norm(p_mRat));
    std::array<float, kPoints> path;
    for (size_t i = 0; i < path.size(); ++i) {
        const float input = -kRange + kRange * static_cast<float>(i) / (kPoints - 1);
        path[i] = 1 + 2 * MasterCompressor::curveDb(input, threshold, ratio) / kRange;
    }
    canvas.line({r.x, r.bottom()}, {r.right(), r.y}, theme.grid);
    const float x = r.x + r.w * (1 + threshold / kRange);
    canvas.line({x, r.y}, {x, r.bottom()}, theme.grid);
    canvas.curve(path.data(), kPoints, r, on ? theme.role(role_) : theme.faintText, 2.4f);
}

// -------------------------------------------------------------------------------------------------------- LimiterMeter

LimiterMeter::LimiterMeter(UiContext& context)
    : Display(context, Role::Effects,
              {"Limiter meters", "",
               "The output level, with a line at the ceiling, and how far peaks are turned down now."}) {}

void LimiterMeter::draw(Canvas& canvas, const DrawState&) {
    constexpr float kMostReduction = 18;
    const Theme& theme = canvas.theme();
    canvas.display(bounds);
    const Telemetry& t = *session().telemetry();
    const Rect r = bounds.inset(10, 7);
    const bool on = session().knob(p_limOn) > 0.5f;

    Rect level = r.row(0, 2, 4), down = r.row(1, 2, 4);
    const float reduction = Telemetry::read(t.limiting);
    const float loudest = 20 * std::log10(std::max(Telemetry::read(t.peakLeft), Telemetry::read(t.peakRight)) + 1e-5f);
    const auto caption = [&](Rect& row, const char* name, const std::string& value) {
        const Rect text = row.takeTop(14, 2);
        canvas.textIn(text, name, {Font::Regular, 11.5f, theme.softText});
        canvas.textIn(text, value, {Font::Bold, 11.5f, theme.text, Align::Right});
    };
    caption(level, "Output", loudest < kLowestDb ? "Silent" : formatNumber(loudest, 1) + " dB");
    caption(down, "Turned down", printReduction(reduction));

    const auto bar = [](const Rect& row, float from, float to) {
        const float height = std::clamp(row.h, 3.0f, 9.0f);
        return Rect{row.x + row.w * from, row.y, row.w * (to - from), height};
    };
    canvas.fill(bar(level, 0, 1), 3, theme.grid);
    canvas.fill(bar(level, 0, meterPosition(loudest)), 3, theme.role(Role::Volume));
    if (on) {
        const float x = level.x + level.w * meterPosition(units::ceilingDb(session().norm(p_mCeil)));
        canvas.line({x, level.y - 2}, {x, level.y + std::clamp(level.h, 3.0f, 9.0f) + 2}, theme.text, 2);
    }
    canvas.fill(bar(down, 0, 1), 3, theme.grid);
    canvas.fill(bar(down, 1 - std::clamp(reduction / kMostReduction, 0.0f, 1.0f), 1), 3, theme.role(role_));
}

} // namespace elasto::ui
