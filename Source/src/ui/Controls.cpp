#include "Controls.hpp"
#include "core/Math.hpp"

namespace elasto::ui {
namespace {

constexpr float kKnobStart = 0.75f * kPi, kKnobSweep = 1.5f * kPi; ///< open at the bottom
constexpr float kKnobTravel = 180.0f;                              ///< pixels for the whole range
constexpr float kFineFactor = 0.1f;

} // namespace

void drawControlFace(Canvas& canvas, const Rect& r, const Widget::DrawState& state, float radius) {
    const Theme& theme = canvas.theme();
    canvas.shadow(r, radius, state.hovered ? 1.5f : 1.0f);
    canvas.fill(r, radius, state.hovered || state.pressed ? theme.controlHover : theme.control);
}

// -------------------------------------------------------------------------------------------------------- ParamControl

Tip ParamControl::tip(Point) const {
    const ParamInfo& info = session().info(param_);
    Tip tip{info.name, session().text(param_), info.help};
    tip.body += session().isLocked(param_) ? " This step has its own value; right-click to remove it."
                                           : std::string(kTypingHint) + " Right-click to reset.";
    return tip;
}

bool ParamControl::doubleClick(const Mouse&) {
    if (param_ == p_tempo && Telemetry::read(session().telemetry()->hostTempo)) {
        ui.shell.showMessage("Your DAW sets the tempo");
        return true;
    }
    const ParamInfo& info = session().info(param_);
    ValueQuestion question;
    question.title = isSlotParam(param_) ? session().fullName(param_) : info.name;
    question.current = session().text(param_);
    question.range = "Type a value " + session().describeRange(param_) + ".";
    if (info.unit == ParamUnit::Named) {
        question.range = "Choose or type one of these.";
        question.names.assign(info.choices, info.choices + namedCount(info));
    }
    // The sequence can change while the question is open. The value must not end up in another one.
    const int slot = session().shown(), step = session().selectedStep();
    const auto isStillThere = [this, slot, step] {
        return isGlobalParam(param_) || (session().shown() == slot && session().selectedStep() == step);
    };
    question.apply = [this, isStillThere](const std::string& text) -> std::string {
        const TypedValue typed = session().parse(param_, text);
        if (!typed.ok)
            return typed.problem;
        if (isStillThere())
            session().set(param_, typed.value);
        else
            ui.shell.showMessage("Another sequence plays now, so nothing was changed");
        return {};
    };
    question.reset = [this, isStillThere] {
        if (isStillThere())
            session().clearLockOrReset(param_);
    };
    ui.shell.askForValue(std::move(question));
    return true;
}

void askForWhole(UiContext& context, const std::string& name, int low, int high, int current,
                 std::function<void(int)> set) {
    ValueQuestion question;
    question.title = name;
    question.current = std::to_string(current);
    question.range = "Type a whole number from " + std::to_string(low) + " to " + std::to_string(high) + ".";
    question.apply = [low, high, set = std::move(set)](const std::string& text) -> std::string {
        const TypedValue typed = parseWhole(low, high, text);
        if (typed.ok)
            set(static_cast<int>(typed.value));
        return typed.problem;
    };
    context.shell.askForValue(std::move(question));
}

void ParamControl::beginDrag() {
    dragPosition_ = session().norm(param_);
    session().beginEdit(param_);
}

void ParamControl::dragBy(float distance, bool fine) {
    dragPosition_ = std::clamp(dragPosition_ + distance * (fine ? kFineFactor : 1.0f), 0.0f, 1.0f);
    session().edit(param_, fromNorm(param_, dragPosition_));
}

void ParamControl::endDrag() {
    session().endEdit(param_);
}

// ---------------------------------------------------------------------------------------------------------------- Knob

void Knob::draw(Canvas& canvas, const DrawState& state) {
    const Theme& theme = canvas.theme();
    const ParamInfo& info = session().info(param_);
    const Rgb color = accent(theme);
    const float labelHeight = 17;
    const float size = std::clamp(std::min(bounds.w - 6, bounds.h - labelHeight), 24.0f, 58.0f);
    const float block = size + labelHeight, top = bounds.y + std::max(0.0f, (bounds.h - block) / 2);
    const Point centre{bounds.centre().x, top + size / 2};
    const float ring = size / 2 - 2, face = ring - 4.5f;

    const float value = session().norm(param_), angle = kKnobStart + kKnobSweep * value;
    const float origin = info.kind == ParamKind::Bipolar ? kKnobStart + kKnobSweep / 2 : kKnobStart;
    canvas.arc(centre, ring, kKnobStart, kKnobStart + kKnobSweep, theme.line, 3);
    if (std::fabs(angle - origin) > 0.02f)
        canvas.arc(centre, ring, std::min(angle, origin), std::max(angle, origin), color, 3);

    drawControlFace(canvas, {centre.x - face, centre.y - face, 2 * face, 2 * face}, state, face);
    const Point direction{std::cos(angle), std::sin(angle)};
    canvas.line({centre.x + direction.x * face * 0.45f, centre.y + direction.y * face * 0.45f},
                {centre.x + direction.x * (face - 2.5f), centre.y + direction.y * (face - 2.5f)}, theme.text, 2.2f);

    if (info.canModulate() && session().isSounding()) { // where modulation has moved the value to
        const float live = session().liveNorm(param_), at = kKnobStart + kKnobSweep * live;
        if (std::fabs(live - value) > 0.004f)
            canvas.fillCircle({centre.x + std::cos(at) * ring, centre.y + std::sin(at) * ring}, 3, theme.text);
    }
    if (session().selectedStep() < 0 && session().hasLockAnywhere(param_))
        canvas.fillCircle({centre.x + ring, centre.y - ring + 2}, 3, theme.role(Role::Locks));

    const bool busy = state.hovered || state.pressed;
    canvas.textIn({bounds.x, top + size, bounds.w, labelHeight}, busy ? session().text(param_) : info.label,
                  {Font::Bold, 12.5f, busy ? theme.text : theme.softText, Align::Centre});
}

void Knob::drag(const Mouse& mouse) {
    dragBy((mouse.moved.x * 0.3f - mouse.moved.y) / kKnobTravel, mouse.fine);
}

bool Knob::scroll(const Mouse& mouse, float amount) {
    const ParamInfo& info = session().info(param_);
    if (info.unit == ParamUnit::Named) { // to the middle of the next name
        const int count = namedCount(info);
        const int next = std::clamp(namedIndex(info, session().norm(param_)) + (amount > 0 ? 1 : -1), 0, count - 1);
        const float middle = (static_cast<float>(next) + 0.5f) / static_cast<float>(count);
        session().set(param_, fromNorm(param_, middle));
        return true;
    }
    session().set(param_, session().value(param_) + amount * (info.max - info.min) / 64 * (mouse.fine ? 0.2f : 1.0f));
    return true;
}

// ------------------------------------------------------------------------------------------------------------ Selector

void Selector::draw(Canvas& canvas, const DrawState& state) {
    const Theme& theme = canvas.theme();
    drawControlFace(canvas, bounds, state);
    if (session().showsLock(param_))
        canvas.outline(bounds, 6, theme.role(Role::Locks), 2);
    const bool narrow = bounds.w < 60;
    Rect inner = bounds.inset(narrow ? 6 : 8, 0);
    canvas.icon(Canvas::Icon::Down, inner.takeRight(7, narrow ? 2 : 5).centre(), 7, theme.faintText);
    if (!prefix_.empty()) {
        const float width = canvas.textWidth(prefix_, Font::Regular, 12.5f);
        if (width + 26 < inner.w)
            canvas.textIn(inner.takeLeft(width, 5), prefix_, {Font::Regular, 12.5f, theme.softText});
    }
    canvas.textIn(inner, session().text(param_), {Font::Bold, 12.5f, theme.text});
}

std::vector<MenuItem> Selector::items() const {
    const auto current = static_cast<int>(session().value(param_));
    std::vector<MenuItem> list;
    if (!selectsTarget(param_)) {
        const ParamInfo& info = paramInfo(param_);
        for (int i = 0; i <= static_cast<int>(info.max); ++i)
            list.push_back({info.choices[i], i, false, i == current});
        return list;
    }

    struct Group {
        int firstParam;
        const char* title;
    };

    static constexpr Group kGroups[] = {{p_aPos, "Oscillators"}, {p_pitch, "Pitch"},   {p_atk, "Volume"},
                                        {p_base, "Filter"},      {p_drive, "Effects"}, {p_l1Spd, "LFOs"}};
    const ModTargets& targets = ModTargets::get();
    list.push_back({"None", 0, false, current == 0});
    const Group* group = std::begin(kGroups);
    for (int i = 1; i < targets.count(); ++i) {
        const int param = targets.paramOf(i);
        if (group != std::end(kGroups) && param >= group->firstParam)
            list.push_back({(group++)->title, 0, true, false});
        if (isSlotParam(param)) { // only what is loaded
            const EffectInfo& effect = effectInfo(session().rack()[slotOf(param)].type);
            if (!effect.uses(knobOf(param)))
                continue;
            if (knobOf(param) == 0)
                list.push_back({"Slot " + std::to_string(slotOf(param) + 1) + ": " + effect.name, 0, true, false});
            list.push_back({session().info(param).label, i, false, i == current});
            continue;
        }
        list.push_back({paramInfo(param).name, i, false, i == current});
    }
    return list;
}

Tip Selector::tip(Point) const {
    const ParamInfo& info = paramInfo(param_);
    return {info.name, session().text(param_), info.help};
}

void Selector::press(const Mouse&) {
    ui.shell.openMenu(bounds, items(), [this](int value) { session().set(param_, static_cast<float>(value)); });
}

bool Selector::scroll(const Mouse&, float amount) {
    if (selectsTarget(param_)) // far too many entries to scroll through by accident
        return false;
    session().set(param_, session().value(param_) + (amount > 0 ? -1.0f : 1.0f));
    return true;
}

// ------------------------------------------------------------------------------------------------------------ ValueBar

void ValueBar::draw(Canvas& canvas, const DrawState& state) {
    const Theme& theme = canvas.theme();
    drawControlFace(canvas, bounds, state);
    {
        const auto clip = canvas.clip({bounds.x, bounds.y, bounds.w * session().norm(param_), bounds.h});
        canvas.fill(bounds, 6, accent(theme), 0.24f);
    }
    std::string value = session().text(param_);
    const Telemetry* const telemetry = session().telemetry();
    if (param_ == p_tempo && telemetry != nullptr) { // the host's tempo wins, so that is what we show
        const float bpm = Telemetry::read(telemetry->bpm);
        if (bpm > 1)
            value = formatNumber(bpm, 0);
    }
    Rect inner = bounds.inset(8, 0);
    const float needed = canvas.textWidth(name_, Font::Regular, 12.5f) + canvas.textWidth(value, Font::Bold, 12.5f) + 6;
    if (needed <= inner.w) {
        canvas.textIn(inner, name_, {Font::Regular, 12.5f, theme.softText});
        canvas.textIn(inner, value, {Font::Bold, 12.5f, theme.text, Align::Right});
    } else {
        const bool busy = state.hovered || state.pressed;
        canvas.textIn(bounds.inset(3, 0), busy || name_.empty() ? value : name_,
                      {Font::Bold, 12.5f, theme.text, Align::Centre});
    }
}

bool ValueBar::scroll(const Mouse&, float amount) {
    const ParamInfo& info = paramInfo(param_);
    const float step = info.isStepped() ? (amount > 0 ? 1.0f : -1.0f) : amount * (info.max - info.min) / 64;
    session().set(param_, session().value(param_) + step);
    return true;
}

// ----------------------------------------------------------------------------------------------------------- NumberBar

void NumberBar::change(float value) {
    const int rounded = std::clamp(static_cast<int>(std::lround(value)), look_.low, look_.high);
    if (rounded != get_())
        set_(rounded);
}

void NumberBar::draw(Canvas& canvas, const DrawState& state) {
    const Theme& theme = canvas.theme();
    if (!look_.enabled()) {
        canvas.outline(bounds, 6, theme.line);
        canvas.textIn(bounds.inset(4, 0), look_.name, {Font::Regular, 12.5f, theme.faintText, Align::Centre});
        return;
    }
    drawControlFace(canvas, bounds, state);
    const int value = get_();
    const float filled = static_cast<float>(value - look_.low) / static_cast<float>(look_.high - look_.low);
    {
        const auto clip = canvas.clip({bounds.x, bounds.y, bounds.w * std::clamp(filled, 0.0f, 1.0f), bounds.h});
        canvas.fill(bounds, 6, theme.role(look_.role), look_.role == Role::Locks ? 0.35f : 0.24f);
    }
    const Rect inner = bounds.inset(8, 0);
    canvas.textIn(inner, look_.name, {Font::Regular, 12.5f, theme.softText});
    canvas.textIn(inner, look_.print ? look_.print(value) : std::to_string(value),
                  {Font::Bold, 12.5f, theme.text, Align::Right});
}

void NumberBar::press(const Mouse&) {
    if (look_.enabled())
        dragValue_ = static_cast<float>(get_());
    else
        ui.shell.showMessage(look_.hint);
}

void NumberBar::drag(const Mouse& mouse) {
    if (!look_.enabled())
        return;
    const auto low = static_cast<float>(look_.low), high = static_cast<float>(look_.high);
    dragValue_ += (mouse.moved.x - mouse.moved.y) / 140 * (high - low) * (mouse.fine ? kFineFactor : 1.0f);
    dragValue_ = std::clamp(dragValue_, low, high);
    change(dragValue_);
}

bool NumberBar::doubleClick(const Mouse&) {
    if (!look_.enabled())
        return false;
    askForWhole(ui, look_.name, look_.low, look_.high, get_(), [this](int value) {
        if (look_.enabled()) // the step or block may be gone by now
            change(static_cast<float>(value));
    });
    return true;
}

bool NumberBar::scroll(const Mouse&, float amount) {
    if (!look_.enabled())
        return false;
    change(static_cast<float>(get_() + (amount > 0 ? 1 : -1)));
    return true;
}

// -------------------------------------------------------------------------------------------------------------- Button

void Button::draw(Canvas& canvas, const DrawState& state) {
    const Theme& theme = canvas.theme();
    const bool enabled = isEnabled(), on = enabled && (look_.primary || (look_.active && look_.active()));
    Rgb ink = theme.text;
    if (!enabled) {
        canvas.outline(bounds, 6, theme.line);
        ink = theme.faintText;
    } else if (on) {
        const Rgb face = theme.role(look_.role);
        canvas.shadow(bounds, 6, state.hovered ? 1.5f : 1.0f);
        canvas.fill(bounds, 6, state.hovered ? face.mixed(Rgb(0xffffff), 0.12f) : face);
        ink = readableOn(face);
    } else {
        drawControlFace(canvas, bounds, state);
    }
    if (look_.opensMenu) {
        Rect inner = bounds.inset(8, 0);
        canvas.icon(Canvas::Icon::Down, inner.takeRight(7, 5).centre(), 7, theme.faintText);
        canvas.textIn(inner, look_.liveText ? look_.liveText() : look_.text, {Font::Bold, 13, ink});
    } else if (look_.icon)
        canvas.icon(look_.liveIcon ? look_.liveIcon() : *look_.icon, bounds.centre(), 13, ink);
    else
        canvas.textIn(bounds.inset(5, 0), look_.liveText ? look_.liveText() : look_.text,
                      {Font::Bold, 13, ink, Align::Centre});
}

void Button::press(const Mouse&) {
    if (isEnabled())
        action_();
}

} // namespace elasto::ui
