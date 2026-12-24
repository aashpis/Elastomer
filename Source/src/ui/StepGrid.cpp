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
    return step < session().length() ? 1.0f : 0.35f;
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
        if (hit.step >= session().length()) { // nobody adds a step in order not to hear it
            const int length = (hit.step / kPageSteps + 1) * kPageSteps;
            session().set(p_seqL, static_cast<float>(length));
            ui.shell.showMessage("Length is now " + std::to_string(length) + " steps");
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
                "Drag up or down to change the note, in semitones from the key you hold. Right-click for zero."};
    case Part::Trigger:
        return {name, "", "Click to add or remove a note. Right-click to slide into it. Scroll to add rolls."};
    case Part::Lock:
        break;
    }
    return {name + " locks", "",
            "Click, then turn any knob: the value applies to this step only. The number counts its locks. Right-click "
            "clears them."};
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
        const bool open = page == grid_.page(), reached = page * kPageSteps < session().length();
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

Tip PageButtons::tip(Point at) const {
    const int page = pageAt(at);
    if (page < 0)
        return {};
    return {
        "Steps " + std::to_string(page * kPageSteps + 1) + " to " + std::to_string((page + 1) * kPageSteps), "",
        "Shows these steps. Length sets how many of the 64 play. Adding a step here makes the sequence long enough."};
}

// ------------------------------------------------------------------------------------------------------------- StepBar

const StepBar::Info& StepBar::info() const {
    static constexpr Info infos[] = {
        {"Note", -24, 24, "Semitones above or below the key you hold."},
        {"Velocity", 1, 127, "How hard this step is played."},
        {"Gate", 1, 100, "How long the note lasts, in percent of the step. 100 ties it to the next step."},
        {"Rolls", 1, kMaxRolls, "How many times the note repeats within the step."},
    };
    return infos[static_cast<size_t>(field_)];
}

int& StepBar::fieldOf(Step& step) const {
    switch (field_) {
    case Field::Note:
        return step.note;
    case Field::Velocity:
        return step.velocity;
    case Field::Gate:
        return step.gate;
    case Field::Rolls:
        break;
    }
    return step.rolls;
}

int StepBar::current() const {
    Step copy = session().pattern()[session().selectedStep()];
    return fieldOf(copy);
}

void StepBar::change(float value) {
    const int step = session().selectedStep(),
              rounded = std::clamp(static_cast<int>(std::lround(value)), info().low, info().high);
    if (step >= 0 && rounded != current())
        fieldOf(session().editStep(step)) = rounded;
}

void StepBar::draw(Canvas& canvas, const DrawState& state) {
    const Theme& theme = canvas.theme();
    if (session().selectedStep() < 0) {
        canvas.outline(bounds, 6, theme.line);
        canvas.textIn(bounds.inset(4, 0), info().name, {Font::Regular, 12.5f, theme.faintText, Align::Centre});
        return;
    }
    drawControlFace(canvas, bounds, state);
    const float filled = static_cast<float>(current() - info().low) / static_cast<float>(info().high - info().low);
    {
        const auto clip = canvas.clip({bounds.x, bounds.y, bounds.w * std::clamp(filled, 0.0f, 1.0f), bounds.h});
        canvas.fill(bounds, 6, theme.role(Role::Locks), 0.35f);
    }
    const Rect inner = bounds.inset(8, 0);
    canvas.textIn(inner, info().name, {Font::Regular, 12.5f, theme.softText});
    canvas.textIn(inner, std::to_string(current()), {Font::Bold, 12.5f, theme.text, Align::Right});
}

void StepBar::press(const Mouse&) {
    if (session().selectedStep() < 0)
        ui.shell.showMessage("Pick a step first: click one of the small tabs under the grid");
    else
        dragValue_ = static_cast<float>(current());
}

void StepBar::drag(const Mouse& mouse) {
    if (session().selectedStep() < 0)
        return;
    const auto range = static_cast<float>(info().high - info().low);
    dragValue_ += (mouse.moved.x - mouse.moved.y) / 140 * range * (mouse.fine ? 0.1f : 1.0f);
    dragValue_ = std::clamp(dragValue_, static_cast<float>(info().low), static_cast<float>(info().high));
    change(dragValue_);
}

bool StepBar::scroll(const Mouse&, float amount) {
    if (session().selectedStep() < 0)
        return false;
    change(static_cast<float>(current() + (amount > 0 ? 1 : -1)));
    return true;
}

Tip StepBar::tip(Point) const {
    return {info().name, "", info().help};
}

} // namespace elasto::ui
