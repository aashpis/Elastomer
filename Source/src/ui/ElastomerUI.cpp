/**
 * @file ElastomerUI.cpp
 * @brief The plugin window: connects the framework's events with panels, overlays, session and settings.
 */
#include "Dialog.hpp"
#include "DisplayScaling.hpp"
#include "DistrhoPluginUtils.hpp"
#include "DistrhoUI.hpp"
#include "Fonts.hpp"
#include "Header.hpp"
#include "NoteKeys.hpp"
#include "Overlays.hpp"
#include "Panel.hpp"
#include "Performance.hpp"
#include "SequenceSlots.hpp"
#include "SettingsPanel.hpp"
#include "core/Files.hpp"
#include "plugin/ElastomerPlugin.hpp"
#include <array>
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
    bool onCharacterInput(const CharacterInputEvent& event) override;
    void uiFocus(bool focus, DGL_NAMESPACE::CrossingMode mode) override;

private:
    // HostLink
    void hostBeginEdit(int param) override { editParameter(static_cast<uint32_t>(param), true); }

    void hostEndEdit(int param) override { editParameter(static_cast<uint32_t>(param), false); }

    void hostSetParam(int param, float value) override { setParameterValue(static_cast<uint32_t>(param), value); }

    void hostSetState(const char* key, const std::string& value) override { setState(key, value.c_str()); }

    // Shell
    void openMenu(const Rect& anchor, std::vector<MenuItem> items, std::function<void(int)> pick) override;

    void showMessage(const std::string& text) override { message_.show(text, now()); }

    void requestFile(FileRequest request) override;
    void loadPreset(Sequence preset) override;
    void askForName() override;
    void askForValue(ValueQuestion question) override;

    const NoteKeys* noteKeys() const override { return isStandalone_ ? &noteKeys_ : nullptr; }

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
    void showScreen(Screen screen);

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
    void letGo(); ///< ends a drag without a click
    void openFile(const std::string& path);
    void chooseSlotFor(Sequence preset);

    /// Widgets that react right now: only the dialog's while it is open.
    const std::vector<Widget*>& activeWidgets() const { return settingsOpen_ ? dialogWidgets_ : mainWidgets_; }

    Settings settings_ = Settings::load();
    Theme theme_ = settings_.theme();
    Fonts fonts_;
    Session session_;
    UiContext context_{session_, settings_, *this};

    Header header_{context_, [this](int screen) { showScreen(static_cast<Screen>(screen)); }};
    TabBar tabs_{context_, [this](int page) { showPage(page); }};
    Keyboard keyboard_{context_};
    std::vector<std::unique_ptr<Panel>> panels_;
    SettingsPanel settingsPanel_{context_};
    Menu menu_;
    Dialog dialog_;
    Tooltip tooltip_;
    Message message_;

    Arrangement arrangement_;
    Screen screen_ = Screen::Sound;
    std::array<int, kScreens> pages_{}; ///< the page shown last on each screen
    std::vector<Panel*> shownPanels_;
    std::vector<Widget*> mainWidgets_, dialogWidgets_; ///< in drawing order
    bool settingsOpen_ = false, windowStretched_ = false, checkedStretching_ = false;

    Widget *hovered_ = nullptr, *pressed_ = nullptr, *lastPressed_ = nullptr;
    const Widget* justUsed_ = nullptr; ///< gets no tooltip until the mouse has left it
    Point mouse_;
    double lastPress_ = 0, lastScroll_ = 0;
    bool resizing_ = false;

    bool dirty_ = true, wasMoving_ = false, tooltipShown_ = false;
    double lastDraw_ = 0;
    double saveSettingsAt_ = 0; ///< 0: nothing to save
    int playingNote_ = -1;
    const bool isStandalone_ = std::strstr(DISTRHO::getPluginFormatName(), "Standalone") != nullptr;
    NoteKeys noteKeys_{
        [this](int note, int velocity) { sendNote(0, static_cast<uint8_t>(note), static_cast<uint8_t>(velocity)); }};
    FileRequest fileRequest_ = FileRequest::OpenPreset;

    DISTRHO_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(ElastomerUI)
};

