#include "Panel.hpp"
#include "Displays.hpp"
#include "Performance.hpp"
#include "SequenceSlots.hpp"
#include "StepGrid.hpp"
#include "WaveView.hpp"
#include "dsp/Lfo.hpp"

namespace elasto::ui {
namespace {

constexpr float kTitleSize = 15;
constexpr float kControlHeight = Selector::kHeight;

} // namespace

void Panel::drawFrame(Canvas& canvas) const {
    canvas.fill(bounds_, 10, canvas.theme().panel);
    canvas.text(bounds_.x + kPadding, bounds_.y + kPaddingTop + kTitleHeight / 2, title_,
                {Font::Bold, kTitleSize, canvas.theme().role(role_)});
}

int Panel::rowsFor(int count, float width, float minWidth) {
    const int columns = std::max(1, static_cast<int>(width / minWidth));
    return (count + columns - 1) / columns;
}

void Panel::placeGrid(const std::vector<Widget*>& widgets, const Rect& area, float minWidth, float minHeight) {
    placeColumns(widgets, area, fittingColumns(area, static_cast<int>(widgets.size()), minWidth, minHeight));
}

void Panel::placeColumns(const std::vector<Widget*>& widgets, const Rect& area, int columns) {
    const auto count = static_cast<int>(widgets.size());
    const int rows = (count + columns - 1) / columns;
    for (int i = 0; i < count; ++i)
        widgets[static_cast<size_t>(i)]->bounds = area.row(i / columns, rows, 2).column(i % columns, columns);
}

namespace {

// ------------------------------------------------------------------------------------------------- pitch, volume,
// filter

/// Title with controls beside it, a graph, and knobs. The graph takes the height that the knobs leave.
class ShaperPanel final : public Panel {
public:
    struct Header {
        Widget* widget;
        float minWidth;
    };

    ShaperPanel(UiContext& context, PanelId id) : Panel(context, titleOf(id), roleOf(id)) {
        switch (id) {
        case PanelId::Pitch:
            display_ = add<PitchDisplay>();
            header_ = {{add<Selector>(p_quant, role_, "Snap"), 92},
                       {add<Selector>(p_portM, role_, "Glide"), 96},
                       {add<Selector>(p_voice, role_), 76}};
            addKnobs({p_pitch, p_fine, p_pAmt, p_pTime, p_pCurve, p_sAmt, p_sRate, p_sDamp, p_port});
            break;
        case PanelId::Volume:
            display_ = add<VolumeDisplay>();
            header_ = {{add<Selector>(p_vDest, role_, "Velocity to"), 130},
                       {add<ValueBar>(p_vAmt, role_, "By"), 62},
                       {add<ValueBar>(p_bend, role_, "Bend"), 74}};
            addKnobs({p_atk, p_hold, p_dec, p_sus, p_rel, p_snap, p_vol, p_pan, p_vSens});
            break;
        default:
            display_ = add<FilterDisplay>();
            header_ = {{add<Selector>(p_track, role_, "Key track"), 128},
                       {add<Selector>(p_slope, role_, "Slope"), 104}};
            addKnobs({p_base, p_width, p_hpq, p_lpq, p_fAtk, p_fDec, p_bOfs, p_wOfs});
            break;
        }
    }

private:
    static std::string titleOf(PanelId id) {
        return id == PanelId::Pitch ? "Pitch" : id == PanelId::Volume ? "Volume" : "Filter";
    }

    static Role roleOf(PanelId id) {
        return id == PanelId::Pitch ? Role::Pitch : id == PanelId::Volume ? Role::Volume : Role::Filter;
    }

    void addKnobs(std::initializer_list<int> params) {
        for (int param : params)
            knobs_.push_back(addKnob(param));
    }

