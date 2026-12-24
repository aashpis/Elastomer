/**
 * @file SequenceSlots.hpp
 * @brief The sixteen sequences: click to play, plus their menu.
 */
#pragma once
#include "Widget.hpp"

namespace elasto::ui {

/// Colour of a sequence. Follows the theme, so it suits every colour scheme.
Rgb sequenceColor(const Theme& theme, int color);

/// Opens the menu with everything that can be done to the shown sequence.
void openSequenceMenu(UiContext& context, const Rect& anchor);

class SequenceSlots final : public Widget {
public:
    using Widget::Widget;

    void draw(Canvas& canvas, const DrawState& state) override;

    void hover(Point at) override { hover_ = at; }

    void press(const Mouse& mouse) override;
    void secondaryClick(const Mouse& mouse) override;
    Tip tip(Point at) const override;

    static constexpr float kMinCell = 42, kMinHeight = 26;

private:
    int rows() const;
    Rect cell(int slot) const;
    int slotAt(Point at) const; ///< or -1
    void drawUsed(Canvas& canvas, int slot, const Rect& r, bool hovered) const;
    void drawEmpty(Canvas& canvas, int slot, const Rect& r, bool hovered) const;

    Point hover_;
};

} // namespace elasto::ui
