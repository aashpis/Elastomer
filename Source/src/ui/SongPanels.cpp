/**
 * @file SongPanels.cpp
 * @brief The arranger and the three parts of the master chain.
 */
#include "BlockLane.hpp"
#include "MasterDisplays.hpp"
#include "Panel.hpp"
#include "SequenceSlots.hpp"

namespace elasto::ui {
namespace {

// ------------------------------------------------------------------------------------------------------------ arranger

class ArrangerPanel final : public Panel {
public:
    explicit ArrangerPanel(UiContext& context) : Panel(context, "Arranger", Role::Modulation) {
        lane_ = add<BlockLane>();

        Button::Look play;
        play.text = "Play arrangement";
        play.role = role_;
        play.active = [this] { return ui_.session.isArranged(); };
        play.enabled = [this] { return ui_.session.isArranged() || !blocks().empty(); };
        play.tip = {"Play arrangement", "", paramInfo(p_song).help};
        play_ = add<Button>(play, [this] { togglePlaying(); });

        Button::Look loop;
        loop.text = "Loop";
        loop.role = role_;
        loop.active = [this] { return ui_.session.song().loops; };
        loop.tip = {"Loop", "", "Starts again after the last block. Turned off, the arrangement stops there."};
        loop_ = add<Button>(loop, [this] { ui_.session.editSong([](Song& song) { song.loops = !song.loops; }); });

        addEditors();
    }

    void drawFrame(Canvas& canvas) const override {
        Panel::drawFrame(canvas);
        if (blocks().empty())
            return;
        double beats = 0;
        for (const SongBlock& b : blocks())
            beats += b.repeats * ui_.session.sequenceBeats(b.slot);
        const auto bpm = static_cast<double>(Telemetry::read(ui_.session.telemetry()->bpm));
        const int seconds =
            static_cast<int>(beats * 60 / (bpm > 1 ? bpm : static_cast<double>(ui_.session.knob(p_tempo))));
        std::string text = formatNumber(static_cast<float>(beats), beats == std::floor(beats) ? 0 : 1) + " beats, " +
                           std::to_string(seconds / 60) + (seconds % 60 < 10 ? ":0" : ":") +
                           std::to_string(seconds % 60);
        canvas.textIn(length_, text, {Font::Regular, 13, canvas.theme().softText});
    }

private:
    const std::vector<SongBlock>& blocks() const { return ui_.session.song().blocks; }

    const SongBlock& selected() const { return blocks()[static_cast<size_t>(lane_->selected())]; }

    /// Changes one property of the selected block.
    template <class T>
    void change(T SongBlock::*field, T value) {
        ui_.session.editSong([&](Song& song) { song.blocks[static_cast<size_t>(lane_->selected())].*field = value; });
    }

    void togglePlaying() {
        const bool on = !ui_.session.isArranged();
        ui_.session.setArranged(on);
        if (!on || ui_.session.isRunning())
            return;
        const bool host = ui_.session.knob(p_seqM) > 1.5f;
        ui_.shell.showMessage(host ? "The arrangement plays along with your song"
                                   : "Hold a key to play the arrangement");
    }

    void addEditors() {
        const auto isSelected = [this] { return lane_->selected() >= 0; };
        Button::Look sequence;
        sequence.liveText = [this] {
            return lane_->selected() < 0 ? "Sequence" : sequenceTitle(ui_.session, selected().slot);
        };
        sequence.enabled = isSelected;
        sequence.tip = {"Sequence", "", "Which sequence the selected block plays."};
        sequence_ = add<Button>(sequence, [this] { chooseSequence(); });
        editors_ = {sequence_};

        const auto addNumber = [&](int SongBlock::*field, NumberBar::Look look) {
            look.role = role_;
            look.enabled = isSelected;
            look.shared = true;
            look.hint = "Click a block first";
            editors_.push_back(add<NumberBar>(
                std::move(look), [this, field] { return selected().*field; },
                [this, field](int value) { change(field, value); }));
        };
        NumberBar::Look repeats{"Repeats", 1, SongBlock::kMostRepeats,
                                "How often the sequence plays before the next block."};
        addNumber(&SongBlock::repeats, repeats);
        NumberBar::Look transpose{"Transpose", -SongBlock::kMostTranspose, SongBlock::kMostTranspose,
                                  "Moves all notes of the block up or down, in semitones."};
        transpose.print = [](int value) { return (value > 0 ? "+" : "") + std::to_string(value) + " st"; };
        addNumber(&SongBlock::transpose, transpose);

        const auto addButton = [&](const char* text, const char* help, std::function<void()> action) {
            Button::Look look;
            look.text = text;
            look.enabled = isSelected;
            look.tip = {text, "", help};
            editors_.push_back(add<Button>(look, std::move(action)));
        };
        addButton("Duplicate", "Puts a copy behind the selected block.", [this] { lane_->duplicateSelected(); });
        addButton("Delete", "Removes the selected block. The sequence itself stays.",
                  [this] { lane_->removeSelected(); });
    }

