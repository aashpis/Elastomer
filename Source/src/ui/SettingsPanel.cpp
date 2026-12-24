#include "SettingsPanel.hpp"

namespace elasto::ui {
namespace {

constexpr float kRow = 27, kGap = 8;

/// A colour scheme as a clickable card with its main colours.
class SchemeCard final : public Widget {
public:
    SchemeCard(UiContext& context, const ColorScheme& scheme) : Widget(context), scheme_(scheme) {}

    void draw(Canvas& canvas, const DrawState& state) override {
        const Theme& theme = canvas.theme();
        const Palette& p = palette();
        canvas.shadow(bounds, 6, state.hovered ? 1.5f : 1.0f);
        canvas.fill(bounds, 6, p[Role::Panels]);
        const bool chosen = ui.settings.light == scheme_.light && ui.settings.night == scheme_.dark;
        canvas.outline(bounds, 6, chosen ? theme.text : theme.line, chosen ? 2 : 1);
        Rect inner = bounds.inset(9, 0);
        for (Role role : {Role::Locks, Role::Filter, Role::Volume, Role::OscB, Role::OscA})
            canvas.fillCircle(inner.takeRight(9, 2).centre(), 4.5f, p[role]);
        canvas.textIn(inner, scheme_.name, {Font::Bold, 13, p[Role::Text]});
    }

    void press(const Mouse&) override {
        ui.settings.light = scheme_.light;
        ui.settings.night = scheme_.dark;
        ui.shell.settingsChanged();
    }

    Tip tip(Point) const override {
        return {scheme_.name, "", "Uses this set of colors for light and dark mode. It replaces your own changes."};
    }

private:
    const Palette& palette() const { return ui.settings.dark ? scheme_.dark : scheme_.light; }

    const ColorScheme& scheme_;
};

/// One colour role; clicking it selects it for the picker.
class Swatch final : public Widget {
public:
    Swatch(UiContext& context, Role role, Role& selected) : Widget(context), role_(role), selected_(selected) {}

    void draw(Canvas& canvas, const DrawState& state) override {
        const Theme& theme = canvas.theme();
        if (selected_ == role_ || state.hovered)
            canvas.fill(bounds, 6, selected_ == role_ ? theme.line : theme.panel.mixed(theme.line, 0.5f));
        Rect inner = bounds.inset(6, 0);
        const Rect chip = inner.takeLeft(17, 8);
        const Point c = chip.centre();
        canvas.shadow({c.x - 8, c.y - 8, 16, 16}, 8, 0.8f);
        canvas.fillCircle(c, 8, ui.settings.activePalette()[role_]);
        canvas.textIn(inner, roleInfo(role_).label, {Font::Bold, 13, theme.text});
    }

    void press(const Mouse&) override { selected_ = role_; }

private:
    Role role_;
    Role& selected_;
};

/// Text with a switch on the right.
class Switch final : public Widget {
public:
    Switch(UiContext& context, std::string text, Tip tip, std::function<bool()> read, std::function<void(bool)> write)
        : Widget(context), text_(std::move(text)), tip_(std::move(tip)), read_(std::move(read)),
          write_(std::move(write)) {}

    void draw(Canvas& canvas, const DrawState& state) override {
        constexpr float kTrackWidth = 34, kTrackHeight = 19, kThumb = 7;
        const Theme& theme = canvas.theme();
        const bool on = read_();
        Rect inner = bounds;
        const Point c = inner.takeRight(kTrackWidth, 8).centre();
        const Rect track{c.x - kTrackWidth / 2, c.y - kTrackHeight / 2, kTrackWidth, kTrackHeight};
        canvas.fill(track, kTrackHeight / 2, on ? theme.role(Role::Volume) : theme.faintText.mixed(theme.panel, 0.4f));
        const Point thumb{on ? track.right() - kTrackHeight / 2 : track.x + kTrackHeight / 2, c.y};
        canvas.shadow({thumb.x - kThumb, thumb.y - kThumb, 2 * kThumb, 2 * kThumb}, kThumb,
                      state.hovered ? 1.6f : 1.1f);
        canvas.fillCircle(thumb, kThumb, Rgb(0xffffff));
        canvas.textIn(inner, text_, {Font::Regular, 14, theme.text});
    }

    void press(const Mouse&) override { write_(!read_()); }