    void layout(Rect area) override {
        Rect title = area.takeTop(kTitleHeight, kSpacing);
        title.takeLeft(kTitleWidth);
        float needed = kSpacing * static_cast<float>(header_.size() - 1);
        for (const Header& h : header_)
            needed += h.minWidth;
        // Beside the title if there is room, otherwise in a row of their own.
        Rect strip = needed <= title.w ? title.takeRight(std::min(title.w, needed * 1.15f))
                                       : area.takeTop(kControlHeight, kSpacing);
        const float stretch = (strip.w - kSpacing * static_cast<float>(header_.size() - 1)) /
                              (needed - kSpacing * static_cast<float>(header_.size() - 1));
        for (const Header& h : header_)
            h.widget->bounds = strip.takeLeft(h.minWidth * stretch, kSpacing);

        const int rows = rowsFor(static_cast<int>(knobs_.size()), area.w, Knob::kMinWidth);
        const float forKnobs = static_cast<float>(rows) * kKnobRow, spare = area.h - forKnobs - kSpacing;
        display_->visible = spare >= kSmallestGraph;
        if (display_->visible) {
            const float shared = kSmallestGraph + (spare - kSmallestGraph) * 0.6f; // graph and knobs grow together ...
            const float leftOver = area.h - forKnobs * kLargestKnobs - kSpacing; // ... until the knobs are large enough
            display_->bounds = area.takeTop(std::max(shared, leftOver), kSpacing);
        }
        placeGrid(knobs_, area, Knob::kMinWidth, kKnobRow);
    }

    static constexpr float kTitleWidth = 62, kSmallestGraph = 34, kLargestKnobs = 1.7f;
    Widget* display_ = nullptr;
    std::vector<Header> header_;
    std::vector<Widget*> knobs_;
};

// ---------------------------------------------------------------------------------------------------------- oscillator

class OscillatorPanel final : public Panel {
public:
    OscillatorPanel(UiContext& context, int oscillator)
        : Panel(context, oscillator == 0 ? "Oscillator A" : "Oscillator B", oscillator == 0 ? Role::OscA : Role::OscB) {
        const bool a = oscillator == 0;
        table_ = add<Selector>(a ? p_aWave : p_bWave, role_);
        warp_ = add<Selector>(a ? p_aMode : p_bMode, role_, "Warp");
        view_ = add<WaveView>(oscillator);
        modes_ = {addMode("View", WaveView::Mode::View, "Shows the table and the wave you hear."),
                  addMode("Draw", WaveView::Mode::Draw,
                          "Draw your own waves with the mouse. A factory table is copied first, so nothing is lost."),
                  addMode("Harmonics", WaveView::Mode::Harmonics, "Build a wave from its first 32 harmonics.")};
        Button::Look import;
        import.text = "Import";
        import.role = role_;
        import.tip = {"Import a WAV", "",
                      "Loads a wavetable with 2048 samples per wave, or a single cycle of any length."};
        modes_.push_back(add<Button>(
            import, [this, a] { ui_.shell.requestFile(a ? FileRequest::ImportWaveA : FileRequest::ImportWaveB); }));
        for (int param : a ? std::vector<int>{p_aPos, p_aWarp, p_aBits}
                           : std::vector<int>{p_bPos, p_bWarp, p_bBits, p_bSemi, p_bFine})
            knobs_.push_back(addKnob(param));
    }

private:
    Widget* addMode(const char* name, WaveView::Mode mode, const char* help) {
        Button::Look look;
        look.text = name;
        look.role = role_;
        look.tip = {name, "", help};
        look.active = [this, mode] { return view_->mode() == mode; };
        return add<Button>(look, [this, mode] { view_->setMode(mode); });
    }

    void layout(Rect area) override {
        Rect title = area.takeTop(kTitleHeight, kSpacing);
        title.takeLeft(kTitleWidth);
        Rect buttons = title.w >= kButtonsWidth + kTableWidth ? title.takeRight(kButtonsWidth, kSpacing)
                                                              : area.takeTop(kControlHeight, kSpacing);
        constexpr float kShares[4] = {0.19f, 0.2f, 0.35f, 0.26f}; // by the length of the words
        const float usable = buttons.w - 3 * 4;
        for (size_t i = 0; i < modes_.size(); ++i)
            modes_[i]->bounds = buttons.takeLeft(usable * kShares[i], 4);
        table_->bounds = title;

        Rect bottom = area.takeBottom(std::clamp(area.h * 0.32f, kKnobRow, 80.0f), kSpacing);
        view_->bounds = area;
        const Rect left = bottom.takeLeft(std::clamp(bottom.w * 0.3f, 104.0f, 150.0f), kSpacing);
        warp_->bounds = {left.x, left.centre().y - kControlHeight / 2 - 4, left.w, kControlHeight};
        placeGrid(knobs_, bottom, Knob::kMinWidth, kKnobRow);
    }

