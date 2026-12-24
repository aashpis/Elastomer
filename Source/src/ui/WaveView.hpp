/**
 * @file WaveView.hpp
 * @brief Wavetable display and editor of one oscillator.
 */
#pragma once
#include "Widget.hpp"
#include <array>
#include <vector>

namespace elasto::ui {

class WaveView final : public Widget {
public:
    enum class Mode { View, Draw, Harmonics };

    /// @param oscillator 0 for A, 1 for B
    WaveView(UiContext& context, int oscillator);

    Mode mode() const { return mode_; }

    /// Entering an editing mode copies the playing table to the oscillator's own slot if necessary.
    void setMode(Mode mode);

    void draw(Canvas& canvas, const DrawState& state) override;

    void hover(Point at) override { hover_ = at; }

    void press(const Mouse& mouse) override;
    void drag(const Mouse& mouse) override;
    void release() override;
    bool scroll(const Mouse& mouse, float amount) override;
    Tip tip(Point at) const override;

private:
    enum class Tool { Sine, Smooth, Morph, Frames, Count };
    enum class Grab { None, Position, Paint };
    static constexpr int kTools = static_cast<int>(Tool::Count);
    static constexpr int kStackedWaves = 14, kStackPoints = 90;

    int param(int forA, int forB) const { return oscillator_ == 0 ? forA : forB; }

    int positionParam() const { return param(p_aPos, p_bPos); }

    int frame() const;

    // editor geometry
    Rect canvasArea() const;
    Rect frameStrip() const;
    Rect toolArea(int index) const;

    void drawStack(Canvas& canvas);
    void drawWaveEditor(Canvas& canvas);
    void drawHarmonicsEditor(Canvas& canvas);
    void drawEditorFooter(Canvas& canvas, Point mouse);
    void refreshStack(int table);
    void useTool(Tool tool);
    void selectFrame(int index);
    void paint(Point at, bool first);
    void paintWave(Point at, bool first);
    void paintHarmonics(Point at, bool first);

    int oscillator_;
    Role role_;
    Mode mode_ = Mode::View;
    Grab grab_ = Grab::None;
    int frame_ = 0;
    float dragPosition_ = 0;
    Point lastPaint_;               ///< Draw: x in samples, y in -1..1. Harmonics: x in bars, y as level
    UserFrame strokeSource_{};      ///< Harmonics: the wave before the current stroke ...
    HarmonicLevels strokeLevels_{}; ///< ... and the levels painted so far
    Point hover_;

    // the waves in the background only change with the table, so they are computed once
    std::array<std::array<float, kStackPoints>, kStackedWaves> stack_{};
    int stackTable_ = -1;
    unsigned stackRevision_ = 0;
};

} // namespace elasto::ui