// --------------------------------------------------------------------------------------------------------------- setup

namespace {
LiveState* findLiveState(void* plugin) {
    return plugin != nullptr ? &static_cast<DISTRHO::ElastomerPlugin*>(plugin)->live() : nullptr;
}
} // namespace

ElastomerUI::ElastomerUI()
    : UI(DISTRHO_UI_DEFAULT_WIDTH, DISTRHO_UI_DEFAULT_HEIGHT),
      session_(*this, findLiveState(getPluginInstancePointer())) {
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
    if (isStandalone_) {
        getWindow().setIgnoringKeyRepeat(true);
        showMessage("Play with your keyboard: A to L are the white keys, Z and X change the octave");
    }
}

ElastomerUI::~ElastomerUI() {
    session_.setRecording(false); // nobody would collect the notes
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
    arrangement_ =
        arrange(static_cast<float>(getWidth()), static_cast<float>(getHeight()), static_cast<float>(baseScale()),
                settings_.keyboard, screen_, pages_[static_cast<size_t>(screen_)]);
    pages_[static_cast<size_t>(screen_)] = arrangement_.page;
    hovered_ = pressed_ = lastPressed_ = nullptr;
    justUsed_ = nullptr;
    menu_.close();
    tooltip_.hide();

    header_.setBounds(arrangement_.header);
    settingsPanel_.setBounds(arrangement_.window);
    mainWidgets_.clear();
    for (const auto& widget : header_.widgets())
        mainWidgets_.push_back(widget.get());
    header_.placeScreenSwitch(arrangement_.screens, static_cast<int>(screen_));
    mainWidgets_.push_back(&header_.screenSwitch());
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
    pages_[static_cast<size_t>(screen_)] = page;
    relayout();
}

