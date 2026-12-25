#include "Performance.hpp"

namespace elasto::ui {

// ------------------------------------------------------------------------------------------------------------ TouchPad

void TouchPad::draw(Canvas& canvas, const DrawState& state) {
    constexpr float kThumb = 9;
    const Theme& theme = canvas.theme();
    canvas.display(bounds);
    const Rect area = bounds.inset(kThumb + 3);
    const Point thumb{area.x + area.w * toNorm(p_padX, session().knob(p_padX)),
                      area.bottom() - area.h * toNorm(p_padY, session().knob(p_padY))};
    canvas.line({bounds.x + 6, thumb.y}, {bounds.right() - 6, thumb.y}, theme.grid, 1.5f);
    canvas.line({thumb.x, bounds.y + 6}, {thumb.x, bounds.bottom() - 6}, theme.grid, 1.5f);
    const Rect face{thumb.x - kThumb, thumb.y - kThumb, 2 * kThumb, 2 * kThumb};
    canvas.shadow(face, kThumb, state.hovered || state.pressed ? 1.8f : 1.2f);
    canvas.fillCircle(thumb, kThumb, theme.role(Role::Modulation));
}

void TouchPad::press(const Mouse& mouse) {
    session().beginEdit(p_padX);
    session().beginEdit(p_padY);
    move(mouse.at);
}

void TouchPad::move(Point at) {
    const Rect area = bounds.inset(12);
    session().edit(p_padX, fromNorm(p_padX, std::clamp((at.x - area.x) / area.w, 0.0f, 1.0f)));
    session().edit(p_padY, fromNorm(p_padY, std::clamp((area.bottom() - at.y) / area.h, 0.0f, 1.0f)));
}

void TouchPad::release() {
    for (int param : {p_padX, p_padY}) {
        session().edit(param, 0);
        session().endEdit(param);
    }
}

Tip TouchPad::tip(Point) const {
    return {"Pad", "", "Drag while you play to move the two targets below. It springs back when you let go."};
}

// ------------------------------------------------------------------------------------------------------------ Keyboard

namespace {
constexpr bool isBlack(int note) {
    const int n = note % 12;
    return n == 1 || n == 3 || n == 6 || n == 8 || n == 10;
}

/// Number of white keys below a note.
constexpr int whiteIndex(int note) {
    constexpr int below[12] = {0, 1, 1, 2, 2, 3, 4, 4, 5, 5, 6, 6};
    return note / 12 * 7 + below[note % 12];
}
} // namespace

int Keyboard::whiteKeys() const {
    return std::clamp(static_cast<int>(bounds.w / kMinKeyWidth) / 7 * 7, 14, 42);
}

int Keyboard::firstNote() const {
    return whiteKeys() >= 35 ? 24 : 36;
}

Rect Keyboard::keyArea(int note) const {
    const float width = bounds.w / static_cast<float>(whiteKeys());
    const float x = bounds.x + static_cast<float>(whiteIndex(note) - whiteIndex(firstNote())) * width;
    if (isBlack(note))
        return {x - width * 0.31f, bounds.y, width * 0.62f, bounds.h * 0.6f};
    return {x, bounds.y, width - 1.5f, bounds.h};
}

int Keyboard::noteAt(Point at) const {
    at.x = std::clamp(at.x, bounds.x, bounds.right() - 1);
    at.y = std::clamp(at.y, bounds.y, bounds.bottom() - 1);
    const int first = firstNote(), end = first + whiteKeys() / 7 * 12;
    int white = -1;
    for (int note = first; note < end; ++note) {
        Rect key = keyArea(note);
        key.w += isBlack(note) ? 0.0f : 1.5f; // no dead gap between white keys
        if (!key.contains(at))
            continue;
        if (isBlack(note))
            return note;
        white = note;
    }
    return white;
}

void Keyboard::play(int note) {
    if (note == playing_)
        return;
    playing_ = note;
    ui.shell.playNote(note);
}

void Keyboard::draw(Canvas& canvas, const DrawState&) {
    const Theme& theme = canvas.theme();
    const Rgb white = theme.isDark() ? Rgb(0xd9dce4) : Rgb(0xffffff),
              black = theme.isDark() ? Rgb(0x101218) : theme.text;
    const Rgb pressed = theme.role(Role::OscA);
    const int first = firstNote(), end = first + whiteKeys() / 7 * 12;
    canvas.shadow({bounds.x, bounds.y, bounds.w - 1.5f, bounds.h}, 4, 0.8f);
    for (int note = first; note < end; ++note) {
        if (isBlack(note))
            continue;
        const Rect key = keyArea(note);
        canvas.fill(key, 4, note == playing_ ? pressed : white);
        if (note % 12 == 0)
            canvas.text(key.centre().x, key.bottom() - 9, "C" + std::to_string(note / 12 - 1),
                        {Font::Regular, 11, Rgb(0x5a6072), Align::Centre});
    }
    for (int note = first; note < end; ++note)
        if (isBlack(note))
            canvas.fill(keyArea(note), 3, note == playing_ ? pressed : black);
}

} // namespace elasto::ui
