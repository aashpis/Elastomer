/**
 * @file SequencePanels.cpp
 * @brief The two panels that show the sixteen sequences: a row on the sound screen, large pads on the song screen.
 */
#include "Panel.hpp"
#include "SequenceSlots.hpp"

namespace elasto::ui {
namespace {

/// The slots with the controls for playing and editing them.
class SlotsPanel : public Panel {
protected:
    SlotsPanel(UiContext& context, std::string title, SequenceSlots::Style style)
        : Panel(context, std::move(title), Role::Modulation), slots_(add<SequenceSlots>(style)) {}

    void addControl(Widget* widget, float width) { controls_.push_back({widget, width}); }

    void addLaunch() { addControl(add<Selector>(p_launch, role_), 104); }

    void addLatch() {
        Button::Look latch;
        latch.text = "Latch";
        latch.role = role_;
        latch.active = [this] { return ui_.session.knob(p_latch) > 0.5f; };
        latch.tip = {"Latch", "", paramInfo(p_latch).help};
        addControl(add<Button>(latch,
                               [this] {
                                   const bool on = ui_.session.knob(p_latch) < 0.5f;
                                   ui_.session.set(p_latch, on ? 1.0f : 0.0f);
                                   if (on)
                                       ui_.session.turnSequencerOn();
                               }),
                   50);
    }

    void addRoot() { addControl(add<ValueBar>(p_root, role_, "Root"), 78); }

    void addRecord() {
        Button::Look record;
        record.icon = Canvas::Icon::Record;
        record.role = Role::Pitch;
        record.active = [this] { return ui_.session.isRecording(); };
        record.tip = {"Record", "",
                      "Play keys and turn knobs: notes become steps and knob moves become locks. Click again to stop."};
        addControl(add<Button>(record,
                               [this] {
                                   const bool on = !ui_.session.isRecording();
                                   ui_.session.setRecording(on);
                                   if (on)
                                       ui_.shell.showMessage(ui_.session.isRunning()
                                                                 ? "Recording"
                                                                 : "Recording starts with the first key");
                               }),
                   34);
    }

    void addUndoAndMore() {
        addIcon(
            Canvas::Icon::Undo,
            {"Undo", "", "Takes back the last change to a sequence, its sound, its steps or the arrangement."},
            [this] { return ui_.session.canUndo(); }, [this] { ui_.session.undo(); });
        addIcon(
            Canvas::Icon::Redo, {"Redo", "", "Repeats what Undo took back."}, [this] { return ui_.session.canRedo(); },
            [this] { ui_.session.redo(); });
        addIcon(Canvas::Icon::More, {"More", "", "Rename, copy, color, clear or save this sequence."}, {},
                [this] { openSequenceMenu(ui_, controls_.back().widget->bounds); });
    }

    float controlsWidth() const {
        float width = kSpace * static_cast<float>(controls_.size() - 1);
        for (const Control& c : controls_)
            width += c.width;
        return width;
    }

    /// Fills `line` with all controls, in proportion to their widths.
    void placeControls(Rect line) {
        const float gaps = kSpace * static_cast<float>(controls_.size() - 1);
        const float stretch = (line.w - gaps) / (controlsWidth() - gaps);
        for (const Control& c : controls_)
            c.widget->bounds = line.takeLeft(c.width * stretch, kSpace);
    }

    SequenceSlots* slots_;

private:
    void addIcon(Canvas::Icon icon, Tip tip, std::function<bool()> enabled, std::function<void()> action) {
        Button::Look look;
        look.icon = icon;
        look.tip = std::move(tip);
        look.enabled = std::move(enabled);
        addControl(add<Button>(std::move(look), std::move(action)), 30);
    }

    struct Control {
        Widget* widget;
        float width;
    };

    static constexpr float kSpace = 5;
    std::vector<Control> controls_;
};

/// Everything in one line if there is room.
class SequencesPanel final : public SlotsPanel {
public:
    explicit SequencesPanel(UiContext& context) : SlotsPanel(context, "", SequenceSlots::Style::Row) {
        addLaunch();
        addLatch();
        addRoot();
        addRecord();
        addUndoAndMore();
    }

    void drawFrame(Canvas& canvas) const override { canvas.fill(bounds_, 10, canvas.theme().panel); }

private:
    void layout(Rect area) override {
        constexpr float kGapToSlots = 14, kSlotsNeed = kSequences * 50.0f;
        Rect line = area.w >= controlsWidth() + kGapToSlots + kSlotsNeed ? area.takeRight(controlsWidth(), kGapToSlots)
                                                                         : area.takeBottom(kControlHeight, kSpacing);
        slots_->bounds = area;
        line.y = line.centre().y - kControlHeight / 2;
        line.h = kControlHeight;
        placeControls(line);
    }
};

/// Pads that show the steps of each sequence.
class LauncherPanel final : public SlotsPanel {
public:
    explicit LauncherPanel(UiContext& context) : SlotsPanel(context, "Sequences", SequenceSlots::Style::Pads) {
        addControl(add<Selector>(p_seqM, role_), 70);
        addControl(add<Selector>(p_seqR, role_, "Rate"), 82);
        addControl(add<ValueBar>(p_seqL, role_, "Length"), 84);
        addLaunch();
        addLatch();
        addRoot();
        Button::Look keys;
        keys.text = "Launch keys";
        keys.role = role_;
        keys.active = [this] { return ui_.session.knob(p_keys) > 0.5f; };
        keys.tip = {"Launch keys", "", paramInfo(p_keys).help};
        addControl(
            add<Button>(keys, [this] { ui_.session.set(p_keys, ui_.session.knob(p_keys) > 0.5f ? 0.0f : 1.0f); }), 88);
        addUndoAndMore();
    }

private:
    void layout(Rect area) override {
        constexpr float kTitleWidth = 86;
        Rect title = area.takeTop(kTitleHeight, kSpacing);
        title.takeLeft(kTitleWidth);
        const bool fits = title.w >= controlsWidth();
        placeControls(fits ? title.takeRight(controlsWidth()) : area.takeTop(kControlHeight, kSpacing));
        slots_->bounds = area;
    }
};

} // namespace

std::unique_ptr<Panel> makeSequencesPanel(UiContext& context) {
    return std::make_unique<SequencesPanel>(context);
}

std::unique_ptr<Panel> makeLauncherPanel(UiContext& context) {
    return std::make_unique<LauncherPanel>(context);
}

} // namespace elasto::ui
