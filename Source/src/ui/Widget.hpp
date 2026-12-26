/**
 * @file Widget.hpp
 * @brief Base class of everything that is drawn and clicked, and the services the window offers to widgets.
 */
#pragma once
#include "Canvas.hpp"
#include "Geometry.hpp"
#include "Session.hpp"
#include "Settings.hpp"
#include <functional>
#include <optional>
#include <string>
#include <vector>

namespace elasto::ui {

/// Mouse state for one event, in logical pixels.
struct Mouse {
    Point at;
    Point moved;       ///< since the previous event of the same drag
    bool fine = false; ///< Shift is held: move ten times slower
};

struct Tip {
    std::string title, value, body;

    bool empty() const { return title.empty() && body.empty(); }
};

struct MenuItem {
    std::string text;
    int value = 0;
    bool heading = false;
    bool current = false;
    std::optional<Rgb> swatch = {}; ///< shown before the text
};

/// A value that the user may type.
struct ValueQuestion {
    std::string title;              ///< what it is
    std::string current;            ///< the present value, as shown
    std::string range;              ///< what may be typed
    std::vector<std::string> names; ///< offered for clicking; without them there is a number pad

    /// Applies the text. Returns what is wrong with it, or nothing if it was accepted.
    std::function<std::string(const std::string&)> apply;
    std::function<void()> reset; ///< back to the usual value; may be empty
};

class NoteKeys;

enum class FileRequest { SavePreset, SaveBank, OpenPreset, ImportWaveA, ImportWaveB };

/// Adds all built-in presets under their categories. The value of an item is its index.
void appendPresets(std::vector<MenuItem>& items, const std::string& current);

/// Services of the window that widgets may ask for.
class Shell {
public:
    virtual void openMenu(const Rect& anchor, std::vector<MenuItem> items, std::function<void(int)> pick) = 0;
    virtual void showMessage(const std::string& text) = 0;
    virtual void requestFile(FileRequest request) = 0;
    virtual void loadPreset(Sequence preset) = 0; ///< asks first if that would put existing steps at risk
    virtual void askForName() = 0;                ///< lets the user rename the shown sequence
    virtual void askForValue(ValueQuestion question) = 0;
    virtual const NoteKeys* noteKeys() const = 0; ///< null if the computer keyboard belongs to the host
    virtual void playNote(int note) = 0;          ///< -1 releases the note
    virtual void toggleSettings() = 0;
    virtual void previewColors() = 0;                     ///< shows edited colors without storing them yet
    virtual void settingsChanged() = 0;                   ///< applies and stores the settings
    virtual void resizeWindow(int width, int height) = 0; ///< logical pixels at 100 % text size

protected:
    ~Shell() = default;
};

/// What every widget needs. The referenced objects outlive all widgets.
struct UiContext {
    Session& session;
    Settings& settings;
    Shell& shell;
};

class Widget {
public:
    explicit Widget(UiContext& context) : ui(context) {}

    virtual ~Widget() = default;
    Widget(const Widget&) = delete;
    Widget& operator=(const Widget&) = delete;

    struct DrawState {
        bool hovered = false; ///< the mouse is over the widget and nothing else is being dragged
        bool pressed = false; ///< the widget is being dragged
    };

    virtual void draw(Canvas& canvas, const DrawState& state) = 0;

    /// The mouse moved over the widget without a button held.
    virtual void hover(Point) {}

    // ---- mouse; press() is always followed by release(), with any number of drag() in between
    virtual void press(const Mouse&) {}

    virtual void drag(const Mouse&) {}

    virtual void release() {}

    virtual bool doubleClick(const Mouse&) { return false; } ///< false: treat it as another press

    virtual void secondaryClick(const Mouse&) {}

    virtual bool scroll(const Mouse&, float) { return false; }

    virtual Tip tip(Point) const { return {}; }

    virtual bool isInteractive() const { return true; }

    /// True if the widget has nothing to do with the shown sequence, so a drag goes on when another one takes over.
    virtual bool isShared() const { return false; }

    Rect bounds;
    bool visible = true;

protected:
    Session& session() const { return ui.session; }

    UiContext& ui;
};

} // namespace elasto::ui
