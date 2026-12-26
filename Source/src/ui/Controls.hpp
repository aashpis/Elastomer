/**
 * @file Controls.hpp
 * @brief The general-purpose controls: knob, selector, value bar, number bar and button.
 */
#pragma once
#include "Widget.hpp"

namespace elasto::ui {

inline constexpr const char* kTypingHint = " Double-click to type a value.";

/// Asks for a whole number that is not a parameter. `set` is only called with valid ones.
void askForWhole(UiContext& context, const std::string& name, int low, int high, int current,
                 std::function<void(int)> set);

/// Shared behaviour of controls that edit one parameter.
class ParamControl : public Widget {
public:
    ParamControl(UiContext& context, int param, Role role) : Widget(context), param_(param), role_(role) {}

    void secondaryClick(const Mouse&) override { session().clearLockOrReset(param_); }

    Tip tip(Point) const override;

    bool isShared() const override { return isGlobalParam(param_); }

    /// Lets the user type a value.
    bool doubleClick(const Mouse&) override;

protected:
    /// Accent of this control, or the lock colour while a lock is shown.
    Rgb accent(const Theme& theme) const { return theme.role(session().showsLock(param_) ? Role::Locks : role_); }

    /// Continues a drag; `distance` is in fractions of the whole range.
    void dragBy(float distance, bool fine);
    void beginDrag();
    void endDrag();

    int param_;
    Role role_;

private:
    float dragPosition_ = 0;
};

/// Rotary control with its name below. Shows the value instead of the name while it is used.
class Knob final : public ParamControl {
public:
    using ParamControl::ParamControl;

    void draw(Canvas& canvas, const DrawState& state) override;

    void press(const Mouse&) override { beginDrag(); }

    void drag(const Mouse& mouse) override;

    void release() override { endDrag(); }

    bool scroll(const Mouse& mouse, float amount) override;

    static constexpr float kMinWidth = 47, kMinHeight = 56;
};

/// Drop-down list for a choice, or for a modulation target.
class Selector final : public ParamControl {
public:
    /// @param prefix shown before the value, for choices such as "Off" that say nothing on their own
    Selector(UiContext& context, int param, Role role, std::string prefix = {})
        : ParamControl(context, param, role), prefix_(std::move(prefix)) {}

    void draw(Canvas& canvas, const DrawState& state) override;
    void press(const Mouse&) override;

    bool doubleClick(const Mouse&) override { return false; } // the list shows everything that is possible

    Tip tip(Point) const override;
    bool scroll(const Mouse& mouse, float amount) override;

    static constexpr float kHeight = 23;

private:
    std::vector<MenuItem> items() const;
    std::string prefix_;
};

/// Flat horizontal slider with its name and value inside.
class ValueBar final : public ParamControl {
public:
    ValueBar(UiContext& context, int param, Role role, std::string name)
        : ParamControl(context, param, role), name_(std::move(name)) {}

    void draw(Canvas& canvas, const DrawState& state) override;

    void press(const Mouse&) override { beginDrag(); }

    void drag(const Mouse& mouse) override { dragBy((mouse.moved.x - mouse.moved.y) / 140, mouse.fine); }

    void release() override { endDrag(); }

    bool scroll(const Mouse& mouse, float amount) override;

private:
    std::string name_;
};

/// Flat slider for a whole number that is not a parameter, such as the note of a step or the repeats of a block.
class NumberBar final : public Widget {
public:
    struct Look {
        const char* name;
        int low, high;
        const char* help;
        Role role = Role::Locks;
        std::function<bool()> enabled;
        const char* hint;                      ///< shown when it is used while disabled
        std::function<std::string(int)> print; ///< plain number if empty
        bool shared = false;                   ///< see Widget::isShared()
    };

    NumberBar(UiContext& context, Look look, std::function<int()> get, std::function<void(int)> set)
        : Widget(context), look_(std::move(look)), get_(std::move(get)), set_(std::move(set)) {}

    void draw(Canvas& canvas, const DrawState& state) override;
    void press(const Mouse&) override;
    void drag(const Mouse& mouse) override;
    bool doubleClick(const Mouse&) override;
    bool scroll(const Mouse& mouse, float amount) override;

    Tip tip(Point) const override { return {look_.name, "", std::string(look_.help) + kTypingHint}; }

    bool isShared() const override { return look_.shared; }

private:
    void change(float value);

    Look look_;
    std::function<int()> get_;
    std::function<void(int)> set_;
    float dragValue_ = 0;
};

/// Push button. Label, state and action are supplied by the owner.
class Button final : public Widget {
public:
    struct Look {
        std::string text;
        std::optional<Canvas::Icon> icon;
        Role role = Role::Text;
        Tip tip;
        std::function<bool()> active;           ///< filled with the accent while true
        std::function<bool()> enabled;          ///< faded and inert while false
        std::function<std::string()> liveText;  ///< replaces `text`
        std::function<Canvas::Icon()> liveIcon; ///< replaces `icon`
        bool primary = false;                   ///< always filled with the accent
        bool opensMenu = false;                 ///< looks like a Selector
    };

    Button(UiContext& context, Look look, std::function<void()> action)
        : Widget(context), look_(std::move(look)), action_(std::move(action)) {}

    void draw(Canvas& canvas, const DrawState& state) override;
    void press(const Mouse&) override;

    Tip tip(Point) const override { return look_.tip; }

private:
    bool isEnabled() const { return !look_.enabled || look_.enabled(); }

    Look look_;
    std::function<void()> action_;
};

/// Draws the raised face shared by buttons, selectors and steps.
void drawControlFace(Canvas& canvas, const Rect& bounds, const Widget::DrawState& state, float radius = 6);

} // namespace elasto::ui
