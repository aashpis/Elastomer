/**
 * @file Panel.hpp
 * @brief Groups of widgets with a title. Each panel arranges its content for whatever space the Layout gives it.
 */
#pragma once
#include "Controls.hpp"
#include "Layout.hpp"
#include "Widget.hpp"
#include <memory>
#include <string>
#include <vector>

namespace elasto::ui {

class Panel {
public:
    Panel(UiContext& context, std::string title, Role role) : ui_(context), title_(std::move(title)), role_(role) {}

    virtual ~Panel() = default;
    Panel(const Panel&) = delete;
    Panel& operator=(const Panel&) = delete;

    /// Places the content. Called whenever the window or the page changes.
    void setBounds(const Rect& bounds) {
        bounds_ = bounds;
        layout(bounds.inset(kPadding, kPaddingTop));
    }

    /// Called before every frame, for panels whose content depends on the session.
    virtual void refresh() {}

    /// Draws the background and the title; the widgets are drawn by the window.
    virtual void drawFrame(Canvas& canvas) const;

    const std::vector<std::unique_ptr<Widget>>& widgets() const { return widgets_; }

protected:
    static constexpr float kPadding = 12, kPaddingTop = 9;
    static constexpr float kTitleHeight = 23, kSpacing = 7;
    static constexpr float kKnobRow = 54; ///< smallest height of a row of knobs
    static constexpr float kTitleSize = 15, kControlHeight = Selector::kHeight;

    virtual void layout(Rect area) = 0;

    /// Creates a widget owned by this panel.
    template <class W, class... Args>
    W* add(Args&&... args) {
        auto widget = std::make_unique<W>(ui_, std::forward<Args>(args)...);
        W* const raw = widget.get();
        widgets_.push_back(std::move(widget));
        return raw;
    }

    Knob* addKnob(int param) { return add<Knob>(param, role_); }

    /// Spreads widgets over equal columns, in as many rows as `area` allows and the count requires.
    static void placeGrid(const std::vector<Widget*>& widgets, const Rect& area, float minWidth, float minHeight);
    static void placeColumns(const std::vector<Widget*>& widgets, const Rect& area, int columns);

    /// Rows needed for `count` cells of `minWidth` in `width`.
    static int rowsFor(int count, float width, float minWidth);

    UiContext& ui_;
    std::string title_;
    Role role_;
    Rect bounds_;

private:
    std::vector<std::unique_ptr<Widget>> widgets_;
};

/// Builds the panel for an id.
std::unique_ptr<Panel> makePanel(UiContext& context, PanelId id);

// Panels that live in files of their own; makePanel() uses these.
std::unique_ptr<Panel> makeSequencesPanel(UiContext& context);
std::unique_ptr<Panel> makeLauncherPanel(UiContext& context);
std::unique_ptr<Panel> makeArrangerPanel(UiContext& context);
std::unique_ptr<Panel> makeMasterPanel(UiContext& context, PanelId id);
std::unique_ptr<Panel> makeSlotPanel(UiContext& context, int slot);

} // namespace elasto::ui
