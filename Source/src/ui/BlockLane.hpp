/**
 * @file BlockLane.hpp
 * @brief The arrangement as a row of blocks. Longer blocks are wider; if they don't fit, the row scrolls.
 */
#pragma once
#include "Widget.hpp"

namespace elasto::ui {

class BlockLane final : public Widget {
public:
    using Widget::Widget;

    void draw(Canvas& canvas, const DrawState& state) override;

    void hover(Point at) override { hover_ = at; }

    void press(const Mouse& mouse) override;
    void drag(const Mouse& mouse) override;
    void release() override;
    void secondaryClick(const Mouse& mouse) override;
    bool scroll(const Mouse& mouse, float amount) override;
    Tip tip(Point at) const override;

    bool isShared() const override { return true; }

    /// The selected block, or -1. Always valid, also after Undo.
    int selected() const;

    void select(int block) { selected_ = block; }

    void duplicateSelected();
    void removeSelected();

private:
    static constexpr int kNothing = -1, kAddTile = -2;

    std::vector<Rect> cells() const; ///< one per block, plus the tile that adds another
    int blockAt(Point at) const;     ///< index, kAddTile or kNothing
    int gapAt(float x) const;        ///< where a dragged block would go
    float overflow() const;          ///< how far the row can scroll
    int playing() const;             ///< the block that plays, or -1
    void followPlaying();
    void openAddMenu();
    void drawBlock(Canvas& canvas, const Rect& r, int block, bool hovered) const;
    void drawAddTile(Canvas& canvas, const Rect& r, bool hovered) const;

    Point hover_;
    int selected_ = kNothing, grabbed_ = kNothing;
    int followed_ = kNothing; ///< the block that was scrolled to last
    float offset_ = 0, grabbedAt_ = 0;
    Point pointer_;
    bool moving_ = false;
};

} // namespace elasto::ui