    static constexpr float kTitleWidth = 92, kButtonsWidth = 214, kTableWidth = 90;
    Selector *table_, *warp_;
    WaveView* view_;
    std::vector<Widget*> modes_, knobs_;
};

// ----------------------------------------------------------------------------------------------------------------- mix

class MixPanel final : public Panel {
public:
    explicit MixPanel(UiContext& context) : Panel(context, "Mix", Role::Effects) {
        choices_ = {add<Selector>(p_uni, role_, "Unison"), add<Selector>(p_subOct, role_, "Sub"),
                    add<Selector>(p_phase, role_, "Phase"), add<Selector>(p_digi, role_, "Core")};
        for (int param : {p_mix, p_sub, p_noise, p_nColor, p_uDet, p_uWid})
            sources_.push_back(addKnob(param));
        envelope_ = {addKnob(p_wAtk), addKnob(p_wDec), add<Knob>(p_wAmtA, Role::OscA), add<Knob>(p_wAmtB, Role::OscB)};
    }

    void drawFrame(Canvas& canvas) const override {
        Panel::drawFrame(canvas);
        const Theme& theme = canvas.theme();
        if (wide_)
            canvas.line({caption_.x - 8, caption_.y}, {caption_.x - 8, bounds_.bottom() - 14}, theme.line);
        else
            canvas.line({caption_.x, caption_.y - 2}, {caption_.right(), caption_.y - 2}, theme.line);
        canvas.text(caption_.x, caption_.centre().y + 1, "Wave envelope", {Font::Bold, 13, theme.softText});
    }

private:
    void layout(Rect area) override {
        wide_ = area.w >= kWideWidth;
        Rect title = area.takeTop(kTitleHeight, kSpacing);
        if (wide_) { // one row: choices beside the title, all knobs below
            Rect right = area.takeRight(area.w * 0.4f, 16);
            title.takeLeft(kTitleWidth);
            caption_ = {right.x, title.y, right.w, kTitleHeight};
            const Rect strip = title.takeLeft(right.x - title.x - 24);
            for (int i = 0; i < 4; ++i)
                choices_[static_cast<size_t>(i)]->bounds = strip.column(i, 4, kSpacing);
            placeGrid(sources_, area, Knob::kMinWidth, kKnobRow);
            placeGrid(envelope_, right, Knob::kMinWidth, kKnobRow);
            return;
        }
        title.takeLeft(kTitleWidth);
        choices_[0]->bounds = title.column(0, 2, kSpacing);
        choices_[1]->bounds = title.column(1, 2, kSpacing);
        const Rect second = area.takeTop(kControlHeight, kSpacing);
        const Rect aligned{title.x, second.y, title.w, second.h};
        choices_[2]->bounds = aligned.column(0, 2, kSpacing);
        choices_[3]->bounds = aligned.column(1, 2, kSpacing);
        const int rows = rowsFor(static_cast<int>(sources_.size()), area.w, Knob::kMinWidth);
        const float share = static_cast<float>(rows) / static_cast<float>(rows + 1);
        placeGrid(sources_, area.takeTop((area.h - kCaptionHeight) * share, 3), Knob::kMinWidth, kKnobRow - 4);
        caption_ = area.takeTop(kCaptionHeight - 3);
        placeGrid(envelope_, area, Knob::kMinWidth, kKnobRow - 4);
    }

    static constexpr float kTitleWidth = 40, kWideWidth = 640, kCaptionHeight = 18;
    std::vector<Widget*> choices_, sources_, envelope_;
    Rect caption_;
    bool wide_ = false;
};

// ------------------------------------------------------------------------------------------------------------- effects

/// Groups of knobs that flow into as many rows as needed.
class EffectsPanel final : public Panel {
public:
    explicit EffectsPanel(UiContext& context) : Panel(context, "", Role::Effects) {
        addGroup("Drive", p_drvT, {p_drive, p_srr});
        addGroup("Body", p_body, {p_bodyM, p_bodyD, p_bodyT});
        addGroup("EQ", -1, {p_eqF, p_eqG});
        addGroup("Flanger", -1, {p_flM, p_flR, p_flD, p_flF});
        addGroup("Delay", -1, {p_dSnd, p_dTim, p_dFb, p_dBas, p_dWid});
        addGroup("Reverb", -1, {p_rMix, p_rSize, p_rDec});
        addGroup("Loudness", -1, {p_squash, p_clip});
    }

