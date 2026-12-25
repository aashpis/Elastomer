/**
 * @file Canvas.hpp
 * @brief Drawing vocabulary of the interface: text, flat shapes, soft shadows and curves, in theme colours.
 *
 * Everything is vector graphics rendered at the window's real resolution. Text and hairlines are aligned to device
 * pixels, which keeps them sharp at every window size.
 */
#pragma once
#include "Geometry.hpp"
#include "NanoVG.hpp"
#include "Theme.hpp"
#include <string>
#include <vector>

namespace elasto::ui {

enum class Font { Regular, Bold, Display };
enum class Align { Left, Centre, Right };

struct Fonts {
    int regular = -1, bold = -1, display = -1;
};

class Canvas {
public:
    using NanoVG = DGL_NAMESPACE::NanoVG;
    using Paint = NanoVG::Paint;

    /// @param scale device pixels per logical pixel
    Canvas(NanoVG& vg, const Fonts& fonts, const Theme& theme, float scale)
        : vg_(vg), fonts_(fonts), theme_(theme), scale_(scale) {}

    const Theme& theme() const { return theme_; }

    NanoVG& vg() { return vg_; }

    // ---- text
    struct TextStyle {
        Font font = Font::Bold;
        float size = 12.5f;
        Rgb color;
        Align align = Align::Left;
        float opacity = 1.0f;
    };

    /// Draws one line, vertically centred on `y`.
    void text(float x, float y, const std::string& text, const TextStyle& style);

    /// Draws one line inside a rectangle; shortens it with dots if it does not fit.
    void textIn(const Rect& area, const std::string& text, TextStyle style);

    float textWidth(const std::string& text, Font font, float size);

    /// Draws wrapped text from the top left corner and returns its height.
    float paragraph(float x, float y, float width, const std::string& text, const TextStyle& style);
    float paragraphHeight(float width, const std::string& text, Font font, float size);

    // ---- shapes
    void fill(const Rect& r, float radius, Rgb color, float opacity = 1.0f);
    void fillAll(const std::vector<Rect>& shapes, Rgb color, float opacity = 1.0f); ///< sharp little boxes
    void outline(const Rect& r, float radius, Rgb color, float width = 1.0f, float opacity = 1.0f);
    void fillCircle(Point centre, float radius, Rgb color, float opacity = 1.0f);
    void line(Point a, Point b, Rgb color, float width = 1.0f, float opacity = 1.0f);

    /// An arc in clockwise direction, angles in radians.
    void arc(Point centre, float radius, float from, float to, Rgb color, float width);

    /// Soft shadow below a shape. Only parts that react to the mouse get one, so depth always means "you can use this".
    void shadow(const Rect& r, float radius, float strength = 1.0f);

    /// Fills a rectangle with a gradient between two colours, for the colour picker.
    void gradient(const Rect& r, float radius, Point from, Point to, Rgb a, float opacityA, Rgb b, float opacityB);

    // ---- graphs
    /// Background of a graph.
    void display(const Rect& r);

    /**
     * Draws samples in -1..1 as a line across `area`.
     * @param fillOpacity if above zero, the space between the line and the zero line is tinted
     */
    void curve(const float* samples, int count, const Rect& area, Rgb color, float width, float fillOpacity = 0.0f,
               float opacity = 1.0f);

    // ---- icons, drawn as strokes
    enum class Icon { Left, Right, Down, Close, Gear, Sun, Moon, Undo, Redo, Record, More };
    void icon(Icon icon, Point centre, float size, Rgb color);

    /// Restricts drawing until the returned object goes out of scope.
    class Clip {
    public:
        Clip(NanoVG& vg, const Rect& r) : vg_(vg) {
            vg_.save();
            vg_.intersectScissor(r.x, r.y, r.w, r.h);
        }

        ~Clip() { vg_.restore(); }

        Clip(const Clip&) = delete;
        Clip& operator=(const Clip&) = delete;

    private:
        NanoVG& vg_;
    };

    Clip clip(const Rect& r) { return Clip(vg_, r); }

    /// Rounds a logical coordinate to the device pixel grid.
    float snap(float v) const { return std::round(v * scale_) / scale_; }

    static DGL_NAMESPACE::Color toColor(Rgb c, float opacity = 1.0f) {
        return DGL_NAMESPACE::Color(static_cast<int>(c.r), static_cast<int>(c.g), static_cast<int>(c.b), opacity);
    }

private:
    void setFont(Font font, float size);
    void path(const Rect& r, float radius);

    NanoVG& vg_;
    const Fonts& fonts_;
    const Theme& theme_;
    float scale_;
};

} // namespace elasto::ui
