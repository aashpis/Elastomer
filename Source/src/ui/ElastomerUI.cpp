/**
 * @file ElastomerUI.cpp
 * @brief The plugin window: connects the framework's events with panels, overlays, session and settings.
 */
#include "DisplayScaling.hpp"
#include "DistrhoPluginUtils.hpp"
#include "DistrhoUI.hpp"
#include "Fonts.hpp"
#include "Header.hpp"
#include "Overlays.hpp"
#include "Panel.hpp"
#include "Performance.hpp"
#include "SettingsPanel.hpp"
#include "plugin/ElastomerPlugin.hpp"
#include <chrono>
#include <cstring>
#include <utility>

namespace elasto::ui {

class ElastomerUI final : public DISTRHO::UI, private HostLink, private Shell {
    // The framework's base classes bring their own types of these names into scope.
    using Widget = elasto::ui::Widget;
    using Align = elasto::ui::Align;

public:
    ElastomerUI();
    ~ElastomerUI() override;

protected:
    // ---- from the host
    void parameterChanged(uint32_t index, float value) override;
    void stateChanged(const char* key, const char* value) override;

    void sampleRateChanged(double) override {}

    void uiScaleFactorChanged(double) override { relayout(); }

    void uiFileBrowserSelected(const char* path) override;

    // ---- window
    void uiIdle() override;
    void onNanoDisplay() override;
    void onResize(const ResizeEvent& event) override;
    bool onMouse(const MouseEvent& event) override;
    bool onMotion(const MotionEvent& event) override;
    bool onScroll(const ScrollEvent& event) override;
    bool onKeyboard(const KeyboardEvent& event) override;

private:
    // HostLink
    void hostBeginEdit(int param) override { editParameter(static_cast<uint32_t>(param), true); }

    void hostEndEdit(int param) override { editParameter(static_cast<uint32_t>(param), false); }

    void hostSetParam(int param, float value) override { setParameterValue(static_cast<uint32_t>(param), value); }

    void hostSetState(const char* key, const std::string& value) override { setState(key, value.c_str()); }

    bool hostAcceptsBulkParams() const override { return std::strcmp(getPluginFormatName(), "VST3") == 0; }

    // Shell
    void openMenu(const Rect& anchor, std::vector<MenuItem> items, std::function<void(int)> pick) override;

    void showMessage(const std::string& text) override { message_.show(text, now()); }

    void requestFile(FileRequest request) override;
    void playNote(int note) override;
    void toggleSettings() override;

    void previewColors() override { theme_ = settings_.theme(); }

    void settingsChanged() override;
    void resizeWindow(int width, int height) override;

    // layout
    void loadFonts();

    double baseScale() const { return getScaleFactor() * settings_.textSize / 100.0; }

    void relayout();
    void applySizeLimits();
    void followWindowSize();
    void showPage(int page);

    void saveSettingsSoon() { saveSettingsAt_ = now() + 1.0; } ///< a drag of the window causes many changes

    // drawing
    void drawWidgets(Canvas& canvas, const std::vector<Widget*>& widgets);
    void drawGrip(Canvas& canvas) const;
    void drawScalingNotice(Canvas& canvas);
    bool shouldRedraw(double time);

    void touch() { dirty_ = true; } ///< something visible changed

    // mouse
    static double now();
    Point toLogical(double x, double y) const;
    Mouse mouseAt(Point at, uint modifiers) const;
    Widget* widgetAt(Point at) const;

    Rect gripArea() const { return {arrangement_.window.w - 18, arrangement_.window.h - 18, 18, 18}; }

    Rect noticeArea() const;
    void press(const MouseEvent& event, Point at);
    void release();
    void updateHover(Point at);

    /// Widgets that react right now: only the dialog's while it is open.
    const std::vector<Widget*>& activeWidgets() const { return settingsOpen_ ? dialogWidgets_ : mainWidgets_; }

    Settings settings_ = Settings::load();
    Theme theme_ = settings_.theme();
    Fonts fonts_;
    Session session_;
    UiContext context_{session_, settings_, *this};

    Header header_{context_};
    TabBar tabs_{context_, [this](int page) { showPage(page); }};
    Keyboard keyboard_{context_};
    std::vector<std::unique_ptr<Panel>> panels_;
    SettingsPanel settingsPanel_{context_};
    Menu menu_;
    Tooltip tooltip_;
    Message message_;

