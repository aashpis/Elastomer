/**
 * @file StepGrid.hpp
 * @brief The steps and their pages.
 */
#pragma once
#include "Widget.hpp"

namespace elasto::ui {

/// Note, on/off and lock tab of the sixteen steps on the open page.
class StepGrid final : public Widget {
public:
    using Widget::Widget;

    void draw(Canvas& canvas, const DrawState& state) override;

    void hover(Point at) override { hover_ = at; }

    void press(const Mouse& mouse) override;
    void drag(const Mouse& mouse) override;

    void release() override { grabbed_ = -1; }

    void secondaryClick(const Mouse& mouse) override;
    bool scroll(const Mouse& mouse, float amount) override;
    Tip tip(Point at) const override;

    int page() const { return page_; }

    void openPage(int page) { page_ = page; }

private:
    enum class Part { Note, Trigger, Lock };

    struct Hit {
        int step = -1;
        Part part = Part::Note;
    };

    Rect cell(int step, Part part) const;
    Hit hitAt(Point at) const;
    void drawNote(Canvas& canvas, int step, bool hovered) const;
    void drawTrigger(Canvas& canvas, int step, bool hovered) const;
    void drawLock(Canvas& canvas, int step, bool hovered) const;
    bool isPlaying(int step) const;
    float opacity(int step) const; ///< steps beyond the pattern length are faded

    static constexpr int kShownNoteRange = 24;

    int first() const { return page_ * kPageSteps; }

    int page_ = 0;
    int grabbed_ = -1;
    float dragNote_ = 0;
    Point hover_;
};

/// Chooses the page of a StepGrid.
class PageButtons final : public Widget {
public:
    PageButtons(UiContext& context, StepGrid& grid) : Widget(context), grid_(grid) {}

    void draw(Canvas& canvas, const DrawState& state) override;

    void hover(Point at) override { hover_ = at; }

    void press(const Mouse& mouse) override;
    Tip tip(Point at) const override;

private:
    int pageAt(Point at) const;

    StepGrid& grid_;
    Point hover_;
};

} // namespace elasto::ui
