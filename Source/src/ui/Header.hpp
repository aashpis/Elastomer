/**
 * @file Header.hpp
 * @brief The bar at the top (presets, output, settings) and the page tabs below it.
 */
#pragma once
#include "Controls.hpp"
#include "Displays.hpp"
#include <functional>
#include <memory>
#include <vector>

namespace elasto::ui {

/// Tabs for the two screens, and for pages in windows that are too small to show everything at once.
class TabBar final : public Widget {
public:
    TabBar(UiContext& context, std::function<void(int)> select) : Widget(context), select_(std::move(select)) {}

    void setPages(const std::vector<std::string>& titles, int current) {
        titles_ = titles;
        current_ = current;
    }

    void draw(Canvas& canvas, const DrawState& state) override;

    void hover(Point at) override { hover_ = at; }

    void press(const Mouse& mouse) override;

private:
    int tabAt(Point at) const;

    std::function<void(int)> select_;
    std::vector<std::string> titles_;
    int current_ = 0;
    Point hover_;
};

class Header {
public:
    Header(UiContext& context, std::function<void(int)> openScreen);

    /// Moves the screen switch into `bounds`, or into the header itself if that is empty.
    void placeScreenSwitch(const Rect& bounds, int current);

    void setBounds(const Rect& bounds);
    void drawFrame(Canvas& canvas) const;

    const std::vector<std::unique_ptr<Widget>>& widgets() const { return widgets_; }

    TabBar& screenSwitch() { return *screens_; }

private:
    template <class W, class... Args>
    W* add(Args&&... args) {
        auto widget = std::make_unique<W>(ui_, std::forward<Args>(args)...);
        W* const raw = widget.get();
        widgets_.push_back(std::move(widget));
        return raw;
    }

    void openPresetMenu();

    UiContext& ui_;
    Rect wordmark_, switch_; ///< the place for the switch inside the header
    std::vector<std::unique_ptr<Widget>> widgets_;
    Widget *previous_, *name_, *next_, *mutate_, *save_, *open_, *scope_, *output_, *mode_, *settings_;
    std::unique_ptr<TabBar> screens_;
};

} // namespace elasto::ui
