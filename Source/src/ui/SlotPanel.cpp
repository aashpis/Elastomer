/**
 * @file SlotPanel.cpp
 * @brief One effect slot: what is loaded, its switch, its place in the order, and its knobs.
 */
#include "Panel.hpp"

namespace elasto::ui {
namespace {

/// All effects at a glance, for a slot that is empty.
class EffectPicker final : public Widget {
public:
    EffectPicker(UiContext& context, std::function<void(EffectType)> pick) : Widget(context), pick_(std::move(pick)) {}

    void draw(Canvas& canvas, const DrawState& state) override {
        const int over = state.hovered ? choiceAt(hover_) : 0;
        for (int type = 1; type < kEffectTypes; ++type) {
            const Rect r = cell(type);
            DrawState own;
            own.hovered = type == over;
            drawControlFace(canvas, r, own);
            canvas.textIn(r.inset(5, 0), effectInfo(static_cast<EffectType>(type)).name,
                          {Font::Bold, 13, canvas.theme().text, Align::Centre});
        }
    }

    void hover(Point at) override { hover_ = at; }

    void press(const Mouse& mouse) override {
        if (const int type = choiceAt(mouse.at); type > 0)
            pick_(static_cast<EffectType>(type));
    }

    Tip tip(Point at) const override {
        const int type = choiceAt(at);
        if (type == 0)
            return {"Empty slot", "", "Click an effect to load it here."};
        const EffectInfo& info = effectInfo(static_cast<EffectType>(type));
        return {info.name, "", info.help};
    }

    bool isShared() const override { return true; }

private:
    Rect cell(int type) const {
        constexpr int kChoices = kEffectTypes - 1;
        constexpr float kMinWidth = 118, kGap = 6, kMostHeight = 44;
        const int columns = bounds.w >= 5 * kMinWidth ? 5 : 2, rows = (kChoices + columns - 1) / columns;
        Rect area = bounds;
        const float height = std::min(area.h, static_cast<float>(rows) * (kMostHeight + kGap) - kGap);
        area = {area.x, area.centre().y - height / 2, area.w, height};
        return area.row((type - 1) / columns, rows, kGap).column((type - 1) % columns, columns, kGap);
    }

    int choiceAt(Point at) const {
        for (int type = 1; type < kEffectTypes; ++type)
            if (cell(type).contains(at))
                return type;
        return 0;
    }

    std::function<void(EffectType)> pick_;
    Point hover_;
};

class SlotPanel final : public Panel {
public:
    SlotPanel(UiContext& context, int slot)
        : Panel(context, "Slot " + std::to_string(slot + 1), Role::Effects), slot_(slot) {
        Button::Look choose;
        choose.opensMenu = true;
        choose.liveText = [this] { return std::string(effectInfo(loaded().type).name); };
        choose.tip = {"Effect", "",
                      "Loads another effect into this slot. All sequences share the effects, but each has its own knob "
                      "settings."};
        choose_ = add<Button>(choose, [this] { openMenu(); });

        Button::Look on;
        on.role = role_;
        on.enabled = [this] { return !isEmpty(); };
        on.active = [this] { return loaded().on; };
        on.liveText = [this] { return std::string(loaded().on || isEmpty() ? "On" : "Off"); };
        on.tip = {"On or off", "", "A switched-off effect keeps its settings and uses no CPU."};
        switch_ = add<Button>(on, [this] { ui_.session.switchEffect(slot_, !loaded().on); });

        earlier_ = addMove(Canvas::Icon::Left, -1, "Earlier", "Exchanges this slot with the one before it.");
        later_ = addMove(Canvas::Icon::Right, 1, "Later", "Exchanges this slot with the one after it.");
        picker_ = add<EffectPicker>([this](EffectType type) { load(type); });
        for (int k = 0; k < kSlotKnobs; ++k)
            knobs_.push_back(addKnob(slotParam(slot, k)));
    }

    void drawFrame(Canvas& canvas) const override {
        Panel::drawFrame(canvas);
        if (!help_.empty())
            canvas.paragraph(help_.x, help_.y + 6, help_.w,
                             isEmpty() ? "Choose an effect for this slot." : effectInfo(loaded().type).help,
                             {Font::Regular, 13, canvas.theme().softText});
    }

    void refresh() override {
        if (loaded().type != shown_)
            setBounds(bounds_);
    }

private:
    const RackSlot& loaded() const { return ui_.session.rack()[slot_]; }

    bool isEmpty() const { return loaded().type == EffectType::None; }

    Widget* addMove(Canvas::Icon icon, int distance, const char* name, const char* help) {
        const int other = slot_ + distance;
        Button::Look look;
        look.icon = icon;
        look.enabled = [this, other] {
            return other >= 0 && other < kRackSlots &&
                   !(isEmpty() && ui_.session.rack()[other].type == EffectType::None);
        };
        look.tip = {name, "", help};
        return add<Button>(look, [this, other] { ui_.session.swapEffects(slot_, other); });
    }

    void load(EffectType type) {
        ui_.session.loadEffect(slot_, type);
        if (type != EffectType::None)
            ui_.shell.showMessage(std::string(effectInfo(type).name) + " loaded");
    }

    void openMenu() {
        std::vector<MenuItem> items{{title_, 0, true}};
        for (int type = 0; type < kEffectTypes; ++type) {
            const auto effect = static_cast<EffectType>(type);
            items.push_back({effectInfo(effect).name, type, false, loaded().type == effect});
        }
        ui_.shell.openMenu(choose_->bounds, std::move(items), [this](int type) {
            if (static_cast<EffectType>(type) != loaded().type)
                load(static_cast<EffectType>(type));
        });
    }

    void layout(Rect area) override {
        constexpr float kTitleWidth = 46, kSwitchWidth = 38, kArrowWidth = 25;
        shown_ = loaded().type;
        Rect title = area.takeTop(kTitleHeight, kSpacing);
        title.takeLeft(kTitleWidth);
        later_->bounds = title.takeRight(kArrowWidth, 4);
        earlier_->bounds = title.takeRight(kArrowWidth, 8);
        switch_->bounds = title.takeRight(kSwitchWidth, 6);
        choose_->bounds = title.takeLeft(std::min(title.w, 190.0f));

        constexpr float kRoomForHelp = 150;
        help_ = area.h >= kRoomForHelp ? area.takeTop(34, 4) : Rect{};
        picker_->visible = isEmpty();
        picker_->bounds = area;
        std::vector<Widget*> used;
        for (int k = 0; k < kSlotKnobs; ++k) {
            Widget* const knob = knobs_[static_cast<size_t>(k)];
            knob->visible = effectInfo(shown_).uses(k);
            if (knob->visible)
                used.push_back(knob);
        }
        if (!used.empty())
            placeGrid(used, area, Knob::kMinWidth, kKnobRow);
    }

    int slot_;
    Rect help_;                           ///< empty if there is no room
    EffectType shown_ = EffectType::None; ///< that the layout was made for
    Widget *choose_, *switch_, *earlier_, *later_, *picker_;
    std::vector<Widget*> knobs_;
};

} // namespace

std::unique_ptr<Panel> makeSlotPanel(UiContext& context, int slot) {
    return std::make_unique<SlotPanel>(context, slot);
}

} // namespace elasto::ui
