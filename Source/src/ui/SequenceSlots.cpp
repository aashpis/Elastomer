#include "SequenceSlots.hpp"
#include "Controls.hpp"

namespace elasto::ui {

Rgb sequenceColor(const Theme& theme, int color) {
    static constexpr Role kRoles[kSequenceColors] = {Role::OscA,   Role::OscB,    Role::Pitch,      Role::Volume,
                                                     Role::Filter, Role::Effects, Role::Modulation, Role::Locks};
    return theme.role(kRoles[static_cast<size_t>(std::clamp(color, 0, kSequenceColors - 1))]);
}

void openSequenceMenu(UiContext& context, const Rect& anchor) {
    enum Choice { Rename, Duplicate, Copy, Paste, Double, Clear, SoundToAll, SaveOne, SaveAll, FirstColor };

    Session& session = context.session;
    std::vector<MenuItem> items{{"Sequence " + std::to_string(session.shown() + 1), 0, true},
                                {"Rename...", Rename},
                                {"Duplicate", Duplicate},
                                {"Copy", Copy}};
    if (session.canPaste())
        items.push_back({"Paste over it", Paste});
    if (session.length() < kSteps)
        items.push_back({"Double the length", Double});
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

int SequenceSlots::rows() const {
    constexpr float kGapWidth = 4;
    return bounds.w >= kSequences * (kMinCell + kGapWidth) - kGapWidth ? 1 : 2;
}

Rect SequenceSlots::cell(int slot) const {
    const int columns = kSequences / rows();
    return bounds.row(slot / columns, rows(), 5).column(slot % columns, columns, 4);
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
    const std::string number = std::to_string(slot + 1);
    canvas.textIn(inner.takeLeft(number.size() > 1 ? 14.0f : 8.0f, 3), number, {Font::Bold, 13, ink});
    canvas.textIn(inner, sequence.name, {Font::Regular, 12, shown ? ink : theme.softText});

    if (shown && session().isRunning()) { // how far it has played
        const float played = static_cast<float>(std::max(0, Telemetry::read(session().telemetry()->step)) + 1) /
                             static_cast<float>(std::max(1, session().length()));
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
    if (session().bank()[slot].used)
        session().launch(slot);
    else
        session().addSequence(slot);
}

void SequenceSlots::secondaryClick(const Mouse& mouse) {
    const int slot = slotAt(mouse.at);
    if (slot < 0 || !session().bank()[slot].used)
        return;
    if (slot == session().shown())
        return openSequenceMenu(ui, cell(slot));
    ui.shell.openMenu(cell(slot), {{"Sequence " + std::to_string(slot + 1), 0, true}, {"Delete", 1}},
                      [this, slot](int) {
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
    if (slot == session().shown())
        return {title, sequence.name,
                "Playing and being edited. Every knob belongs to this sequence. Right-click for more."};
    return {title, sequence.name,
            "Click to play it. If a sequence is running, it takes over when Launch says so. Right-click to delete it."};
}

} // namespace elasto::ui