    void chooseSequence() {
        std::vector<MenuItem> items{{"Sequence", 0, true}};
        for (int slot = 0; slot < kSequences; ++slot)
            if (ui_.session.bank()[slot].used) {
                MenuItem item{sequenceTitle(ui_.session, slot), slot, false, slot == selected().slot};
                item.swatch = sequenceColor(ui_.settings.theme(), ui_.session.bank()[slot].color);
                items.push_back(std::move(item));
            }
        ui_.shell.openMenu(sequence_->bounds, std::move(items), [this](int slot) {
            if (lane_->selected() >= 0)
                change(&SongBlock::slot, slot);
        });
    }

    void layout(Rect area) override {
        constexpr float kTitleWidth = 72, kPlayWidth = 126, kLoopWidth = 50;
        Rect title = area.takeTop(kTitleHeight, kSpacing);
        title.takeLeft(kTitleWidth);
        loop_->bounds = title.takeRight(kLoopWidth, 5);
        play_->bounds = title.takeRight(kPlayWidth, 10);
        length_ = title;
        Rect strip = area.takeBottom(kControlHeight, kSpacing);
        if (strip.w > kMostStrip)
            strip.w = kMostStrip;
        constexpr float kShares[] = {0.26f, 0.2f, 0.24f, 0.16f, 0.14f};
        const float usable = strip.w - 4 * 5;
        for (size_t i = 0; i < editors_.size(); ++i)
            editors_[i]->bounds = strip.takeLeft(usable * kShares[i], 5);
        lane_->bounds = area;
    }

    static constexpr float kMostStrip = 760;
    BlockLane* lane_;
    Widget *play_, *loop_, *sequence_;
    std::vector<Widget*> editors_;
    Rect length_;
};

// -------------------------------------------------------------------------------------------------------------- master

/// A switch, a graph and the knobs of one part of the master chain.
class MasterPanel final : public Panel {
public:
    MasterPanel(UiContext& context, PanelId id) : Panel(context, titleOf(id), Role::Effects) {
        switch (id) {
        case PanelId::MasterEq:
            addSwitch(p_eqOn);
            display_ = add<EqCurve>();
            addKnobs({p_mLowF, p_mLowG, p_mMidF, p_mMidG, p_mHighF, p_mHighG});
            break;
        case PanelId::MasterCompressor:
            addSwitch(p_cmpOn);
            display_ = add<CompressorCurve>();
            addKnobs({p_mThr, p_mRat, p_mAtk, p_mRel, p_mMake, p_mMix});
            break;
        default:
            addSwitch(p_limOn);
            display_ = add<LimiterMeter>();
            addKnobs({p_mGain, p_mCeil, p_mLRel});
            break;
        }
    }

private:
    static std::string titleOf(PanelId id) {
        return id == PanelId::MasterEq           ? "Master EQ"
               : id == PanelId::MasterCompressor ? "Master compressor"
                                                 : "Master limiter";
    }

    void addSwitch(int param) {
        Button::Look look;
        look.role = role_;
        look.active = [this, param] { return ui_.session.knob(param) > 0.5f; };
        look.liveText = [active = look.active] { return active() ? "On" : "Off"; };
        look.tip = {paramInfo(param).name, "", paramInfo(param).help};
        switch_ =
            add<Button>(look, [this, param] { ui_.session.set(param, ui_.session.knob(param) > 0.5f ? 0.0f : 1.0f); });
    }

    void addKnobs(std::initializer_list<int> params) {
        for (int param : params)
            knobs_.push_back(addKnob(param));
    }

    void layout(Rect area) override {
        constexpr float kSwitchWidth = 44, kWide = 480;
        Rect title = area.takeTop(kTitleHeight, kSpacing);
        switch_->bounds = title.takeRight(kSwitchWidth);
        if (area.w >= kWide &&
            knobs_.size() <= 3) { // the limiter on a page of its own row: graph and knobs side by side
            display_->bounds = area.takeLeft(area.w * 0.55f, 14);
            placeColumns(knobs_, area, static_cast<int>(knobs_.size()));
            return;
        }
        Rect knobs = area.takeBottom(std::clamp(area.h * 0.38f, kKnobRow, 80.0f), kSpacing);
        display_->bounds = area;
        placeColumns(knobs_, knobs, static_cast<int>(knobs_.size()));
    }

    Widget *switch_ = nullptr, *display_ = nullptr;
    std::vector<Widget*> knobs_;
};

} // namespace

std::unique_ptr<Panel> makeArrangerPanel(UiContext& context) {
    return std::make_unique<ArrangerPanel>(context);
}

std::unique_ptr<Panel> makeMasterPanel(UiContext& context, PanelId id) {
    return std::make_unique<MasterPanel>(context, id);
}

} // namespace elasto::ui
