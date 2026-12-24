/**
 * @file SettingsPanel.hpp
 * @brief The settings dialog: light and dark mode, colours, text size, window size and helpers.
 */
#pragma once
#include "Controls.hpp"
#include "Widget.hpp"
#include <memory>
#include <vector>

namespace elasto::ui {

/// Saturation/brightness square with a hue bar for one colour role of the current mode.
class ColorPicker final : public Widget {
public:
    ColorPicker(UiContext& context, const Role& selected) : Widget(context), selected_(selected) {}

    void draw(Canvas& canvas, const DrawState& state) override;
    void press(const Mouse& mouse) override;
    void drag(const Mouse& mouse) override;
    void release() override;

private:
    enum class Grab { None, Square, Hue };
    static constexpr float kHueHeight = 16;

    Rect squareArea() const { return {bounds.x, bounds.y, bounds.w, bounds.h - kHueHeight - 8}; }

    Rect hueArea() const { return {bounds.x, bounds.bottom() - kHueHeight, bounds.w, kHueHeight}; }

    void pick(Point at);

    /// The colour being edited. Remembers the hue of greys, which RGB cannot store.
    Hsv current() const;

    const Role& selected_;
    Grab grab_ = Grab::None;
    Hsv editing_;
};

class SettingsPanel {
public:
    explicit SettingsPanel(UiContext& context);

    void setBounds(const Rect& window);

    const Rect& bounds() const { return bounds_; }

    void drawFrame(Canvas& canvas) const;

    const std::vector<std::unique_ptr<Widget>>& widgets() const { return widgets_; }

private:
    template <class W, class... Args>
    W* add(Args&&... args) {
        auto widget = std::make_unique<W>(ui_, std::forward<Args>(args)...);
        W* const raw = widget.get();
        widgets_.push_back(std::move(widget));
        return raw;
    }

    Widget* addButton(const std::string& text, Tip tip, std::function<void()> action,
                      std::function<bool()> active = {});
    Widget* addSwitch(const std::string& text, Tip tip, bool Settings::*option);

    /// A caption on the left of a row.
    struct Caption {
        std::string text;
        Point at;
        bool heading = false;
    };

    UiContext& ui_;
    Rect bounds_;
    Role selected_ = Role::OscA;
    std::vector<std::unique_ptr<Widget>> widgets_;
    std::vector<Caption> captions_;

    Widget *close_, *light_, *dark_, *smaller_, *larger_, *resetColors_, *motion_;
    std::vector<Widget*> schemes_, windowSizes_, switches_, swatches_;
    ColorPicker* picker_;
};

} // namespace elasto::ui
