/**
 * @file MasterDisplays.hpp
 * @brief Graphs of the master chain: the equalizer curve with its handles, the compressor curve and the limiter meters.
 */
#pragma once
#include "Displays.hpp"

namespace elasto::ui {

/// Shows the curve and lets the three bands be dragged: sideways for the frequency, up and down for the gain.
class EqCurve final : public Display {
public:
    explicit EqCurve(UiContext& context);

    void draw(Canvas& canvas, const DrawState& state) override;

    void hover(Point at) override { hover_ = at; }

    void press(const Mouse& mouse) override;
    void drag(const Mouse& mouse) override;
    void release() override;
    bool doubleClick(const Mouse& mouse) override;
    Tip tip(Point at) const override;

    bool isInteractive() const override { return true; }

    bool isShared() const override { return true; }

private:
    Rect area() const { return bounds.inset(10, 9); }

    Point handle(int band) const;
    int nearest(Point at) const; ///< the closest band

    static int gainParam(int band) { return p_mLowG + 2 * band; }

    static int frequencyParam(int band) { return p_mLowF + 2 * band; }

    Point hover_;
    int grabbed_ = -1;
    float x_ = 0, y_ = 0; ///< of the grabbed handle, normalised and not yet clamped
};

/// Input level against output level, with the present gain reduction beside it.
class CompressorCurve final : public Display {
public:
    explicit CompressorCurve(UiContext& context);
    void draw(Canvas& canvas, const DrawState& state) override;
};

/// Output level against the ceiling, and how far peaks are being turned down.
class LimiterMeter final : public Display {
public:
    explicit LimiterMeter(UiContext& context);
    void draw(Canvas& canvas, const DrawState& state) override;
};

} // namespace elasto::ui
