/**
 * @file StepGrid.hpp
 * @brief The sixteen steps and the bars that edit the selected one.
 */
#pragma once
#include "Widget.hpp"

namespace elasto::ui {

/// Note, on/off and lock tab of every step.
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

    int grabbed_ = -1;
    float dragNote_ = 0;
    Point hover_;
};

/// One property of the selected step: note, velocity, gate or rolls.
class StepBar final : public Widget {
public:
    enum class Field { Note, Velocity, Gate, Rolls };

    StepBar(UiContext& context, Field field) : Widget(context), field_(field) {}

    void draw(Canvas& canvas, const DrawState& state) override;
    void press(const Mouse&) override;
    void drag(const Mouse& mouse) override;
    bool scroll(const Mouse& mouse, float amount) override;
    Tip tip(Point) const override;

private:
    struct Info {
        const char* name;
        int low, high;
        const char* help;
    };

    const Info& info() const;
    int& fieldOf(Step& step) const;
    int current() const;
    void change(float value);

    Field field_;
    float dragValue_ = 0;
};

} // namespace elasto::ui
