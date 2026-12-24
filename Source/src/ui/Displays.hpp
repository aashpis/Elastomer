/**
 * @file Displays.hpp
 * @brief Graphs of pitch, volume, filter and LFOs, and the output scope. They show the sound as it is modulated.
 */
#pragma once
#include "Widget.hpp"

namespace elasto::ui {

/// Common parts of the graphs: background, live values and a tooltip.
class Display : public Widget {
public:
    Display(UiContext& context, Role role, Tip tip) : Widget(context), role_(role), tip_(std::move(tip)) {}

    Tip tip(Point) const override { return tip_; }

    bool isInteractive() const override { return false; }

protected:
    static constexpr int kPoints = 160;

    /// Normalised value after locks and modulation.
    float live(int param) const { return session().liveNorm(param); }

    Role role_;

private:
    Tip tip_;
};

class PitchDisplay final : public Display {
public:
    explicit PitchDisplay(UiContext& context);
    void draw(Canvas& canvas, const DrawState& state) override;
};

class VolumeDisplay final : public Display {
public:
    explicit VolumeDisplay(UiContext& context);
    void draw(Canvas& canvas, const DrawState& state) override;
};

class FilterDisplay final : public Display {
public:
    explicit FilterDisplay(UiContext& context);
    void draw(Canvas& canvas, const DrawState& state) override;
};

class LfoDisplay final : public Display {
public:
    LfoDisplay(UiContext& context, int index);
    void draw(Canvas& canvas, const DrawState& state) override;

private:
    int index_;
};

/// Waveform and level of the output.
class Scope final : public Display {
public:
    explicit Scope(UiContext& context);
    void draw(Canvas& canvas, const DrawState& state) override;
};

} // namespace elasto::ui