    void drawFrame(Canvas& canvas) const override {
        Panel::drawFrame(canvas);
        const Theme& theme = canvas.theme();
        for (const Group& g : groups_) {
            canvas.text(g.area.x, g.area.y + kTitleHeight / 2, g.title, {Font::Bold, kTitleSize, theme.role(role_)});
            if (!g.firstInRow)
                canvas.line({g.area.x - kBetween / 2, g.area.y + 4}, {g.area.x - kBetween / 2, g.area.bottom() - 4},
                            theme.line);
        }
    }

private:
    struct Group {
        std::string title;
        Widget* choice = nullptr;
        std::vector<Widget*> knobs;
        Rect area;
        bool firstInRow = true;

        int columns(int lines) const { return (static_cast<int>(knobs.size()) + lines - 1) / lines; }

        float minWidth() const {
            return std::max(static_cast<float>(knobs.size()) * Knob::kMinWidth, choice != nullptr ? 118.0f : 62.0f);
        }
    };

    void addGroup(const char* title, int choice, std::initializer_list<int> params) {
        Group g;
        g.title = title;
        if (choice >= 0)
            g.choice = add<Selector>(choice, role_);
        for (int param : params)
            g.knobs.push_back(addKnob(param));
        groups_.push_back(std::move(g));
    }

    using Row = std::vector<Group*>;

    /// Fills rows from left to right, each at most `width` wide.
    std::vector<Row> split(float width) {
        std::vector<Row> rows;
        float used = 0;
        for (Group& g : groups_) {
            const float needed = g.minWidth() + kBetween;
            if (rows.empty() || used + needed > width + kBetween) {
                rows.emplace_back();
                used = 0;
            }
            rows.back().push_back(&g);
            used += needed;
        }
        return rows;
    }

    void layout(Rect area) override {
        float width = area.w;
        std::vector<Row> rows = split(width);
        while (width > 100) { // even rows rather than a short last one
            width *= 0.95f;
            auto narrower = split(width);
            if (narrower.size() > rows.size())
                break;
            rows = std::move(narrower);
        }
        const auto count = static_cast<int>(rows.size());
        for (int i = 0; i < count; ++i)
            placeRow(rows[static_cast<size_t>(i)], area.row(i, count, kSpacing));
    }

    static void placeRow(const Row& row, Rect area) {
        float needed = 0;
        for (const Group* g : row)
            needed += g->minWidth();
        const float stretch = (area.w - kBetween * static_cast<float>(row.size() - 1)) / needed;
        const float knobHeight = area.h - kTitleHeight - 2;

        // One or two lines of knobs, the same for all groups: whichever makes the smallest knob larger.
        const auto smallestKnob = [&](int lines) {
            float fit = knobHeight / (static_cast<float>(lines) * kKnobRow);
            for (const Group* g : row)
                fit =
                    std::min(fit, g->minWidth() * stretch / (static_cast<float>(g->columns(lines)) * Knob::kMinWidth));
            return fit;
        };
        const int lines = smallestKnob(2) > smallestKnob(1) ? 2 : 1;

        for (Group* g : row) {
            g->firstInRow = g == row.front();
            g->area = area.takeLeft(g->minWidth() * stretch, kBetween);
            Rect inner = g->area;
            Rect top = inner.takeTop(kTitleHeight, 2);
            if (g->choice != nullptr) {
                top.takeLeft(42);
                g->choice->bounds = top.takeRight(std::min(top.w, 110.0f));
            }
            placeColumns(g->knobs, inner, g->columns(lines));
        }
    }

    static constexpr float kBetween = 20;
    std::vector<Group> groups_;
};

// ---------------------------------------------------------------------------------------------------------------- LFOs

class LfoPanel final : public Panel {
public:
    explicit LfoPanel(UiContext& context) : Panel(context, "", Role::Modulation) {
        for (int i = 0; i < kLfos; ++i) {
            Block& b = blocks_[static_cast<size_t>(i)];
            b.target = add<Selector>(lfoParam(i, kLfoTarget), role_);
            for (LfoField field : {kLfoTrigger, kLfoShape, kLfoMult})
                b.choices.push_back(add<Selector>(lfoParam(i, field), role_));
            b.display = add<LfoDisplay>(i);
            for (LfoField field : {kLfoSpeed, kLfoInterlace, kLfoDepth})
                b.knobs.push_back(addKnob(lfoParam(i, field)));
        }
    }