    Tip tip(Point) const override { return tip_; }

private:
    std::string text_;
    Tip tip_;
    std::function<bool()> read_;
    std::function<void(bool)> write_;
};

struct WindowSize {
    const char* name;
    int width, height;
};

constexpr WindowSize kWindowSizes[] = {
    {"Small", 900, 640}, {"Medium", Settings::kDefaultWidth, Settings::kDefaultHeight}, {"Large", 1500, 1030}};

} // namespace

// --------------------------------------------------------------------------------------------------------- ColorPicker

Hsv ColorPicker::current() const {
    const Rgb color = ui.settings.activePalette()[selected_];
    return Rgb::fromHsv(editing_) == color ? editing_ : color.toHsv();
}

void ColorPicker::draw(Canvas& canvas, const DrawState&) {
    const Hsv hsv = current();
    const Rect square = squareArea(), hue = hueArea();
    const Rgb pure = Rgb::fromHsv({hsv.h, 1, 1}), white(0xffffff), black(0x000000);
    canvas.fill(square, 6, pure);
    canvas.gradient(square, 6, {square.x, 0}, {square.right(), 0}, white, 1, white, 0);
    canvas.gradient(square, 6, {0, square.y}, {0, square.bottom()}, black, 0, black, 1);

    constexpr int kSegments = 6;
    for (int i = 0; i < kSegments; ++i) {
        const Rect part = hue.column(i, kSegments);
        const auto at = [](int k) { return Rgb::fromHsv({static_cast<float>(k) / kSegments, 1, 1}); };
        canvas.gradient({part.x, part.y, part.w + 0.7f, part.h}, 0, {part.x, 0}, {part.right(), 0}, at(i), 1, at(i + 1),
                        1);
    }
    const auto thumb = [&](Point p, Rgb color) {
        canvas.shadow({p.x - 8, p.y - 8, 16, 16}, 8, 1.6f);
        canvas.fillCircle(p, 8, white);
        canvas.fillCircle(p, 5.5f, color);
    };
    thumb({square.x + square.w * hsv.s, square.y + square.h * (1 - hsv.v)}, Rgb::fromHsv(hsv));
    thumb({hue.x + hue.w * hsv.h, hue.centre().y}, pure);
}

void ColorPicker::press(const Mouse& mouse) {
    editing_ = current();
    grab_ = mouse.at.y >= hueArea().y - 4 ? Grab::Hue : Grab::Square;
    pick(mouse.at);
}

void ColorPicker::drag(const Mouse& mouse) {
    if (grab_ != Grab::None)
        pick(mouse.at);
}

void ColorPicker::pick(Point at) {
    const Rect square = squareArea();
    const float x = std::clamp((at.x - square.x) / square.w, 0.0f, 1.0f);
    if (grab_ == Grab::Hue) {
        editing_.h = std::min(x, 0.9999f);
    } else {
        editing_.s = x;
        editing_.v = 1 - std::clamp((at.y - square.y) / square.h, 0.0f, 1.0f);
    }
    ui.settings.activePalette()[selected_] = Rgb::fromHsv(editing_);
    ui.shell.previewColors();
}

void ColorPicker::release() {
    grab_ = Grab::None;
    ui.shell.settingsChanged();
}

// ------------------------------------------------------------------------------------------------------- SettingsPanel

Widget* SettingsPanel::addButton(const std::string& text, Tip tip, std::function<void()> action,
                                 std::function<bool()> active) {
    Button::Look look;
    look.text = text;
    look.tip = std::move(tip);
    look.role = Role::OscB;
    look.active = std::move(active);
    return add<Button>(std::move(look), std::move(action));
}

Widget* SettingsPanel::addSwitch(const std::string& text, Tip tip, bool Settings::*option) {
    return add<Switch>(
        text, std::move(tip), [this, option] { return ui_.settings.*option; },
        [this, option](bool on) {
            ui_.settings.*option = on;
            ui_.shell.settingsChanged();
        });
}

SettingsPanel::SettingsPanel(UiContext& context) : ui_(context) {
    Settings& s = ui_.settings;
    const auto apply = [this] { ui_.shell.settingsChanged(); };

    Button::Look close;
    close.icon = Canvas::Icon::Close;
    close.tip = {"Close", "", "Your settings are already saved."};
    close_ = add<Button>(close, [this] { ui_.shell.toggleSettings(); });

    const auto setMode = [&s, apply](bool dark) {
        return [&s, apply, dark] {
            s.dark = dark;
            apply();
        };
    };
    light_ = addButton("Light", {}, setMode(false), [&s] { return !s.dark; });
    dark_ = addButton("Dark", {}, setMode(true), [&s] { return s.dark; });

    for (const ColorScheme& scheme : colorSchemes())
        schemes_.push_back(add<SchemeCard>(scheme));

    const auto resize = [&s, apply](int step) {
        return [&s, apply, step] {
            s.textSize = std::clamp(s.textSize + step, Settings::kMinTextSize, Settings::kMaxTextSize);
            apply();
        };
    };
    const Tip textTip{
        "Text size", "",
        "Makes text and controls larger or smaller. If less fits in the window, the panels move to separate pages."};
    smaller_ = addButton("Smaller", textTip, resize(-Settings::kTextSizeStep));
    larger_ = addButton("Larger", textTip, resize(Settings::kTextSizeStep));

    for (const WindowSize& size : kWindowSizes)
        windowSizes_.push_back(
            addButton(size.name, {"Window size", "", "You can also drag the bottom right corner of the window."},
                      [this, size] { ui_.shell.resizeWindow(size.width, size.height); }));

    switches_.push_back(
        addSwitch("Explain controls on hover", {"Tooltips", "", "These little texts."}, &Settings::tooltips));
    switches_.push_back(addSwitch("On-screen keyboard",
                                  {"Keyboard", "", "Shows piano keys at the bottom when there is room."},
                                  &Settings::keyboard));
    motion_ = add<Switch>(
        "Fewer screen updates",
        Tip{"Fewer screen updates", "",
            "Redraws the graphs less often. Saves graphics power; the sound does not change."},
        [&s] { return s.animation == Settings::Animation::Reduced; },
        [&s, apply](bool on) {
            s.animation = on ? Settings::Animation::Reduced : Settings::Animation::Smooth;
            apply();
        });
    switches_.push_back(motion_);

    for (size_t i = 0; i < kRoles; ++i)
        swatches_.push_back(add<Swatch>(static_cast<Role>(i), selected_));
    picker_ = add<ColorPicker>(selected_);
    resetColors_ = addButton("Reset all colors",
                             {"Reset all colors", "", "Goes back to the Candy scheme in both modes."}, [&s, apply] {
                                 s.light = colorSchemes().front().light;
                                 s.night = colorSchemes().front().dark;
                                 apply();
                             });
}

void SettingsPanel::setBounds(const Rect& window) {
    captions_.clear();
    const float width = std::min(720.0f, window.w - 16), height = std::min(478.0f, window.h - 16);
    bounds_ = {window.centre().x - width / 2, window.centre().y - height / 2, width, height};

    Rect area = bounds_.inset(18, 14);
    Rect title = area.takeTop(26, 10);
    captions_.push_back({"Settings", {title.x, title.centre().y}, true});
    close_->bounds = title.takeRight(26);

    const auto caption = [this](Rect& row, std::string text) {
        captions_.push_back({std::move(text), {row.x, row.centre().y}});
        row.takeLeft(86);
    };
    Rect left = area.takeLeft(area.w * 0.47f, 26);

    Rect row = left.takeTop(kRow, kGap);
    caption(row, "Mode");
    light_->bounds = row.column(0, 2, 6);
    dark_->bounds = row.column(1, 2, 6);

    row = left.takeTop(18, 2);
    caption(row, "Color scheme");
    const int schemeRows = (static_cast<int>(schemes_.size()) + 1) / 2;
    const Rect cards = left.takeTop(static_cast<float>(schemeRows) * 34 - 4, kGap + 4);
    for (size_t i = 0; i < schemes_.size(); ++i)
        schemes_[i]->bounds = cards.row(static_cast<int>(i) / 2, schemeRows, 5).column(static_cast<int>(i) % 2, 2, 6);

    row = left.takeTop(kRow, kGap);
    caption(row, "Text " + std::to_string(ui_.settings.textSize) + "%");
    smaller_->bounds = row.column(0, 2, 6);
    larger_->bounds = row.column(1, 2, 6);
    row = left.takeTop(kRow, kGap);
    caption(row, "Window");
    for (size_t i = 0; i < windowSizes_.size(); ++i)
        windowSizes_[i]->bounds = row.column(static_cast<int>(i), static_cast<int>(windowSizes_.size()), 6);
    left.takeTop(4);
    for (Widget* w : switches_)
        w->bounds = left.takeTop(std::min(kRow, left.h / 3 + 2), 3);

    row = area.takeTop(kRow, 4);
    captions_.push_back({"Your colors", {row.x, row.centre().y}});
    resetColors_->bounds = row.takeRight(118);
    constexpr int kSwatchRows = (static_cast<int>(kRoles) + 1) / 2;
    const Rect grid = area.takeTop(static_cast<float>(kSwatchRows) * 25, kGap);
    for (size_t i = 0; i < swatches_.size(); ++i)
        swatches_[i]->bounds =
            grid.column(static_cast<int>(i) / kSwatchRows, 2, 6).row(static_cast<int>(i) % kSwatchRows, kSwatchRows, 1);
    picker_->bounds = area;
}

void SettingsPanel::drawFrame(Canvas& canvas) const {
    const Theme& theme = canvas.theme();
    canvas.shadow({bounds_.x, bounds_.y + 4, bounds_.w, bounds_.h}, 16, 2.4f);
    canvas.fill(bounds_, 14, theme.panel);
    canvas.outline(bounds_, 14, theme.line);
    for (const Caption& c : captions_)
        canvas.text(c.at.x, c.at.y, c.text,
                    {c.heading ? Font::Bold : Font::Regular, c.heading ? 19.0f : 14.0f, theme.text});
}

} // namespace elasto::ui
