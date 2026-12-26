#include "Header.hpp"
#include "Layout.hpp"

namespace elasto::ui {
namespace {

constexpr float kButtonHeight = 27, kWordmarkWidth = 162, kWordmarkSize = 21;
constexpr float kWordmarkFrom = 860, kScopeFrom = 1160; ///< header widths from which these are shown
constexpr float kSwitchWidth = 172;

} // namespace

void appendPresets(std::vector<MenuItem>& items, const std::string& current) {
    std::string_view category;
    const auto& presets = factoryPresets();
    for (size_t i = 0; i < presets.size(); ++i) {
        if (category != presets[i].category) {
            category = presets[i].category;
            items.push_back({presets[i].category, 0, true});
        }
        items.push_back({presets[i].name, static_cast<int>(i), false, current == presets[i].name});
    }
}

// -------------------------------------------------------------------------------------------------------------- Header

Header::Header(UiContext& context, std::function<void(int)> openScreen)
    : ui_(context), screens_(std::make_unique<TabBar>(context, std::move(openScreen))) {
    const auto button = [this](const char* text, const char* help, std::function<void()> action) {
        Button::Look look;
        look.text = text;
        look.tip = {text, "", help};
        return add<Button>(std::move(look), std::move(action));
    };
    const auto arrow = [this](Canvas::Icon icon, const char* title, int direction) {
        Button::Look look;
        look.icon = icon;
        look.tip = {title, "", ""};
        return add<Button>(std::move(look), [this, direction] {
            const int index = ui_.session.presetIndex();
            ui_.shell.loadPreset(Session::factorySequence(index < 0 ? (direction > 0 ? 0 : -1) : index + direction));
        });
    };
    previous_ = arrow(Canvas::Icon::Left, "Previous preset", -1);
    Button::Look name;
    name.liveText = [this] { return ui_.session.presetName(); };
    name.tip = {"Presets", "", "Opens the list of built-in sounds."};
    name_ = add<Button>(name, [this] { openPresetMenu(); });
    next_ = arrow(Canvas::Icon::Right, "Next preset", 1);

    Button::Look mutate;
    mutate.text = "Mutate";
    mutate.role = Role::OscA;
    mutate.primary = true;
    mutate.tip = {"Mutate", "",
                  "Changes some settings a little, at random. Click again to drift further from where you started."};
    mutate_ = add<Button>(mutate, [this] { ui_.session.mutate(); });

    save_ = button("Save", "Saves this sequence to a file: its sound, steps and drawn waves.",
                   [this] { ui_.shell.requestFile(FileRequest::SavePreset); });
    open_ = button("Open", "Opens a sound or a set of sequences you saved earlier.",
                   [this] { ui_.shell.requestFile(FileRequest::OpenPreset); });
    scope_ = add<Scope>();
    output_ = add<ValueBar>(p_out, Role::Volume, "Output");

    Button::Look mode;
    mode.icon = ui_.settings.dark ? Canvas::Icon::Sun : Canvas::Icon::Moon;
    mode.liveIcon = [this] { return ui_.settings.dark ? Canvas::Icon::Sun : Canvas::Icon::Moon; };
    mode.tip = {"Light or dark", "", "Switches between light and dark mode."};
    mode_ = add<Button>(mode, [this] {
        ui_.settings.dark = !ui_.settings.dark;
        ui_.shell.settingsChanged();
    });
    Button::Look settings;
    settings.icon = Canvas::Icon::Gear;
    settings.tip = {"Settings", "", "Colors, text size, window size and more."};
    settings_ = add<Button>(settings, [this] { ui_.shell.toggleSettings(); });
}

void Header::openPresetMenu() {
    std::vector<MenuItem> items;
    appendPresets(items, ui_.session.presetName());
    ui_.shell.openMenu(name_->bounds, std::move(items),
                       [this](int index) { ui_.shell.loadPreset(Session::factorySequence(index)); });
}

void Header::setBounds(const Rect& bounds) {
    const float fullWidth = bounds.w;
    Rect area{bounds.x, bounds.centre().y - kButtonHeight / 2, bounds.w, kButtonHeight};
    wordmark_ = {};
    if (fullWidth >= kWordmarkFrom)
        wordmark_ = area.takeLeft(kWordmarkWidth, 12);
    switch_ = fullWidth >= kSwitchInHeaderFrom ? area.takeLeft(kSwitchWidth, 10) : Rect{};

    settings_->bounds = area.takeRight(kButtonHeight + 3, 6);
    mode_->bounds = area.takeRight(kButtonHeight + 3, 10);
    output_->bounds = area.takeRight(std::min(124.0f, fullWidth * 0.17f), 10);
    scope_->visible = fullWidth >= kScopeFrom;
    if (scope_->visible) {
        Rect scope = area.takeRight(area.w * 0.36f, 10);
        scope.y = bounds.y;
        scope.h = bounds.h;
        scope_->bounds = scope;
    }
    open_->bounds = area.takeRight(52, 6);
    save_->bounds = area.takeRight(52, 6);
    mutate_->bounds = area.takeRight(66, 10);
    previous_->bounds = area.takeLeft(26, 4);
    next_->bounds = area.takeRight(26, 4);
    name_->bounds = area;
}

void Header::placeScreenSwitch(const Rect& bounds, int current) {
    screens_->bounds = (bounds.empty() ? switch_ : bounds).inset(3);
    screens_->setPages({"Sound", "Effects", "Song"}, current);
}

void Header::drawFrame(Canvas& canvas) const {
    if (!wordmark_.empty())
        canvas.text(wordmark_.x + 4, wordmark_.centre().y, "Elastomer",
                    {Font::Display, kWordmarkSize, canvas.theme().text});
}

// -------------------------------------------------------------------------------------------------------------- TabBar

int TabBar::tabAt(Point at) const {
    for (int i = 0; i < static_cast<int>(titles_.size()); ++i)
        if (bounds.column(i, static_cast<int>(titles_.size()), 3).contains(at))
            return i;
    return -1;
}

void TabBar::draw(Canvas& canvas, const DrawState& state) {
    const Theme& theme = canvas.theme();
    canvas.fill(bounds.inset(-3), 9, theme.background.mixed(theme.text, 0.07f));
    for (int i = 0; i < static_cast<int>(titles_.size()); ++i) {
        const Rect tab = bounds.column(i, static_cast<int>(titles_.size()), 3);
        if (i == current_)
            drawControlFace(canvas, tab, {}, 7);
        const bool over = state.hovered && tab.contains(hover_);
        canvas.textIn(tab.inset(2, 0), titles_[static_cast<size_t>(i)],
                      {Font::Bold, 13.5f, i == current_ || over ? theme.text : theme.softText, Align::Centre});
    }
}

void TabBar::press(const Mouse& mouse) {
    const int tab = tabAt(mouse.at);
    if (tab >= 0)
        select_(tab);
}

} // namespace elasto::ui