    void drawFrame(Canvas& canvas) const override {
        Panel::drawFrame(canvas);
        for (size_t i = 0; i < blocks_.size(); ++i) {
            const Rect& r = blocks_[i].area;
            canvas.text(r.x, r.y + kTitleHeight / 2, "LFO " + std::to_string(i + 1),
                        {Font::Bold, kTitleSize, canvas.theme().role(role_)});
            if (i > 0)
                canvas.line({r.x - kBetween / 2, r.y + 4}, {r.x - kBetween / 2, r.bottom() - 4}, canvas.theme().line);
        }
    }

private:
    struct Block {
        Widget *target = nullptr, *display = nullptr;
        std::vector<Widget*> choices, knobs;
        Rect area;
    };

    void layout(Rect area) override {
        for (int i = 0; i < kLfos; ++i) {
            Block& b = blocks_[static_cast<size_t>(i)];
            b.area = area.column(i, kLfos, kBetween);
            Rect inner = b.area;
            Rect top = inner.takeTop(kTitleHeight, 6);
            top.takeLeft(44);
            b.target->bounds = top;
            const Rect strip = inner.takeTop(kControlHeight, 6);
            for (int c = 0; c < 3; ++c)
                b.choices[static_cast<size_t>(c)]->bounds = strip.column(c, 3, 4);
            const Rect knobs = inner.takeBottom(std::clamp(inner.h * 0.55f, kKnobRow, 78.0f), 4);
            b.display->bounds = inner;
            b.display->visible = inner.h >= 18;
            placeGrid(b.knobs, knobs, 40, kKnobRow);
        }
    }

    static constexpr float kBetween = 22;
    std::array<Block, kLfos> blocks_;
};

// --------------------------------------------------------------------------------------------------------------- steps

class StepsPanel final : public Panel {
public:
    explicit StepsPanel(UiContext& context) : Panel(context, "", Role::Modulation) {
        settings_ = {add<Selector>(p_seqM, role_), add<Selector>(p_seqR, role_), add<ValueBar>(p_seqL, role_, "Length"),
                     add<ValueBar>(p_seqS, role_, "Swing"), add<ValueBar>(p_tempo, role_, "BPM")};
        grid_ = add<StepGrid>();
        settings_.push_back(add<PageButtons>(*grid_));
        for (StepBar::Field field :
             {StepBar::Field::Note, StepBar::Field::Velocity, StepBar::Field::Gate, StepBar::Field::Rolls})
            details_.push_back(add<StepBar>(field));
        const auto selected = [this] { return ui_.session.selectedStep() >= 0; };

        Button::Look slide;
        slide.text = "Slide";
        slide.role = Role::OscB;
        slide.enabled = selected;
        slide.active = [this] { return ui_.session.pattern()[ui_.session.selectedStep()].slide; };
        slide.tip = {"Slide", "",
                     "Glides from the step before without starting a new note. Set the speed with Glide time."};
        details_.push_back(add<Button>(slide, [this] {
            Step& step = ui_.session.editStep(ui_.session.selectedStep());
            step.slide = !step.slide;
        }));
        Button::Look unlock;
        unlock.text = "Clear locks";
        unlock.enabled = selected;
        unlock.tip = {"Clear locks", "", "Removes every lock of this step. Its note stays."};
        details_.push_back(
            add<Button>(unlock, [this] { ui_.session.editStep(ui_.session.selectedStep()).locks.clear(); }));
        Button::Look sound;
        sound.text = "Sound...";
        sound.enabled = selected;
        sound.tip = {
            "Step sound", "",
            "Gives this step a complete sound of its own: a preset, or everything as it is now. Also copies steps."};
        sound_ = add<Button>(sound, [this] { openSoundMenu(); });
        details_.push_back(sound_);
        Button::Look done;
        done.text = "Done";
        done.role = Role::Locks;
        done.enabled = done.active = selected;
        done.tip = {"Done", "", "Stops editing this step. The knobs then change the whole sound again."};
        details_.push_back(add<Button>(done, [this] { ui_.session.selectStep(-1); }));
    }

