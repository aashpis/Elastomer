#include "WaveView.hpp"
#include "core/Math.hpp"
#include "dsp/Oscillator.hpp"

namespace elasto::ui {
namespace {

struct ToolInfo {
    const char* name;
    const char* help;
};

constexpr ToolInfo kToolInfos[] = {
    {"Sine", "Replaces this wave with a plain sine."},
    {"Smooth", "Rounds off edges and takes away some of the highs."},
    {"Morph", "Fills every wave between the first and the last with a gradual blend of the two."},
    {"Frames", "Doubles the number of waves in the table, up to 32. After that it goes back to only this one."},
};

} // namespace

WaveView::WaveView(UiContext& context, int oscillator)
    : Widget(context), oscillator_(oscillator), role_(oscillator == 0 ? Role::OscA : Role::OscB) {}

void WaveView::setMode(Mode mode) {
    if (mode != Mode::View) {
        if (session().makeEditable(oscillator_))
            ui.shell.showMessage(oscillator_ == 0 ? "Copied to User 1, ready to edit"
                                                  : "Copied to User 2, ready to edit");
        const int last = session().userTable(oscillator_).frames() - 1;
        frame_ = static_cast<int>(std::lround(session().norm(positionParam()) * static_cast<float>(last)));
    }
    mode_ = mode;
}

int WaveView::frame() const {
    return std::min(frame_, session().userTable(oscillator_).frames() - 1);
}

// ------------------------------------------------------------------------------------------------------------ geometry

Rect WaveView::canvasArea() const {
    Rect r = bounds.inset(10, 8);
    r.takeBottom(20, 6);
    return r;
}

Rect WaveView::frameStrip() const {
    Rect r = bounds.inset(10, 8);
    Rect footer = r.takeBottom(20);
    footer.takeRight(footer.w * 0.5f, 8);
    return footer;
}

Rect WaveView::toolArea(int index) const {
    Rect r = bounds.inset(10, 8);
    Rect footer = r.takeBottom(20);
    return footer.takeRight(footer.w * 0.5f).column(index, kTools, 4);
}

// ------------------------------------------------------------------------------------------------------------- drawing

void WaveView::draw(Canvas& canvas, const DrawState&) {
    // The table can be changed elsewhere, for example by loading a preset; editing then has nothing to work on.
    if (mode_ != Mode::View &&
        static_cast<int>(session().value(param(p_aWave, p_bWave))) != kFactoryTables + oscillator_)
        mode_ = Mode::View;

    canvas.display(bounds);
    switch (mode_) {
    case Mode::View:
        drawStack(canvas);
        return;
    case Mode::Draw:
        drawWaveEditor(canvas);
        break;
    case Mode::Harmonics:
        drawHarmonicsEditor(canvas);
        break;
    }
    drawEditorFooter(canvas, hover_);
}

void WaveView::refreshStack(int table) {
    const unsigned revision = session().tableRevision(table);
    if (table == stackTable_ && revision == stackRevision_)
        return;
    stackTable_ = table;
    stackRevision_ = revision;
    constexpr int kLevel = 3, kStride = Wavetable::sizeAt(kLevel) / kStackPoints;
    for (int w = 0; w < kStackedWaves; ++w) {
        const float* const wave = session().table(table).frame(kLevel, w * (kFrames - 1) / (kStackedWaves - 1));
        for (int i = 0; i < kStackPoints; ++i)
            stack_[static_cast<size_t>(w)][static_cast<size_t>(i)] = wave[i * kStride];
    }
}

void WaveView::drawStack(Canvas& canvas) {
    const Theme& theme = canvas.theme();
    const Rgb color = theme.role(role_);
    const Session& s = session();
    const int table = s.liveChoice(param(p_aWave, p_bWave));
    refreshStack(table);

    // Waves recede to the upper right, like a stack of cards.
    const Rect area = bounds.inset(14, 10);
    const float shiftX = area.w * 0.24f, shiftY = area.h * 0.42f;
    const float width = area.w - shiftX, height = area.h - shiftY;
    const auto placed = [&](float position) {
        return Rect{area.x + position * shiftX, area.y + (1 - position) * shiftY, width, height};
    };
    for (int w = kStackedWaves - 1; w >= 0; --w)
        canvas.curve(stack_[static_cast<size_t>(w)].data(), kStackPoints,
                     placed(static_cast<float>(w) / (kStackedWaves - 1)), color, 1, 0, 0.26f);

    // The wave you hear, including warp and bit reduction, drawn by the oscillator itself.
    const float position = s.liveNorm(positionParam());
    OscillatorSetup setup;
    setup.table = &s.table(table);
    setup.warp = static_cast<Warp>(s.liveChoice(param(p_aMode, p_bMode)));
    setup.digital = s.liveChoice(p_digi) == 1;
    setup.bits = s.liveNorm(param(p_aBits, p_bBits));
    setup.highestWarp = s.liveNorm(param(p_aWarp, p_bWarp));
    std::array<float, 200> wave;
    previewWave(setup, position, setup.highestWarp, s.table(s.liveChoice(param(p_bWave, p_aWave))),
                s.liveNorm(param(p_bPos, p_aPos)), wave.data(), static_cast<int>(wave.size()));
    canvas.curve(wave.data(), static_cast<int>(wave.size()), placed(position), color, 3, 0.12f);

    const float mix = s.norm(p_mix);
    if (mix == (oscillator_ == 0 ? 1.0f : 0.0f)) {
        const char* const note =
            oscillator_ == 0 ? "Silent: turn Mix left to hear A" : "Silent: turn Mix right to hear B";
        const float width = canvas.textWidth(note, Font::Regular, 12.5f);
        canvas.fill({area.x - 5, area.y - 5, width + 10, 18}, 4, theme.display); // keeps the text clear of the graph
        canvas.text(area.x, area.y + 4, note, {Font::Regular, 12.5f, theme.softText});
    }
}

void WaveView::drawWaveEditor(Canvas& canvas) {
    const Theme& theme = canvas.theme();
    const Rect area = canvasArea();
    for (int i = 0; i <= 8; ++i) {
        const float x = area.x + area.w * static_cast<float>(i) / 8;
        canvas.line({x, area.y}, {x, area.bottom()}, theme.grid);
    }
    canvas.line({area.x, area.centre().y}, {area.right(), area.centre().y}, theme.grid);
    std::array<float, 200> wave;
    const float* const samples = session().userTable(oscillator_).frame(frame());
    for (size_t i = 0; i < wave.size(); ++i)
        wave[i] = samples[i * (kUserFrameSize - 1) / (wave.size() - 1)];
    canvas.curve(wave.data(), static_cast<int>(wave.size()), area, theme.role(role_), 3, 0.12f);
}

void WaveView::drawHarmonicsEditor(Canvas& canvas) {
    const Theme& theme = canvas.theme();
    const Rect area = canvasArea();
    const HarmonicLevels levels =
        grab_ == Grab::Paint ? strokeLevels_ : session().userTable(oscillator_).harmonics(frame());
    for (int i = 0; i < kEditHarmonics; ++i) {
        const Rect slot = area.column(i, kEditHarmonics, 2);
        const float height =
            std::sqrt(levels[static_cast<size_t>(i)]) * slot.h; // the root makes weak harmonics visible
        canvas.fill(slot, 2, theme.grid, 0.6f);
        canvas.fill({slot.x, slot.bottom() - height, slot.w, height}, 2, theme.role(role_));
    }
}

void WaveView::drawEditorFooter(Canvas& canvas, Point mouse) {
    const Theme& theme = canvas.theme();
    const int count = session().userTable(oscillator_).frames();
    const Rect strip = frameStrip();
    for (int i = 0; i < count; ++i)
        canvas.fill(strip.column(i, count, count > 16 ? 1.0f : 2.0f), 3, i == frame() ? theme.role(role_) : theme.line);
    for (int i = 0; i < kTools; ++i) {
        const Rect r = toolArea(i);
        const bool over = r.contains(mouse);
        canvas.shadow(r, 5, over ? 1.4f : 0.9f);
        canvas.fill(r, 5, over ? theme.controlHover : theme.control);
        const std::string name = static_cast<Tool>(i) == Tool::Frames
                                     ? std::to_string(count) + (count == 1 ? " wave" : " waves")
                                     : kToolInfos[i].name;
        canvas.textIn(r.inset(3, 0), name, {Font::Bold, 11.5f, theme.text, Align::Centre});
    }
}

// ------------------------------------------------------------------------------------------------------------- editing

void WaveView::useTool(Tool tool) {
    const int current = frame();
    bool done = true;
    session().editTable(oscillator_, [&](UserTable& t) {
        switch (tool) {
        case Tool::Sine:
            t.setSine(current);
            break;
        case Tool::Smooth:
            t.smooth(current);
            break;
        case Tool::Morph:
            done = t.morphEnds();
            break;
        case Tool::Frames:
            t.cycleFrameCount(current);
            break;
        case Tool::Count:
            break;
        }
    });
    if (!done)
        ui.shell.showMessage("Morph needs 3 waves or more. Click the wave count to add some");
}

void WaveView::selectFrame(int index) {
    frame_ = index;
    const int last = session().userTable(oscillator_).frames() - 1;
    session().set(positionParam(),
                  last > 0 ? fromNorm(positionParam(), static_cast<float>(index) / static_cast<float>(last)) : 0.0f);
}

void WaveView::paint(Point at, bool first) {
    const Rect area = canvasArea();
    const Point place{std::clamp((at.x - area.x) / area.w, 0.0f, 0.9999f),
                      std::clamp((at.y - area.y) / area.h, 0.0f, 1.0f)};
    if (mode_ == Mode::Harmonics)
        paintHarmonics(place, first);
    else
        paintWave(place, first);
}

/// Strokes are connected, so that fast movements leave no gaps. `at` is 0..1 in both directions, from the top left.
void WaveView::paintWave(Point at, bool first) {
    const Point now{at.x * kUserFrameSize, 1 - 2 * at.y};
    const Point from = first ? now : lastPaint_;
    lastPaint_ = now;
    session().editTable(oscillator_, [&](UserTable& t) {
        float* const wave = t.frame(frame());
        const auto low = static_cast<int>(std::min(from.x, now.x)), high = static_cast<int>(std::max(from.x, now.x));
        for (int i = low; i <= high; ++i) {
            const float along =
                now.x != from.x ? std::clamp((static_cast<float>(i) - from.x) / (now.x - from.x), 0.0f, 1.0f) : 1.0f;
            wave[i] = lerp(from.y, now.y, along);
        }
    });
}

/// The levels stay relative to the wave before the stroke. Otherwise lowering the strongest bar would move the scale.
void WaveView::paintHarmonics(Point at, bool first) {
    const UserTable& table = session().userTable(oscillator_);
    if (first) {
        std::copy_n(table.frame(frame()), kUserFrameSize, strokeSource_.begin());
        strokeLevels_ = table.harmonics(frame());
    }
    const Point now{at.x * kEditHarmonics, (1 - at.y) * (1 - at.y)}; // squared, as the bars are drawn with a root
    const Point from = first ? now : lastPaint_;
    lastPaint_ = now;
    const auto low = static_cast<int>(std::min(from.x, now.x)), high = static_cast<int>(std::max(from.x, now.x));
    for (int bar = low; bar <= high; ++bar)
        strokeLevels_[static_cast<size_t>(bar)] = now.y;
    session().editTable(oscillator_, [&](UserTable& t) { t.setHarmonics(frame(), strokeSource_, strokeLevels_); });
}

// --------------------------------------------------------------------------------------------------------------- mouse

void WaveView::press(const Mouse& mouse) {
    hover_ = mouse.at;
    grab_ = Grab::None;
    if (mode_ == Mode::View) {
        grab_ = Grab::Position;
        dragPosition_ = session().norm(positionParam());
        session().beginEdit(positionParam());
        return;
    }
    for (int i = 0; i < kTools; ++i)
        if (toolArea(i).contains(mouse.at))
            return useTool(static_cast<Tool>(i));
    const Rect strip = frameStrip();
    if (strip.contains(mouse.at)) {
        const int count = session().userTable(oscillator_).frames();
        selectFrame(
            std::min(static_cast<int>((mouse.at.x - strip.x) / strip.w * static_cast<float>(count)), count - 1));
    } else if (canvasArea().contains(mouse.at)) {
        grab_ = Grab::Paint;
        paint(mouse.at, true);
    }
}

void WaveView::drag(const Mouse& mouse) {
    hover_ = mouse.at;
    if (grab_ == Grab::Position) {
        dragPosition_ = std::clamp(dragPosition_ + mouse.moved.x / bounds.w * (mouse.fine ? 0.1f : 1.0f), 0.0f, 1.0f);
        session().edit(positionParam(), fromNorm(positionParam(), dragPosition_));
    } else if (grab_ == Grab::Paint) {
        paint(mouse.at, false);
    }
}

void WaveView::release() {
    if (grab_ == Grab::Position)
        session().endEdit(positionParam());
    grab_ = Grab::None;
}

bool WaveView::scroll(const Mouse&, float amount) {
    session().set(positionParam(), session().value(positionParam()) + amount * 4);
    return true;
}

Tip WaveView::tip(Point at) const {
    if (mode_ == Mode::View)
        return {"Wavetable", "", "The bold line is the wave you hear. Drag sideways to move through the table."};
    for (int i = 0; i < kTools; ++i)
        if (toolArea(i).contains(at))
            return {kToolInfos[i].name, "", kToolInfos[i].help};
    if (frameStrip().contains(at))
        return {"Waves", "", "Pick the wave to edit. Position then moves through all of them."};
    if (mode_ == Mode::Draw)
        return {"Draw a wave", "", "Drag to draw one cycle. You hear the change while you draw."};
    return {"Harmonics", "",
            "Each bar is one harmonic. The left one is the note itself; bars to the right add brightness."};
}

} // namespace elasto::ui
