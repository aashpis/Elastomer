/**
 * @file SequenceSlots.hpp
 * @brief The sixteen sequences: click to play, plus their menu. A thin row, or large pads with a view of the steps.
 */
#pragma once
#include "Widget.hpp"

namespace elasto::ui {

/// Colour of a sequence. Follows the theme, so it suits every colour scheme.
Rgb sequenceColor(const Theme& theme, int color);

/// "3  Bubble", for menus and buttons.
std::string sequenceTitle(const Session& session, int slot);

/// The notes of a sequence as small marks, higher for higher notes. Steps with nothing but locks get a dot below.
void drawStepMarks(Canvas& canvas, const Session& session, int slot, const Rect& area, Rgb ink);

/// "32 steps of 1/16".
std::string describeTiming(const Session& session, int slot);

/// Appends a sequence to the arrangement and says so.
void addToArrangement(UiContext& context, int slot);

/// Opens the menu with everything that can be done to the shown sequence.
void openSequenceMenu(UiContext& context, const Rect& anchor);

class SequenceSlots final : public Widget {
public:
    enum class Style { Row, Pads };

    SequenceSlots(UiContext& context, Style style) : Widget(context), style_(style) {}

    void draw(Canvas& canvas, const DrawState& state) override;

    void hover(Point at) override { hover_ = at; }

    void press(const Mouse& mouse) override;
    void secondaryClick(const Mouse& mouse) override;
    Tip tip(Point at) const override;

    static constexpr float kMinCell = 42, kMinHeight = 26, kMinPad = 96;

private:
    int columns() const;
    Rect cell(int slot) const;
    int slotAt(Point at) const; ///< or -1
    void drawUsed(Canvas& canvas, int slot, const Rect& r, bool hovered) const;
    void drawEmpty(Canvas& canvas, int slot, const Rect& r, bool hovered) const;

    Style style_;
    Point hover_;
};

} // namespace elasto::ui