    void drawFrame(Canvas& canvas) const override {
        Panel::drawFrame(canvas);
        const Theme& theme = canvas.theme();
        const int step = ui_.session.selectedStep();
        const float y = bounds_.y + kPaddingTop + kTitleHeight / 2;
        const bool recording = ui_.session.isRecording();
        const std::string title = recording ? "Record" : step < 0 ? "Steps" : "Step " + std::to_string(step + 1);
        canvas.text(bounds_.x + kPadding, y, title,
                    {Font::Bold, kTitleSize, recording ? theme.danger : theme.role(role_)});
        if (step >= 0 || recording)
            canvas.outline(bounds_, 10, recording ? theme.danger : theme.role(Role::Locks), 2);
    }

private:
    void openSoundMenu() {
        enum Choice { CopyStep = -4, PasteStep, LockAll };

        std::vector<MenuItem> items{
            {"This step", 0, true}, {"Lock everything as it is", LockAll}, {"Copy step", CopyStep}};
        if (ui_.session.canPasteStep())
            items.push_back({"Paste step", PasteStep});
        appendPresets(items, {});
        ui_.shell.openMenu(sound_->bounds, std::move(items), [this](int choice) {
            Session& session = ui_.session;
            const int step = session.selectedStep();
            if (step < 0)
                return;
            if (choice == CopyStep)
                return session.copyStep(step);
            if (choice == PasteStep)
                return session.pasteStep(step);
            ParamSet sound;
            if (choice == LockAll)
                for (int p = 0; p < kNumParams; ++p)
                    sound[p] = session.value(p);
            else
                sound = Session::factorySequence(choice).sound;
            session.lockWholeSound(step, sound);
            session.editStep(step).trigger = true;
            ui_.shell.showMessage("Step " + std::to_string(step + 1) + " has its own sound now");
        });
    }

    void layout(Rect area) override {
        Rect title = area.takeTop(kTitleHeight, kSpacing);
        title.takeLeft(kTitleWidth);
        constexpr float kShares[6] = {0.17f, 0.15f, 0.19f, 0.19f, 0.17f, 0.13f};
        const float usable = title.w - 5 * 5;
        for (size_t i = 0; i < settings_.size(); ++i)
            settings_[i]->bounds = title.takeLeft(usable * kShares[i], 5);
        const Rect strip = area.takeBottom(kControlHeight, kSpacing);
        for (size_t i = 0; i < details_.size(); ++i)
            details_[i]->bounds = strip.column(static_cast<int>(i), static_cast<int>(details_.size()), 5);
        grid_->bounds = area;
    }

    static constexpr float kTitleWidth = 56;
    std::vector<Widget*> settings_, details_;
    StepGrid* grid_;
    Widget* sound_;
};

// ----------------------------------------------------------------------------------------------------------- sequences

/// The slots, and how they are played and edited. Everything in one line if there is room.
class SequencesPanel final : public Panel {
public:
    explicit SequencesPanel(UiContext& context) : Panel(context, "", Role::Modulation) {
        slots_ = add<SequenceSlots>();
        controls_.push_back({add<Selector>(p_launch, role_), 104});

        Button::Look latch;
        latch.text = "Latch";
        latch.role = Role::Modulation;
        latch.active = [this] { return ui_.session.knob(p_latch) > 0.5f; };
        latch.tip = {"Latch", "", paramInfo(p_latch).help};
        controls_.push_back({add<Button>(latch,
                                         [this] {
                                             const bool on = ui_.session.knob(p_latch) < 0.5f;
                                             ui_.session.set(p_latch, on ? 1.0f : 0.0f);
                                             if (on && ui_.session.knob(p_seqM) < 0.5f)
                                                 ui_.session.turnSequencerOn();
                                         }),
                             50});
        controls_.push_back({add<ValueBar>(p_root, role_, "Root"), 78});

        Button::Look record;
        record.icon = Canvas::Icon::Record;
        record.role = Role::Pitch;
        record.active = [this] { return ui_.session.isRecording(); };
        record.tip = {"Record", "",
                      "Play keys and turn knobs: notes become steps and knob moves become locks. Click again to stop."};
        controls_.push_back({add<Button>(record,
                                         [this] {
                                             const bool on = !ui_.session.isRecording();
                                             ui_.session.setRecording(on);
                                             if (on)
                                                 ui_.shell.showMessage(ui_.session.isRunning()
                                                                           ? "Recording"
                                                                           : "Recording starts with the first key");
                                         }),
                             34});

        const auto button = [this](Canvas::Icon icon, Tip tip, std::function<bool()> enabled,
                                   std::function<void()> action) {
            Button::Look look;
            look.icon = icon;
            look.tip = std::move(tip);
            look.enabled = std::move(enabled);
            controls_.push_back({add<Button>(std::move(look), std::move(action)), 30});
        };
        button(
            Canvas::Icon::Undo, {"Undo", "", "Takes back the last change to a sequence, its sound or its steps."},
            [this] { return ui_.session.canUndo(); }, [this] { ui_.session.undo(); });
        button(
            Canvas::Icon::Redo, {"Redo", "", "Repeats what Undo took back."}, [this] { return ui_.session.canRedo(); },
            [this] { ui_.session.redo(); });
        button(Canvas::Icon::More, {"More", "", "Rename, copy, color, clear or save this sequence."}, {},
               [this] { openSequenceMenu(ui_, controls_.back().widget->bounds); });
    }

