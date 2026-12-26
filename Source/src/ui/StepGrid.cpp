#include "StepGrid.hpp"
#include "Controls.hpp"
#include <cmath>

namespace elasto::ui {
namespace {
constexpr float kGap = 3, kTriggerHeight = 26, kLockHeight = 20;
} // namespace

// ------------------------------------------------------------------------------------------------------------ StepGrid

Rect StepGrid::cell(int step, Part part) const {
    Rect column = bounds.column(step - first(), kPageSteps, kGap);
    const Rect lock = column.takeBottom(kLockHeight, kGap), trigger = column.takeBottom(kTriggerHeight, kGap);
    return part == Part::Lock ? lock : part == Part::Trigger ? trigger : column;
}

StepGrid::Hit StepGrid::hitAt(Point at) const {
    for (int step = first(); step < first() + kPageSteps; ++step)
        for (Part part : {Part::Note, Part::Trigger, Part::Lock})
            if (cell(step, part).contains(at))
                return {step, part};
    return {};
}

bool StepGrid::isPlaying(int step) const {
    const Telemetry* const t = session().telemetry();
    return t != nullptr && Telemetry::read(t->step) == step;
}

float StepGrid::opacity(int step) const {
    return session().stepOrder().plays(step) ? 1.0f : 0.35f;
}

void StepGrid::draw(Canvas& canvas, const DrawState& state) {
    const Hit over = state.hovered ? hitAt(hover_) : Hit{grabbed_, Part::Note};
    for (int step = first(); step < first() + kPageSteps; ++step) {
        drawNote(canvas, step, over.step == step && over.part == Part::Note);
        drawTrigger(canvas, step, over.step == step && over.part == Part::Trigger);
        drawLock(canvas, step, over.step == step && over.part == Part::Lock);
    }
}

void StepGrid::drawNote(Canvas& canvas, int index, bool hovered) const {
    const Theme& theme = canvas.theme();
    const Step& step = session().pattern()[index];
    const Rect r = cell(index, Part::Note);
    const float alpha = opacity(index), middle = r.centre().y;
    canvas.fill(r, 5, isPlaying(index) ? theme.display.mixed(theme.role(Role::Modulation), 0.28f) : theme.display,
                alpha);
    if (!step.trigger) {
        canvas.line({r.x + 6, middle}, {r.right() - 6, middle}, theme.grid, 1.5f, alpha);
        return;
    }
    const float offset = std::clamp(static_cast<float>(step.note) / kShownNoteRange, -1.0f, 1.0f) * (r.h / 2 - 5);
    const Rect bar{r.x + 4, std::min(middle, middle - offset) - 2, r.w - 8, std::fabs(offset) + 4};
    canvas.fill(bar, 2, theme.role(step.slide ? Role::OscB : Role::Modulation), alpha);
    if (hovered) {
        const std::string label = (step.note > 0 ? "+" : "") + std::to_string(step.note);
        canvas.text(r.centre().x, step.note > 0 ? r.bottom() - 9 : r.y + 9, label,
                    {Font::Bold, 12, theme.text, Align::Centre});
    }
}

void StepGrid::drawTrigger(Canvas& canvas, int index, bool hovered) const {
    const Theme& theme = canvas.theme();
    const Step& step = session().pattern()[index];
    const Rect r = cell(index, Part::Trigger);
    const float alpha = opacity(index);
    const Rgb accent = theme.role(step.slide ? Role::OscB : Role::Modulation);
    const Rgb idle = index % 4 == 0 ? theme.control.mixed(theme.text, 0.10f) : theme.control; // marks the beats
    canvas.shadow(r, 6, alpha * (hovered ? 1.5f : 1.0f));
    canvas.fill(r, 6, step.trigger ? accent : hovered ? theme.controlHover : idle, alpha);
    if (step.trigger && step.rolls > 1) {
        const Rgb ink = readableOn(accent);
        for (int i = 0; i < step.rolls; ++i) {
            const float x = r.centre().x + (static_cast<float>(i) - static_cast<float>(step.rolls - 1) / 2) * 3.8f;
            canvas.fillCircle({x, r.centre().y}, 1.4f, ink, alpha);
        }
    }
    if (isPlaying(index))
        canvas.outline(r.inset(-1.5f), 7.5f, theme.text, 2);
}

void StepGrid::drawLock(Canvas& canvas, int index, bool hovered) const {
    const Theme& theme = canvas.theme();
    const int count = session().pattern()[index].locks.count();
    const Rect r = cell(index, Part::Lock);
    const float alpha = opacity(index);
    const Rgb accent = theme.role(Role::Locks);
    const bool selected = session().selectedStep() == index;
    canvas.shadow(r, 5, alpha * (hovered ? 1.4f : 0.8f));
    canvas.fill(r, 5, count > 0 || selected ? accent : hovered ? theme.controlHover : theme.control, alpha);
    if (selected)
        canvas.outline(r.inset(-1.5f), 6.5f, theme.text, 2);
    if (count > 0)
        canvas.textIn(r, std::to_string(count), {Font::Bold, 12, readableOn(accent), Align::Centre, alpha});
    else // a small closed ring stands for "no locks yet"
        canvas.outline({r.centre().x - 3.5f, r.centre().y - 3.5f, 7, 7}, 3.5f,
                       selected ? readableOn(accent) : theme.faintText, 1.5f, alpha);
}

void StepGrid::press(const Mouse& mouse) {
    const Hit hit = hitAt(mouse.at);
    if (hit.step < 0)
        return;
    switch (hit.part) {
    case Part::Lock:
        session().selectStep(session().selectedStep() == hit.step ? -1 : hit.step);
        break;
    case Part::Note:
        grabbed_ = hit.step;
        dragNote_ = static_cast<float>(session().pattern()[hit.step].note);
        if (!session().pattern()[hit.step].trigger)
            session().editStep(hit.step).trigger = true;
        break;
    case Part::Trigger: {
        Step& step = session().editStep(hit.step);
        step.trigger = !step.trigger;
        if (!step.trigger)
            break;
        if (session().knob(p_seqM) < 0.5f) {
            session().turnSequencerOn();
            ui.shell.showMessage("Sequencer on. Hold a key to hear it");
        }
        if (session().stepOrder().plays(hit.step))
            break;
        const int page = hit.step / kPageSteps; // nobody adds a step in order not to hear it
        if (page > 0 && !session().stepOrder().reaches(page)) {
            session().setSection(page, true);
            ui.shell.showMessage("Section " + std::to_string(page + 1) + " is on now");
        } else {
            session().set(p_seqL, static_cast<float>((page + 1) * kPageSteps));
            ui.shell.showMessage("Length is now " + std::to_string(session().length()) + " steps");
        }
        break;
    }
    }
}

void StepGrid::drag(const Mouse& mouse) {
    if (grabbed_ < 0)
        return;
    dragNote_ = std::clamp(dragNote_ - mouse.moved.y * (mouse.fine ? 0.1f : 0.45f), -float(kShownNoteRange),
                           float(kShownNoteRange));
    const auto note = static_cast<int>(std::lround(dragNote_));
    if (note != session().pattern()[grabbed_].note)
        session().editStep(grabbed_).note = note;
}

bool StepGrid::doubleClick(const Mouse& mouse) {
    const Hit hit = hitAt(mouse.at);
    if (hit.step < 0 || hit.part != Part::Note)
        return false;
    const int slot = session().shown();
    askForWhole(ui, "Note of step " + std::to_string(hit.step + 1), -kShownNoteRange, kShownNoteRange,
                session().pattern()[hit.step].note, [this, slot, step = hit.step](int note) {
                    if (session().shown() == slot)
                        session().editStep(step).note = note;
                });
    return true;
}

void StepGrid::secondaryClick(const Mouse& mouse) {
    const Hit hit = hitAt(mouse.at);
    if (hit.step < 0)
        return;
    Step& step = session().editStep(hit.step);
    if (hit.part == Part::Lock)
        step.locks.clear();
    else if (hit.part == Part::Trigger)
        step.slide = !step.slide;
    else
        step.note = 0;
}

bool StepGrid::scroll(const Mouse& mouse, float amount) {
    const Hit hit = hitAt(mouse.at);
    if (hit.step < 0 || hit.part != Part::Trigger)
        return false;
    Step& step = session().editStep(hit.step);
    step.rolls = std::clamp(step.rolls + (amount > 0 ? 1 : -1), 1, kMaxRolls);
    return true;
}

Tip StepGrid::tip(Point at) const {
    const Hit hit = hitAt(at);
    if (hit.step < 0)
        return {};
    const std::string name = "Step " + std::to_string(hit.step + 1);
    switch (hit.part) {
    case Part::Note:
        return {name + " note", "",
                "Drag up or down to change the note, in semitones from the key you hold. Double-click to type it, "
                "right-click "
                "for zero."};
    case Part::Trigger:
        return {name, "", "Click to add or remove a note. Right-click to slide into it. Scroll to add rolls."};
    case Part::Lock:
        break;
    }
    return {name + " locks", "",
            "Click, then turn any knob: the value applies to this step only. The number counts its locks. Right-click "
            "clears them."};
}

// ---------------------------------------------------------------------------------------------------------- SectionBar

Rect SectionBar::switchOf(int page) const {
    constexpr float kWidth = 26, kHeight = 14;
    const Rect r = cell(page);
    return {r.right() - kWidth - 7, r.centre().y - kHeight / 2, kWidth, kHeight};
}

int SectionBar::pageAt(Point at) const {
    for (int page = 0; page < kPages; ++page)
        if (cell(page).contains(at))
            return page;
    return -1;
}

void SectionBar::toggle(UiContext& context, int page) {
    if (page <= 0)
        return context.shell.showMessage("Section 1 always plays");
    const bool on = !context.session.stepOrder().reaches(page);
    context.session.setSection(page, on);
    context.shell.showMessage("Section " + std::to_string(page + 1) +
                              (on ? " plays now" : " is skipped now. Its steps stay") + ". " +
                              std::to_string(context.session.stepOrder().count()) + " steps in all");
}

void SectionBar::draw(Canvas& canvas, const DrawState& state) {
    const Theme& theme = canvas.theme();
    const Rgb accent = theme.role(Role::Modulation);
    const StepOrder order = session().stepOrder();
    const int step = session().isRunning() ? Telemetry::read(session().telemetry()->step) : -1;
    for (int page = 0; page < kPages; ++page) {
        const Rect r = cell(page);
        const bool on = order.reaches(page);
        DrawState own;
        own.hovered = state.hovered && r.contains(hover_);
        drawControlFace(canvas, r, own);
        if (page == grid_.page())
            canvas.outline(r.inset(0.75f), 5.5f, accent, 1.5f);
        if (step >= 0 && step / kPageSteps == page)
            canvas.fill({r.x + 5, r.bottom() - 3.5f, r.w - 10, 2}, 1, accent);
        Rect inner = r.inset(8, 0);
        if (page > 0) {
            const Rect pill = switchOf(page);
            const float knob = pill.h - 4;
            canvas.fill(pill, pill.h / 2, on ? accent : theme.line);
            canvas.fillCircle({on ? pill.right() - pill.h / 2 : pill.x + pill.h / 2, pill.centre().y}, knob / 2,
                              on ? readableOn(accent) : theme.control);
            inner.w = pill.x - inner.x - 4;
        }
        const std::string steps =
            std::to_string(page * kPageSteps + 1) + " to " + std::to_string((page + 1) * kPageSteps);
        const std::string title = "Steps " + steps;
        const bool fits = canvas.textWidth(title, Font::Bold, 12.5f) <= inner.w;
        canvas.textIn(inner, fits ? title : steps, {Font::Bold, 12.5f, on ? theme.text : theme.faintText});
    }
}

void SectionBar::press(const Mouse& mouse) {
    const int page = pageAt(mouse.at);
    if (page < 0)
        return;
    if (page > 0 && mouse.at.x >= switchOf(page).x - 5)
        return toggle(ui, page);
    grid_.openPage(page);
}

Tip SectionBar::tip(Point at) const {
    const int page = pageAt(at);
    if (page < 0)
        return {};
    const std::string title = "Section " + std::to_string(page + 1);
    if (page == 0)
        return {title, "", "Shows the first sixteen steps. They always play."};
    return {title, session().stepOrder().reaches(page) ? "On" : "Off",
            "Click to see these steps. The switch decides whether they play. Turned off, they are skipped but kept."};
}

// --------------------------------------------------------------------------------------------------------- PageButtons

int PageButtons::pageAt(Point at) const {
    for (int page = 0; page < kPages; ++page)
        if (bounds.column(page, kPages, 3).contains(at))
            return page;
    return -1;
}

void PageButtons::draw(Canvas& canvas, const DrawState& state) {
    const Theme& theme = canvas.theme();
    const int playing = session().isRunning() ? Telemetry::read(session().telemetry()->step) / kPageSteps : -1;
    for (int page = 0; page < kPages; ++page) {
        const Rect r = bounds.column(page, kPages, 3);
        const bool open = page == grid_.page(), reached = session().stepOrder().reaches(page);
        const Rgb accent = theme.role(Role::Modulation);
        DrawState own;
        own.hovered = state.hovered && r.contains(hover_);
        if (open)
            canvas.fill(r, 6, accent);
        else
            drawControlFace(canvas, r, own);
        canvas.textIn(r, std::to_string(page + 1),
                      {Font::Bold, 12.5f,
                       open      ? readableOn(accent)
                       : reached ? theme.text
                                 : theme.faintText,
                       Align::Centre});
        if (page == playing)
            canvas.fill({r.x + 4, r.bottom() - 3.5f, r.w - 8, 2}, 1, open ? readableOn(accent) : accent);
    }
}

void PageButtons::press(const Mouse& mouse) {
    const int page = pageAt(mouse.at);
    if (page >= 0)
        grid_.openPage(page);
}

void PageButtons::secondaryClick(const Mouse& mouse) {
    const int page = pageAt(mouse.at);
    if (page >= 0)
        SectionBar::toggle(ui, page);
}

Tip PageButtons::tip(Point at) const {
    const int page = pageAt(at);
    if (page < 0)
        return {};
    return {"Steps " + std::to_string(page * kPageSteps + 1) + " to " + std::to_string((page + 1) * kPageSteps), "",
            "Shows these steps. Right-click to turn the section on or off. Adding a step here turns it on."};
}

} // namespace elasto::ui
