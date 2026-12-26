#include "SequenceSlots.hpp"
#include "Controls.hpp"

namespace elasto::ui {

Rgb sequenceColor(const Theme& theme, int color) {
    static constexpr Role kRoles[kSequenceColors] = {Role::OscA,   Role::OscB,    Role::Pitch,      Role::Volume,
                                                     Role::Filter, Role::Effects, Role::Modulation, Role::Locks};
    return theme.role(kRoles[static_cast<size_t>(std::clamp(color, 0, kSequenceColors - 1))]);
}

std::string describeTiming(const Session& session, int slot) {
    const int steps = session.stepOrder(slot).count();
    return std::to_string(steps) + (steps == 1 ? " step of " : " steps of ") +
           formatValue(p_seqR, session.knobOf(slot, p_seqR));
}

void addToArrangement(UiContext& context, int slot) {
    const bool added = context.session.addBlock(slot);
    context.shell.showMessage(added ? "Sequence " + std::to_string(slot + 1) + " added to the arrangement"
                                    : "The arrangement is full");
}

std::string sequenceTitle(const Session& session, int slot) {
    const Sequence& sequence = session.bank()[slot];
    return std::to_string(slot + 1) + (sequence.used ? sequence.name.empty() ? "" : "  " + sequence.name : "  Empty");
}

void drawStepMarks(Canvas& canvas, const Session& session, int slot, const Rect& area, Rgb ink) {
    constexpr float kRange = 24;
    const Pattern& steps = session.bank()[slot].steps;
    const StepOrder order = session.stepOrder(slot);
    const int length = order.count();
    std::vector<Rect> notes, dots;
    for (int i = 0; i < length; ++i) {
        const Step& step = steps[order.at(i)];
        const Rect column = area.column(i, std::max(length, kPageSteps));
        const float height = std::clamp(static_cast<float>(step.note) / kRange, -1.0f, 1.0f);
        const Rect mark{column.x, area.centre().y - height * (area.h / 2 - 2) - 1.5f, std::max(1.5f, column.w - 1), 3};
        if (step.trigger)
            notes.push_back(mark);
        else if (step.isActive())
            dots.push_back({mark.x, area.bottom() - 2, mark.w, 2});
    }
    canvas.fillAll(notes, ink);
    canvas.fillAll(dots, ink, 0.45f);
}

void openSequenceMenu(UiContext& context, const Rect& anchor) {
    enum Choice { Rename, Duplicate, Copy, Paste, Double, Arrange, Clear, SoundToAll, SaveOne, SaveAll, FirstColor };

    Session& session = context.session;
    std::vector<MenuItem> items{{"Sequence " + std::to_string(session.shown() + 1), 0, true},
                                {"Rename...", Rename},
                                {"Duplicate", Duplicate},
                                {"Copy", Copy}};
    if (session.canPaste())
        items.push_back({"Paste over it", Paste});
    if (session.length() < kSteps)
        items.push_back({"Double the length", Double});
    items.push_back({"Add to the arrangement", Arrange});
    items.push_back({"Clear steps and locks", Clear});
    if (session.bank().usedCount() > 1)
        items.push_back({"Use this sound in every sequence", SoundToAll});
    items.push_back({"Save this sequence...", SaveOne});
    items.push_back({"Save all sequences...", SaveAll});
    items.push_back({"Color", 0, true});
    for (int c = 0; c < kSequenceColors; ++c) {
        MenuItem item{"Color " + std::to_string(c + 1), FirstColor + c, false,
                      session.bank()[session.shown()].color == c};
        item.swatch = sequenceColor(context.settings.theme(), c);
        items.push_back(std::move(item));
    }

    context.shell.openMenu(anchor, std::move(items), [&context](int choice) {
        Session& s = context.session;
        Shell& shell = context.shell;
        switch (choice) {
        case Rename:
            shell.askForName();
            break;
        case Duplicate: {
            const int slot = s.duplicateSequence();
            shell.showMessage(slot < 0 ? "All 16 slots are in use" : "Copied to sequence " + std::to_string(slot + 1));
            break;
        }
        case Copy:
            s.copySequence();
            shell.showMessage("Sequence copied. Paste it from the menu of another one");
            break;
        case Paste:
            s.pasteSequence();
            break;
        case Double:
            s.doubleLength();
            shell.showMessage("Length is now " + std::to_string(s.length()) + " steps");
            break;
        case Arrange:
            addToArrangement(context, s.shown());
            break;
        case Clear:
            s.clearPattern();
            shell.showMessage("Steps cleared");
            break;
        case SoundToAll:
            s.copySoundToAll();
            shell.showMessage("Every sequence uses this sound now");
            break;
        case SaveOne:
            shell.requestFile(FileRequest::SavePreset);
            break;
        case SaveAll:
            shell.requestFile(FileRequest::SaveBank);
            break;
        default:
            s.colorSequence(choice - FirstColor);
        }
    });
}

int SequenceSlots::columns() const {
    if (style_ == Style::Pads)
        return bounds.w >= 8 * kMinPad * 0.72f ? 8 : 4;
    return bounds.w >= kSequences * (kMinCell + 4) - 4 ? 16 : 8;
}

Rect SequenceSlots::cell(int slot) const {
    const int perRow = columns();
    const float gap = style_ == Style::Pads ? 7 : 4;
    return bounds.row(slot / perRow, kSequences / perRow, gap + 1).column(slot % perRow, perRow, gap);
}

int SequenceSlots::slotAt(Point at) const {
    for (int slot = 0; slot < kSequences; ++slot)
        if (cell(slot).contains(at))
            return slot;
    return -1;
}

void SequenceSlots::draw(Canvas& canvas, const DrawState& state) {
    const int over = state.hovered ? slotAt(hover_) : -1;
    for (int slot = 0; slot < kSequences; ++slot) {
        if (session().bank()[slot].used)
            drawUsed(canvas, slot, cell(slot), over == slot);
        else
            drawEmpty(canvas, slot, cell(slot), over == slot);
    }
}

void SequenceSlots::drawUsed(Canvas& canvas, int slot, const Rect& r, bool hovered) const {
    const Theme& theme = canvas.theme();
    const Sequence& sequence = session().bank()[slot];
    const Rgb accent = sequenceColor(theme, sequence.color);
    const bool shown = session().shown() == slot, queued = session().queued() == slot;
    canvas.shadow(r, 6, hovered ? 1.5f : 1.0f);
    canvas.fill(r, 6, shown ? accent : hovered ? theme.controlHover : theme.control);
    if (!shown) {
        const auto clip = canvas.clip({r.x, r.y, 5, r.h});
        canvas.fill(r, 6, accent);
    }
    if (queued)
        canvas.outline(r.inset(-1.5f), 7.5f, accent, 2.5f);

    const Rgb ink = shown ? readableOn(accent) : theme.text;
    Rect inner{r.x + (shown ? 6 : 9), r.y, r.w - (shown ? 10 : 12), r.h};
    constexpr float kHeadline = 20, kRoomForSteps = 40;
    if (r.h >= kRoomForSteps) {
        Rect steps = inner.inset(2, 7);
        steps.takeTop(kHeadline - 3);
        inner.y += 4;
        inner.h = kHeadline;
        constexpr float kRoomForTiming = 78;
        if (r.h >= kRoomForTiming) // every sequence has its own
            canvas.textIn(steps.takeBottom(15, 1), describeTiming(session(), slot),
                          {Font::Regular, 11.5f, shown ? ink : theme.softText});
        drawStepMarks(canvas, session(), slot, steps, shown ? ink : accent);
    }
    const std::string number = std::to_string(slot + 1);
    canvas.textIn(inner.takeLeft(number.size() > 1 ? 14.0f : 8.0f, 3), number, {Font::Bold, 13, ink});
    canvas.textIn(inner, sequence.name, {Font::Regular, 12, shown ? ink : theme.softText});

    if (shown && session().isRunning()) { // how far it has played
        const StepOrder order = session().stepOrder(slot);
        const float played =
            static_cast<float>(order.before(std::max(0, Telemetry::read(session().telemetry()->step))) + 1) /
            static_cast<float>(order.count());
        canvas.fill({r.x + 4, r.bottom() - 4, (r.w - 8) * std::min(played, 1.0f), 2}, 1, ink);
    }
}

void SequenceSlots::drawEmpty(Canvas& canvas, int slot, const Rect& r, bool hovered) const {
    const Theme& theme = canvas.theme();
    canvas.outline(r, 6, hovered ? theme.softText : theme.line);
    canvas.textIn(r, hovered ? "+" : std::to_string(slot + 1),
                  {Font::Bold, hovered ? 16.0f : 12.5f, hovered ? theme.text : theme.faintText, Align::Centre});
}

void SequenceSlots::press(const Mouse& mouse) {
    const int slot = slotAt(mouse.at);
    if (slot < 0)
        return;
    const bool byHand = session().isArranged() && session().isRunning();
    if (session().bank()[slot].used)
        session().launch(slot);
    else
        session().addSequence(slot);
    if (byHand && !session().isArranged())
        ui.shell.showMessage("You have taken over from the arrangement");
}

void SequenceSlots::secondaryClick(const Mouse& mouse) {
    const int slot = slotAt(mouse.at);
    if (slot < 0 || !session().bank()[slot].used)
        return;
    if (slot == session().shown())
        return openSequenceMenu(ui, cell(slot));

    enum Choice { Arrange, Delete };

    ui.shell.openMenu(
        cell(slot),
        {{"Sequence " + std::to_string(slot + 1), 0, true}, {"Add to the arrangement", Arrange}, {"Delete", Delete}},
        [this, slot](int choice) {
            if (choice == Arrange)
                return addToArrangement(ui, slot);
            session().removeSequence(slot);
            ui.shell.showMessage("Sequence deleted. Undo brings it back");
        });
}

Tip SequenceSlots::tip(Point at) const {
    const int slot = slotAt(at);
    if (slot < 0)
        return {};
    const Sequence& sequence = session().bank()[slot];
    const std::string title = "Sequence " + std::to_string(slot + 1);
    if (!sequence.used)
        return {title, "", "Empty. Click to start a new sequence here with the current sound."};
    const std::string name = sequence.name + (sequence.name.empty() ? "" : ", ") + describeTiming(session(), slot);
    if (slot == session().shown())
        return {title, name, "Playing and being edited. Every knob belongs to this sequence. Right-click for more."};
    return {title, name,
            "Click to play it. If a sequence is running, it takes over when Launch says so. Right-click to delete it."};
}

} // namespace elasto::ui