    void drawFrame(Canvas& canvas) const override { canvas.fill(bounds_, 10, canvas.theme().panel); }

private:
    struct Control {
        Widget* widget;
        float width;
    };

    void layout(Rect area) override {
        constexpr float kSpace = 5, kGapToSlots = 14, kSlotsNeed = kSequences * 50.0f;
        float width = kSpace * static_cast<float>(controls_.size() - 1);
        for (const Control& c : controls_)
            width += c.width;
        Rect line = area;
        if (area.w >= width + kGapToSlots + kSlotsNeed) {
            line = area.takeRight(width, kGapToSlots);
        } else {
            line = area.takeBottom(kControlHeight, kSpacing);
            width = std::min(width, line.w);
        }
        slots_->bounds = area;
        line.y = line.centre().y - kControlHeight / 2;
        line.h = kControlHeight;
        const float stretch = (line.w - kSpace * static_cast<float>(controls_.size() - 1)) /
                              (width - kSpace * static_cast<float>(controls_.size() - 1));
        for (const Control& c : controls_)
            c.widget->bounds = line.takeLeft(c.width * stretch, kSpace);
    }

    SequenceSlots* slots_;
    std::vector<Control> controls_;
};

// ----------------------------------------------------------------------------------------------------------------- pad

class PadPanel final : public Panel {
public:
    explicit PadPanel(UiContext& context) : Panel(context, "", Role::Modulation) {
        pad_ = add<TouchPad>();
        rows_[0] = {add<Selector>(p_xDest, role_, "X"), add<ValueBar>(p_xAmt, role_, "")};
        rows_[1] = {add<Selector>(p_yDest, role_, "Y"), add<ValueBar>(p_yAmt, role_, "")};
    }

private:
    void layout(Rect area) override {
        for (size_t i = rows_.size(); i-- > 0;) {
            Rect strip = area.takeBottom(kControlHeight, 5);
            rows_[i][1]->bounds = strip.takeRight(std::clamp(strip.w * 0.32f, 38.0f, 90.0f), 5);
            rows_[i][0]->bounds = strip;
        }
        pad_->bounds = area;
    }

    Widget* pad_;
    std::array<std::array<Widget*, 2>, 2> rows_;
};

} // namespace

std::unique_ptr<Panel> makePanel(UiContext& context, PanelId id) {
    switch (id) {
    case PanelId::OscA:
        return std::make_unique<OscillatorPanel>(context, 0);
    case PanelId::OscB:
        return std::make_unique<OscillatorPanel>(context, 1);
    case PanelId::Mix:
        return std::make_unique<MixPanel>(context);
    case PanelId::Pitch:
    case PanelId::Volume:
    case PanelId::Filter:
        return std::make_unique<ShaperPanel>(context, id);
    case PanelId::Effects:
        return std::make_unique<EffectsPanel>(context);
    case PanelId::Lfos:
        return std::make_unique<LfoPanel>(context);
    case PanelId::Sequences:
        return std::make_unique<SequencesPanel>(context);
    case PanelId::Steps:
        return std::make_unique<StepsPanel>(context);
    case PanelId::Pad:
        return std::make_unique<PadPanel>(context);
    case PanelId::Count:
        break;
    }
    return nullptr;
}

} // namespace elasto::ui
