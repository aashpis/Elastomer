/**
 * @file Performance.hpp
 * @brief Things to play: the XY pad and the on-screen keyboard.
 */
#pragma once
#include "Widget.hpp"

namespace elasto::ui {

/// Two-way controller that springs back to the centre.
class TouchPad final : public Widget {
public:
    using Widget::Widget;
    void draw(Canvas& canvas, const DrawState& state) override;

    bool isShared() const override { return true; }

    void press(const Mouse& mouse) override;

    void drag(const Mouse& mouse) override { move(mouse.at); }

    void release() override;
    Tip tip(Point) const override;

private:
    void move(Point at);
};

/// Six octaves, or fewer if the window is narrow.
class Keyboard final : public Widget {
public:
    using Widget::Widget;
    void draw(Canvas& canvas, const DrawState& state) override;

    bool isShared() const override { return true; }

    void press(const Mouse& mouse) override { play(noteAt(mouse.at)); }

    void drag(const Mouse& mouse) override { play(noteAt(mouse.at)); }

    void release() override { play(-1); }

    Tip tip(Point) const override;

private:
    static constexpr float kMinKeyWidth = 19;

    int firstNote() const;
    int whiteKeys() const;
    Rect keyArea(int note) const;
    int noteAt(Point at) const;
    void play(int note);
    bool isDown(int note) const;
    void drawBlackKey(Canvas& canvas, int note, Rgb face) const;
    void drawLetter(Canvas& canvas, int note, const Rect& area, Rgb ink) const;

    int playing_ = -1;
};

} // namespace elasto::ui