    Arrangement arrangement_;
    int page_ = 0;
    std::vector<Panel*> shownPanels_;
    std::vector<Widget*> mainWidgets_, dialogWidgets_; ///< in drawing order
    bool settingsOpen_ = false, windowStretched_ = false, checkedStretching_ = false;

    Widget *hovered_ = nullptr, *pressed_ = nullptr, *lastPressed_ = nullptr;
    const Widget* justUsed_ = nullptr; ///< gets no tooltip until the mouse has left it
    Point mouse_;
    double lastPress_ = 0;
    bool resizing_ = false;

    bool dirty_ = true, wasMoving_ = false, tooltipShown_ = false;
    double lastDraw_ = 0;
    double saveSettingsAt_ = 0; ///< 0: nothing to save
    int playingNote_ = -1;
    FileRequest fileRequest_ = FileRequest::OpenPreset;

    DISTRHO_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(ElastomerUI)
};

// --------------------------------------------------------------------------------------------------------------- setup

namespace {
const Telemetry* findTelemetry(void* plugin) {
    return plugin != nullptr ? &static_cast<DISTRHO::ElastomerPlugin*>(plugin)->telemetry() : nullptr;
}
} // namespace

ElastomerUI::ElastomerUI()
    : UI(DISTRHO_UI_DEFAULT_WIDTH, DISTRHO_UI_DEFAULT_HEIGHT),
      session_(*this, findTelemetry(getPluginInstancePointer())) {
    loadFonts();
    for (int i = 0; i < kPanels; ++i)
        panels_.push_back(makePanel(context_, static_cast<PanelId>(i)));
    for (const auto& widget : settingsPanel_.widgets())
        dialogWidgets_.push_back(widget.get());
    applySizeLimits();
    const double scale = getScaleFactor();
    setSize(static_cast<uint>(settings_.width * scale), static_cast<uint>(settings_.height * scale));
    relayout();
    followWindowSize();
}

ElastomerUI::~ElastomerUI() {
    if (saveSettingsAt_ > 0)
        settings_.save();
}

void ElastomerUI::loadFonts() {
    const auto load = [this](const char* name, const auto& data) {
        return static_cast<int>(createFontFromMemory(name, data, sizeof data, false));
    };
    fonts_.display = load("display", kFontDisplay);
    fonts_.regular = load("regular", kFontText);
    fonts_.bold = load("bold", kFontBold);
}

void ElastomerUI::applySizeLimits() {
    const double scale = getScaleFactor();
    setGeometryConstraints(static_cast<uint>(Settings::kMinWidth * scale),
                           static_cast<uint>(Settings::kMinHeight * scale), false, false);
}

/// The framework starts with the unscaled default size as the drawing size, and embedded windows may never get a first
/// resize event. Without this, everything is drawn small and then enlarged, which looks blurred.
void ElastomerUI::followWindowSize() {
    const auto size = getWindow().getSize();
    if (size.isValid() && size != getSize())
        DGL_NAMESPACE::Widget::setSize(size); // calls onResize()
}

double ElastomerUI::now() {
    return std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count();
}

// -------------------------------------------------------------------------------------------------------------- layout

void ElastomerUI::relayout() {
    arrangement_ = arrange(static_cast<float>(getWidth()), static_cast<float>(getHeight()),
                           static_cast<float>(baseScale()), settings_.keyboard, page_);
    page_ = arrangement_.page;
    hovered_ = pressed_ = lastPressed_ = nullptr;
    justUsed_ = nullptr;
    menu_.close();
    tooltip_.hide();

    header_.setBounds(arrangement_.header);
    settingsPanel_.setBounds(arrangement_.window);
    mainWidgets_.clear();
    for (const auto& widget : header_.widgets())
        mainWidgets_.push_back(widget.get());
    if (!arrangement_.tabs.empty()) {
        tabs_.bounds = arrangement_.tabs.inset(3);
        tabs_.setPages(arrangement_.pages, arrangement_.page);
        mainWidgets_.push_back(&tabs_);
    }
    shownPanels_.clear();
    for (const PanelSlot& slot : arrangement_.panels) {
        Panel* const panel = panels_[static_cast<size_t>(slot.id)].get();
        panel->setBounds(slot.bounds);
        shownPanels_.push_back(panel);
        for (const auto& widget : panel->widgets())
            mainWidgets_.push_back(widget.get());
    }
    if (!arrangement_.keyboard.empty()) {
        keyboard_.bounds = arrangement_.keyboard;
        mainWidgets_.push_back(&keyboard_);
    }
    touch();
}

void ElastomerUI::showPage(int page) {
    page_ = page;
    relayout();
}

void ElastomerUI::onResize(const ResizeEvent& event) {
    UI::onResize(event);
    relayout();
    const double scale = getScaleFactor();
    const int width = std::max(Settings::kMinWidth, static_cast<int>(event.size.getWidth() / scale));
    const int height = std::max(Settings::kMinHeight, static_cast<int>(event.size.getHeight() / scale));
    if (width == settings_.width && height == settings_.height)
        return;
    settings_.width = width;
    settings_.height = height;
    saveSettingsSoon();
}

void ElastomerUI::resizeWindow(int width, int height) {
    const double scale = getScaleFactor();
    setSize(static_cast<uint>(width * scale), static_cast<uint>(height * scale));
}

void ElastomerUI::settingsChanged() {
    theme_ = settings_.theme();
    if (!settings_.save())
        showMessage("Settings can't be stored on this computer");
    relayout();
}

void ElastomerUI::toggleSettings() {
    settingsOpen_ = !settingsOpen_;
    hovered_ = nullptr;
    tooltip_.hide();
    touch();
}

// -------------------------------------------------------------------------------------------------------- from the
// host

void ElastomerUI::parameterChanged(uint32_t index, float value) {
    session_.hostChangedParam(static_cast<int>(index), value);
    touch();
}

void ElastomerUI::stateChanged(const char* key, const char* value) {
    session_.hostChangedState(key, value);
    touch();
}

void ElastomerUI::openMenu(const Rect& anchor, std::vector<MenuItem> items, std::function<void(int)> pick) {
    tooltip_.hide();
    menu_.open(anchor, std::move(items), std::move(pick));
}

void ElastomerUI::playNote(int note) {
    constexpr uint8_t kVelocity = 105;
    if (note >= 0)
        sendNote(0, static_cast<uint8_t>(note), kVelocity);
    if (playingNote_ >= 0) // after the new one, so that legato works
        sendNote(0, static_cast<uint8_t>(playingNote_), 0);
    playingNote_ = note;
}

void ElastomerUI::requestFile(FileRequest request) {
    fileRequest_ = request;
    const std::string suggestion = session_.presetName() + kPresetExtension;
    DISTRHO::FileBrowserOptions options;
    options.saving = request == FileRequest::SavePreset;
    switch (request) {
    case FileRequest::SavePreset:
        options.title = "Save sound";
        options.defaultName = suggestion.c_str();
        break;
    case FileRequest::OpenPreset:
        options.title = "Open sound";
        break;
    default:
        options.title = "Import a wavetable or a single cycle";
        break;
    }
    if (!openFileBrowser(options))
        showMessage("The file window can't be opened here");
}

void ElastomerUI::uiFileBrowserSelected(const char* path) {
    if (path == nullptr)
        return;
    std::string error;
    switch (fileRequest_) {
    case FileRequest::SavePreset:
        showMessage(session_.savePreset(path, error) ? "Saved " + session_.presetName() : error);
        break;
    case FileRequest::OpenPreset:
        showMessage(session_.openPreset(path, error) ? "Opened " + session_.presetName() : error);
        break;
    case FileRequest::ImportWaveA:
    case FileRequest::ImportWaveB: {
        const int slot = fileRequest_ == FileRequest::ImportWaveA ? 0 : 1;
        const auto table = UserTable::fromWav(path, error);
        if (!table) {
            showMessage(error);
            break;
        }
        session_.editTable(slot, [&](UserTable& t) { t = *table; });
        session_.set(slot == 0 ? p_aWave : p_bWave, static_cast<float>(kFactoryTables + slot));
        showMessage("Imported " + std::to_string(table->frames()) + (table->frames() == 1 ? " wave" : " waves"));
        break;
    }
    }
    touch();
}

// ------------------------------------------------------------------------------------------------------------- drawing

bool ElastomerUI::shouldRedraw(double time) {
    const double frame = settings_.animation == Settings::Animation::Smooth ? 1.0 / 30 : 1.0 / 10;
    const Telemetry* const t = session_.telemetry();
    constexpr float kVisiblePeak = 0.004f;
    const bool moving =
        session_.isSounding() || message_.isVisible(time) ||
        (t != nullptr && std::max(Telemetry::read(t->peakLeft), Telemetry::read(t->peakRight)) > kVisiblePeak);
    if (tooltip_.isDue(time) != tooltipShown_)
        dirty_ = true;
    if (moving && time - lastDraw_ >= frame)
        dirty_ = wasMoving_ = true;
    if (!moving && wasMoving_) { // one last frame, so that nothing freezes half-way
        wasMoving_ = false;
        dirty_ = true;
    }
    return dirty_;
}

void ElastomerUI::uiIdle() {
    const double time = now();
    session_.flush(time);
    followWindowSize();
    if (saveSettingsAt_ > 0 && time >= saveSettingsAt_) {
        saveSettingsAt_ = 0;
        settings_.save();
    }
    if (!checkedStretching_) {
        checkedStretching_ = true;
        windowStretched_ = isWindowStretched(getWindow().getNativeWindowHandle());
        touch();
    }
    if (shouldRedraw(time))
        repaint();
}

void ElastomerUI::drawWidgets(Canvas& canvas, const std::vector<Widget*>& widgets) {
    for (Widget* widget : widgets) {
        if (!widget->visible || widget->bounds.empty())
            continue;
        Widget::DrawState state;
        state.pressed = widget == pressed_;
        state.hovered = widget == hovered_ && pressed_ == nullptr && widget->isInteractive();
        widget->draw(canvas, state);
    }
}

void ElastomerUI::drawGrip(Canvas& canvas) const {
    const Rect r = gripArea();
    const Rgb color = theme_.faintText;
    for (float d : {5.0f, 9.0f, 13.0f})
        canvas.line({r.right() - d, r.bottom() - 3}, {r.right() - 3, r.bottom() - d}, color, 1.3f);
}

Rect ElastomerUI::noticeArea() const {
    const Rect window = arrangement_.window;
    const float width = std::min(window.w - 24, 620.0f);
    return {window.centre().x - width / 2, window.bottom() - 70, width, 54};
}

void ElastomerUI::drawScalingNotice(Canvas& canvas) {
    const Rect box = noticeArea();
    canvas.shadow({box.x, box.y + 3, box.w, box.h}, 12, 2.4f);
    canvas.fill(box, 10, theme_.text);
    canvas.paragraph(
        box.x + 14, box.y + 11, box.w - 110,
        "Windows is enlarging this window, which blurs it. In Ableton Live, right-click the device's title bar and "
        "turn off Auto-Scale Plug-In Window.",
        {Font::Regular, 13.5f, theme_.panel});
    canvas.text(box.right() - 44, box.centre().y, "Got it", {Font::Bold, 14, theme_.panel, Align::Centre});
}

void ElastomerUI::onNanoDisplay() {
    const double time = now();
    lastDraw_ = time;
    dirty_ = false;

    scale(arrangement_.scale, arrangement_.scale);
    Canvas canvas(*this, fonts_, theme_, arrangement_.scale);
    const Rect window = arrangement_.window;
    canvas.fill(window.inset(-1), 0, theme_.background);
    header_.drawFrame(canvas);
    for (const Panel* panel : shownPanels_)
        panel->drawFrame(canvas);
    drawWidgets(canvas, mainWidgets_);
    drawGrip(canvas);
    if (settingsOpen_) {
        canvas.fill(window.inset(-1), 0, Rgb(0x000000), theme_.isDark() ? 0.5f : 0.28f);
        settingsPanel_.drawFrame(canvas);
        drawWidgets(canvas, dialogWidgets_);
    }
    if (windowStretched_ && !settings_.scalingNoticeDismissed)
        drawScalingNotice(canvas);
    if (menu_.isOpen())
        menu_.draw(canvas, window, mouse_);
    tooltipShown_ = settings_.tooltips && !menu_.isOpen() && tooltip_.isDue(time);
    if (tooltipShown_)
        tooltip_.draw(canvas, window, time);
    message_.draw(canvas, window, time);
}

// --------------------------------------------------------------------------------------------------------------- mouse

Point ElastomerUI::toLogical(double x, double y) const {
    return {static_cast<float>(x) / arrangement_.scale, static_cast<float>(y) / arrangement_.scale};
}

Mouse ElastomerUI::mouseAt(Point at, uint modifiers) const {
    return {at, {at.x - mouse_.x, at.y - mouse_.y}, (modifiers & kModifierShift) != 0};
}

elasto::ui::Widget* ElastomerUI::widgetAt(Point at) const {
    const auto& widgets = activeWidgets();
    for (auto it = widgets.rbegin(); it != widgets.rend(); ++it)
        if ((*it)->visible && (*it)->bounds.contains(at))
            return *it;
    return nullptr;
}

void ElastomerUI::updateHover(Point at) {
    Widget* const widget = menu_.isOpen() ? nullptr : widgetAt(at);
    if (widget != hovered_ || (widget != nullptr && widget->isInteractive()))
        touch();
    hovered_ = widget;
    if (widget != nullptr)
        widget->hover(at);
    if (widget != justUsed_)
        justUsed_ = nullptr;
    if (widget == nullptr || justUsed_ != nullptr)
        return tooltip_.hide();
    tooltip_.update(widget, widget->bounds, settings_.tooltips ? widget->tip(at) : Tip{}, now());
}

void ElastomerUI::release() {
    if (pressed_ == nullptr)
        return;
    Widget* const widget = std::exchange(pressed_, nullptr); // releasing may rebuild the layout
    session_.setDragging(false);
    widget->release();
    touch();
}

void ElastomerUI::press(const MouseEvent& event, Point at) {
    constexpr uint kPrimary = 1;
    constexpr double kDoubleClick = 0.3;
    Widget* const widget = widgetAt(at);
    if (widget == nullptr) {
        if (settingsOpen_ && !settingsPanel_.bounds().contains(at))
            toggleSettings();
        return;
    }
    justUsed_ = widget;
    const Mouse mouse = mouseAt(at, event.mod);
    if (event.button != kPrimary) {
        widget->secondaryClick(mouse);
        return;
    }
    const double time = now();
    const bool isDouble = widget == lastPressed_ && time - lastPress_ < kDoubleClick;
    lastPressed_ = widget;
    lastPress_ = time;
    if (isDouble && widget->doubleClick(mouse))
        return;
    pressed_ = widget;
    session_.setDragging(widget != &keyboard_ && dynamic_cast<TouchPad*>(widget) == nullptr);
    widget->press(mouse);
}

bool ElastomerUI::onMouse(const MouseEvent& event) {
    const Point at = toLogical(event.pos.getX(), event.pos.getY());
    if (!event.press) {
        resizing_ = false;
        release();
        updateHover(at);
        return true;
    }
    mouse_ = at;
    tooltip_.hide();
    touch();
    if (menu_.isOpen()) {
        menu_.click(at, arrangement_.window);
        return true;
    }
    if (windowStretched_ && !settings_.scalingNoticeDismissed && noticeArea().contains(at)) {
        settings_.scalingNoticeDismissed = true;
        settings_.save();
        return true;
    }
    if (!settingsOpen_ && gripArea().contains(at)) {
        resizing_ = true;
        return true;
    }
    press(event, at);
    return true;
}

bool ElastomerUI::onMotion(const MotionEvent& event) {
    if (resizing_) { // in device pixels: the logical size is what is changing
        const double scale = getScaleFactor();
        const auto limit = [scale](double size, int smallest) {
            return static_cast<uint>(std::max(size + 4, smallest * scale));
        };
        setSize(limit(event.pos.getX(), Settings::kMinWidth), limit(event.pos.getY(), Settings::kMinHeight));
        return true;
    }
    const Point at = toLogical(event.pos.getX(), event.pos.getY());
    const Mouse mouse = mouseAt(at, event.mod);
    mouse_ = at;
    if (pressed_ != nullptr) {
        pressed_->drag(mouse);
        touch();
    } else {
        updateHover(at);
        if (menu_.isOpen())
            touch();
    }
    return pressed_ != nullptr;
}

bool ElastomerUI::onScroll(const ScrollEvent& event) {
    const Point at = toLogical(event.pos.getX(), event.pos.getY());
    const auto amount = static_cast<float>(event.delta.getY());
    Widget* const widget = menu_.isOpen() ? nullptr : widgetAt(at);
    if (widget == nullptr || amount == 0.0f || pressed_ != nullptr)
        return false;
    const bool used = widget->scroll(mouseAt(at, event.mod), amount);
    if (used)
        touch();
    return used;
}

bool ElastomerUI::onKeyboard(const KeyboardEvent& event) {
    if (!event.press || event.key != kKeyEscape)
        return false;
    if (menu_.isOpen())
        menu_.close();
    else if (settingsOpen_)
        toggleSettings();
    else if (session_.selectedStep() >= 0)
        session_.selectStep(-1);
    else
        return false; // let the host have it
    touch();
    return true;
}

} // namespace elasto::ui

START_NAMESPACE_DISTRHO

UI* createUI() {
    return new elasto::ui::ElastomerUI();
}

END_NAMESPACE_DISTRHO
