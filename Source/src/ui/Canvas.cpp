#include "Canvas.hpp"
#include "core/Math.hpp"

namespace elasto::ui {

using DGL_NAMESPACE::NanoVG;

// ---------------------------------------------------------------------------------------------------------------- text

void Canvas::setFont(Font font, float size) {
    vg_.fontFaceId(font == Font::Display ? fonts_.display : font == Font::Bold ? fonts_.bold : fonts_.regular);
    vg_.fontSize(size);
}

void Canvas::text(float x, float y, const std::string& text, const TextStyle& style) {
    if (text.empty())
        return;
    setFont(style.font, style.size);
    const int horizontal = style.align == Align::Left     ? NanoVG::ALIGN_LEFT
                           : style.align == Align::Centre ? NanoVG::ALIGN_CENTER
                                                          : NanoVG::ALIGN_RIGHT;
    vg_.textAlign(horizontal | NanoVG::ALIGN_BASELINE);
    vg_.fillColor(toColor(style.color, style.opacity));
    constexpr float kCapHeight = 0.70f; // of the font size; centres capitals and digits, not the empty descender space
    if (style.align == Align::Centre)
        x -= textWidth(text, style.font, style.size) / 2; // snapping the left edge keeps the stems sharp
    if (style.align != Align::Right)
        vg_.textAlign(NanoVG::ALIGN_LEFT | NanoVG::ALIGN_BASELINE);
    vg_.text(snap(x), snap(y + style.size * kCapHeight / 2), text.c_str(), nullptr);
}

void Canvas::textIn(const Rect& area, const std::string& full, TextStyle style) {
    std::string shown = full;
    if (textWidth(shown, style.font, style.size) > area.w) {
        while (!shown.empty() && textWidth(shown + "..", style.font, style.size) > area.w)
            shown.pop_back();
        shown += "..";
        style.align = Align::Left;
    }
    const float x = style.align == Align::Left ? area.x : style.align == Align::Centre ? area.centre().x : area.right();
    text(x, area.centre().y, shown, style);
}

float Canvas::textWidth(const std::string& text, Font font, float size) {
    if (text.empty())
        return 0;
    setFont(font, size);
    vg_.textAlign(NanoVG::ALIGN_LEFT | NanoVG::ALIGN_BASELINE);
    DGL_NAMESPACE::Rectangle<float> bounds;
    return vg_.textBounds(0, 0, text.c_str(), nullptr, bounds);
}

float Canvas::paragraph(float x, float y, float width, const std::string& text, const TextStyle& style) {
    if (text.empty())
        return 0;
    setFont(style.font, style.size);
    vg_.textAlign(NanoVG::ALIGN_LEFT | NanoVG::ALIGN_TOP);
    vg_.textLineHeight(1.15f);
    vg_.fillColor(toColor(style.color, style.opacity));
    vg_.textBox(snap(x), snap(y), width, text.c_str());
    return paragraphHeight(width, text, style.font, style.size);
}

float Canvas::paragraphHeight(float width, const std::string& text, Font font, float size) {
    if (text.empty())
        return 0;
    setFont(font, size);
    vg_.textAlign(NanoVG::ALIGN_LEFT | NanoVG::ALIGN_TOP);
    vg_.textLineHeight(1.15f);
    float bounds[4] = {};
    vg_.textBoxBounds(0, 0, width, text.c_str(), nullptr, bounds);
    return bounds[3] - bounds[1];
}

// -------------------------------------------------------------------------------------------------------------- shapes

void Canvas::path(const Rect& r, float radius) {
    vg_.beginPath();
    vg_.roundedRect(r.x, r.y, r.w, r.h, std::min(radius, std::min(r.w, r.h) / 2));
}

void Canvas::fill(const Rect& r, float radius, Rgb color, float opacity) {
    if (r.empty())
        return;
    path(r, radius);
    vg_.fillColor(toColor(color, opacity));
    vg_.fill();
}

void Canvas::fillAll(const std::vector<Rect>& shapes, Rgb color, float opacity) {
    // One path each: a single path with many parts goes through the stencil buffer, which leaves stray pixels.
    vg_.fillColor(toColor(color, opacity));
    for (const Rect& r : shapes) {
        const float pixel = 1 / scale_, x = snap(r.x), y = snap(r.y);
        vg_.beginPath();
        vg_.rect(x, y, std::max(pixel, snap(r.right()) - x), std::max(pixel, snap(r.bottom()) - y));
        vg_.fill();
    }
}

void Canvas::outline(const Rect& r, float radius, Rgb color, float width, float opacity) {
    const float half = width / 2;
    const float x = snap(r.x), y = snap(r.y);
    path(Rect{x, y, snap(r.right()) - x, snap(r.bottom()) - y}.inset(half), radius - half);
    vg_.strokeWidth(width);
    vg_.strokeColor(toColor(color, opacity));
    vg_.stroke();
}

void Canvas::fillCircle(Point c, float radius, Rgb color, float opacity) {
    vg_.beginPath();
    vg_.circle(c.x, c.y, radius);
    vg_.fillColor(toColor(color, opacity));
    vg_.fill();
}

void Canvas::line(Point a, Point b, Rgb color, float width, float opacity) {
    vg_.beginPath();
    vg_.moveTo(a.x, a.y);
    vg_.lineTo(b.x, b.y);
    vg_.lineCap(NanoVG::ROUND);
    vg_.strokeWidth(width);
    vg_.strokeColor(toColor(color, opacity));
    vg_.stroke();
}

void Canvas::arc(Point c, float radius, float from, float to, Rgb color, float width) {
    vg_.beginPath();
    vg_.arc(c.x, c.y, radius, from, to, NanoVG::CW);
    vg_.lineCap(NanoVG::ROUND);
    vg_.strokeWidth(width);
    vg_.strokeColor(toColor(color));
    vg_.stroke();
}

void Canvas::shadow(const Rect& r, float radius, float strength) {
    constexpr float kDrop = 1.5f, kBlur = 5.0f, kReach = 6.0f;
    const Rgb black(0x000000);
    const Paint paint = vg_.boxGradient(r.x, r.y + kDrop, r.w, r.h, radius, kBlur,
                                        toColor(black, std::min(1.0f, theme_.shadow * strength)), toColor(black, 0.0f));
    vg_.beginPath();
    vg_.rect(r.x - kReach, r.y - kReach, r.w + 2 * kReach, r.h + 2 * kReach + kDrop);
    vg_.fillPaint(paint);
    vg_.fill();
}

void Canvas::gradient(const Rect& r, float radius, Point from, Point to, Rgb a, float opacityA, Rgb b, float opacityB) {
    path(r, radius);
    vg_.fillPaint(vg_.linearGradient(from.x, from.y, to.x, to.y, toColor(a, opacityA), toColor(b, opacityB)));
    vg_.fill();
}

// -------------------------------------------------------------------------------------------------------------- graphs

void Canvas::display(const Rect& r) {
    fill(r, 6, theme_.display);
}

void Canvas::curve(const float* samples, int count, const Rect& area, Rgb color, float width, float fillOpacity,
                   float opacity) {
    const auto pointAt = [&](int i) {
        const float level = std::clamp(samples[i], -1.05f, 1.05f);
        return Point{area.x + area.w * static_cast<float>(i) / static_cast<float>(count - 1),
                     area.y + area.h * (0.5f - 0.5f * level)};
    };
    const auto trace = [&] {
        for (int i = 0; i < count; ++i) {
            const Point p = pointAt(i);
            i == 0 ? vg_.moveTo(p.x, p.y) : vg_.lineTo(p.x, p.y);
        }
    };
    if (fillOpacity > 0) {
        vg_.beginPath();
        trace();
        vg_.lineTo(area.right(), area.centre().y);
        vg_.lineTo(area.x, area.centre().y);
        vg_.closePath();
        vg_.fillColor(toColor(color, fillOpacity));
        vg_.fill();
    }
    vg_.beginPath();
    trace();
    vg_.lineJoin(NanoVG::ROUND);
    vg_.lineCap(NanoVG::ROUND);
    vg_.strokeWidth(width);
    vg_.strokeColor(toColor(color, opacity));
    vg_.stroke();
}

// --------------------------------------------------------------------------------------------------------------- icons

void Canvas::icon(Icon icon, Point c, float size, Rgb color) {
    const float r = size / 2;
    vg_.beginPath();
    switch (icon) {
    case Icon::Left:
    case Icon::Right: {
        const float d = icon == Icon::Left ? r * 0.5f : -r * 0.5f;
        vg_.moveTo(c.x + d, c.y - r);
        vg_.lineTo(c.x - d, c.y);
        vg_.lineTo(c.x + d, c.y + r);
        break;
    }
    case Icon::Down:
        vg_.moveTo(c.x - r, c.y - r * 0.5f);
        vg_.lineTo(c.x, c.y + r * 0.5f);
        vg_.lineTo(c.x + r, c.y - r * 0.5f);
        break;
    case Icon::Close:
        vg_.moveTo(c.x - r, c.y - r);
        vg_.lineTo(c.x + r, c.y + r);
        vg_.moveTo(c.x + r, c.y - r);
        vg_.lineTo(c.x - r, c.y + r);
        break;
    case Icon::Gear:
    case Icon::Sun: {
        const bool sun = icon == Icon::Sun;
        const float inner = sun ? 0.75f : 0.72f, outer = 1.05f;
        vg_.circle(c.x, c.y, r * (sun ? 0.42f : 0.62f));
        for (int i = 0; i < 8; ++i) {
            const float a = kTau * static_cast<float>(i) / 8;
            vg_.moveTo(c.x + std::cos(a) * r * inner, c.y + std::sin(a) * r * inner);
            vg_.lineTo(c.x + std::cos(a) * r * outer, c.y + std::sin(a) * r * outer);
        }
        break;
    }
    case Icon::Undo:
    case Icon::Redo: { // a hook with an arrow head
        const float d = icon == Icon::Undo ? 1.0f : -1.0f;
        vg_.moveTo(c.x - d * r * 0.4f, c.y - r * 0.95f);
        vg_.lineTo(c.x - d * r * 0.95f, c.y - r * 0.35f);
        vg_.lineTo(c.x - d * r * 0.4f, c.y + r * 0.25f);
        vg_.moveTo(c.x - d * r * 0.95f, c.y - r * 0.35f);
        vg_.lineTo(c.x + d * r * 0.3f, c.y - r * 0.35f);
        vg_.bezierTo(c.x + d * r * 1.15f, c.y - r * 0.35f, c.x + d * r * 1.15f, c.y + r * 0.85f, c.x + d * r * 0.3f,
                     c.y + r * 0.85f);
        vg_.lineTo(c.x - d * r * 0.3f, c.y + r * 0.85f);
        break;
    }
    case Icon::Record:
        fillCircle(c, r * 0.75f, color);
        return;
    case Icon::More:
        for (float x : {-0.75f, 0.0f, 0.75f})
            fillCircle({c.x + x * r, c.y}, 1.7f, color);
        return;
    case Icon::Moon: // two arcs that share their end points
        vg_.arc(c.x, c.y, r * 0.9f, -0.35f * kPi, 1.05f * kPi, NanoVG::CW);
        vg_.quadTo(c.x + r * 0.35f, c.y + r * 0.25f, c.x + r * 0.9f * std::cos(-0.35f * kPi),
                   c.y + r * 0.9f * std::sin(-0.35f * kPi));
        vg_.closePath();
        break;
    }
    vg_.lineCap(NanoVG::ROUND);
    vg_.lineJoin(NanoVG::ROUND);
    vg_.strokeWidth(1.6f);
    vg_.strokeColor(toColor(color));
    vg_.stroke();
}

} // namespace elasto::ui