void ElastomerUI::showScreen(Screen screen) {
    screen_ = screen;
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

void ElastomerUI::askForValue(ValueQuestion value) {
    noteKeys_.releaseAll(); // their release would go to the text field
    Dialog::Question question;
    question.title = value.title;
    question.body = value.range;
    question.input = value.current;
    question.replaces = true;
    question.suggestions = value.names;
    question.keypad = value.names.empty();
    question.buttons = {"Set", "Cancel"};
    if (value.reset)
        question.buttons.insert(question.buttons.begin() + 1, "Default");
    question.check = [this, apply = value.apply](const std::string& text) {
        session_.beginGesture();
        return apply(text);
    };
    dialog_.open(std::move(question), [this, reset = value.reset](int button, const std::string&) {
        if (button != 1 || !reset)
            return;
        session_.beginGesture();
        reset();
    });
    touch();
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
    const std::string suggestion = request == FileRequest::SaveBank ? std::string("Sequences") + kBankExtension
                                                                    : session_.presetName() + kPresetExtension;
    DISTRHO::FileBrowserOptions options;
    options.saving = request == FileRequest::SavePreset || request == FileRequest::SaveBank;
    switch (request) {
    case FileRequest::SavePreset:
        options.title = "Save sequence";
        options.defaultName = suggestion.c_str();
        break;
    case FileRequest::SaveBank:
        options.title = "Save all sequences";
        options.defaultName = suggestion.c_str();
        break;
    case FileRequest::OpenPreset:
        options.title = "Open a sound or a set of sequences";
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
    session_.beginGesture();
    switch (fileRequest_) {
    case FileRequest::SavePreset:
        showMessage(session_.saveSequenceTo(path, error) ? "Saved " + session_.presetName() : error);
        break;
    case FileRequest::SaveBank:
        showMessage(session_.saveBankTo(path, error) ? "All sequences saved" : error);
        break;
    case FileRequest::OpenPreset:
        openFile(path);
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

void ElastomerUI::openFile(const std::string& path) {
    std::string error;
    LoadedFile file = loadFile(path, error);
    if (file.sequence) {
        file.sequence->name = Sequence::cleanName(files::baseName(path, kPresetExtension));
        if (session_.missesEffects(*file.sequence) && !session_.rack().isEmpty())
            showMessage("This sound was made with other effects. The ones you have loaded stay");
        loadPreset(std::move(*file.sequence));
        return;
    }
    if (!file.bank) {
        showMessage(error);
        return;
    }
    const auto load = [this, bank = std::shared_ptr<SequenceBank>(std::move(file.bank))] {
        session_.beginGesture();
        session_.loadBank(*bank);
        showMessage("Opened " + std::to_string(bank->usedCount()) + " sequences");
    };
    if (session_.bank().usedCount() == 1 && session_.pattern().isEmpty())
        return load();
    dialog_.open({"Replace all your sequences?",
                  "This file holds a whole set. It takes the place of every sequence you have "
                  "now. Undo brings them back.",
                  {"Replace all sequences", "Cancel"}},
                 [load](int button, const std::string&) {
                     if (button == 0)
                         load();
                 });
}

// ----------------------------------------------------------------------------------------------------- loading presets

void ElastomerUI::loadPreset(Sequence preset) {
    if (!session_.mustAskBeforeLoading()) {
        session_.loadAgain(preset);
        return;
    }
    const int empty = session_.bank().firstEmpty();
    const std::string here = "Sequence " + std::to_string(session_.shown() + 1);
    Dialog::Question question;
    question.title = "Where should " + (preset.name.empty() ? std::string("this sound") : preset.name) + " go?";
    question.body = here +
                    " has steps of its own. You can keep it and load the preset as a new sequence, or give your steps "
                    "the sound of the preset.";
    question.buttons = {empty >= 0 ? "Add it as sequence " + std::to_string(empty + 1) : "Choose a sequence to replace",
                        "Use its sound for my steps", "Cancel"};
    dialog_.open(std::move(question), [this, empty, preset = std::move(preset)](int button, const std::string&) {
        session_.beginGesture();
        if (button == 1)
            session_.load(preset, LoadInto::KeepSteps);
        else if (button == 0 && empty >= 0)
            session_.load(preset, LoadInto::NewSlot);
        else if (button == 0)
            chooseSlotFor(preset);
        touch();
    });
}

void ElastomerUI::chooseSlotFor(Sequence preset) {
    std::vector<MenuItem> items{{"Replace", 0, true}};
    for (int slot = 0; slot < kSequences; ++slot) {
        MenuItem item{std::to_string(slot + 1) + "  " + session_.bank()[slot].name, slot, false,
                      slot == session_.shown()};
        item.swatch = sequenceColor(theme_, session_.bank()[slot].color);
        items.push_back(std::move(item));
    }
    const Point middle = arrangement_.window.centre();
    openMenu({middle.x - 70, arrangement_.window.h * 0.2f, 140, 1}, std::move(items),
             [this, preset = std::move(preset)](int slot) { session_.loadOver(preset, slot); });
}

void ElastomerUI::askForName() {
    Dialog::Question question;
    question.title = "Name this sequence";
    question.buttons = {"Rename", "Cancel"};
    question.input = session_.bank()[session_.shown()].name;
    question.suggestions = {"Kick", "Snare", "Hat",  "Bass",  "Lead",  "Bubble", "Squeak", "Metal",
                            "Vox",  "Pad",   "Drop", "Break", "Build", "Fill",   "Intro"};
    dialog_.open(std::move(question), [this](int button, const std::string& name) {
        session_.beginGesture();
        if (button == 0)
            session_.renameSequence(name);
    });
}

// ------------------------------------------------------------------------------------------------------------- drawing

bool ElastomerUI::shouldRedraw(double time) {
    const double frame = settings_.animation == Settings::Animation::Smooth ? 1.0 / 30 : 1.0 / 10;
    const Telemetry* const t = session_.telemetry();
    constexpr float kVisiblePeak = 0.004f;
    const bool moving =
        session_.isSounding() || session_.isRunning() || message_.isVisible(time) ||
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
    if (session_.update(time)) { // another sequence plays now: a drag must not go on in its sound
        letGo();
        touch();
    }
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

    for (Panel* panel : shownPanels_)
        panel->refresh();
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
    if (dialog_.isOpen())
        dialog_.draw(canvas, window, mouse_);
    if (menu_.isOpen())
        menu_.draw(canvas, window, mouse_);
    tooltipShown_ = settings_.tooltips && !menu_.isOpen() && !dialog_.isOpen() && tooltip_.isDue(time);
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
    if (dialog_.isOpen())
        return nullptr;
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

void ElastomerUI::letGo() {
    if (pressed_ != nullptr && !pressed_->isShared())
        release();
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
    const bool plays = widget == &keyboard_ || dynamic_cast<TouchPad*>(widget) != nullptr; // rather than edits
    if (!plays)
        session_.beginGesture();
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
    session_.setDragging(!plays);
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
        session_.beginGesture();
        menu_.click(at, arrangement_.window);
        return true;
    }
    if (dialog_.isOpen()) {
        dialog_.click(at, arrangement_.window);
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
        if (menu_.isOpen() || dialog_.isOpen())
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
    constexpr double kSameScroll = 0.6; // seconds between two turns of the wheel that are undone together
    const double time = now();
    if (time - std::exchange(lastScroll_, time) > kSameScroll)
        session_.beginGesture();
    const bool used = widget->scroll(mouseAt(at, event.mod), amount);
    if (used)
        touch();
    return used;
}

bool ElastomerUI::onKeyboard(const KeyboardEvent& event) {
    constexpr uint kEnter = 13;
    if (isStandalone_ && !event.press && noteKeys_.release(event.key)) { // also while a dialog is open
        touch();
        return true;
    }
    if (dialog_.isOpen()) { // takes every key, so that typing a name does not trigger anything in the host
        if (event.press && event.key == kKeyEscape)
            dialog_.close();
        else if (event.press && event.key == kKeyBackspace)
            dialog_.erase();
        else if (event.press && event.key == kEnter)
            dialog_.confirm();
        touch();
        return true;
    }
    if (!event.press)
        return false;
    if ((event.mod & (kModifierControl | kModifierSuper)) != 0 && (event.key == 'z' || event.key == 'Z')) {
        const bool redo = (event.mod & kModifierShift) != 0;
        if (!(redo ? session_.canRedo() : session_.canUndo()))
            return false; // nothing here: the host may have something to undo
        redo ? session_.redo() : session_.undo();
        touch();
        return true;
    }
    constexpr uint kShortcut = kModifierControl | kModifierSuper | kModifierAlt;
    if (isStandalone_ && (event.mod & kShortcut) == 0 && noteKeys_.press(event.key)) {
        if (const std::string message = noteKeys_.takeMessage(); !message.empty())
            showMessage(message);
        touch();
        return true;
    }
    if (event.key != kKeyEscape)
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

/// Another window gets the keyboard now, so the release of a held key would never arrive.
void ElastomerUI::uiFocus(bool focus, DGL_NAMESPACE::CrossingMode) {
    if (!focus)
        noteKeys_.releaseAll();
    touch();
}

bool ElastomerUI::onCharacterInput(const CharacterInputEvent& event) {
    if (!dialog_.isOpen())
        return false;
    if (static_cast<unsigned char>(event.string[0]) >= 0x20 && event.string[0] != 0x7F)
        dialog_.type(event.string);
    touch();
    return true;
}

} // namespace elasto::ui

START_NAMESPACE_DISTRHO

UI* createUI() {
    return new elasto::ui::ElastomerUI();
}

END_NAMESPACE_DISTRHO
