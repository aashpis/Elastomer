/**
 * @file Dialog.hpp
 * @brief A question in the middle of the window, with buttons and optionally a line of text to type.
 */
#pragma once
#include "Widget.hpp"
#include <optional>

namespace elasto::ui {

class Dialog {
public:
    struct Question {
        std::string title, body;
        std::vector<std::string> buttons;     ///< the first one is the suggested one
        std::optional<std::string> input;     ///< text to start with; without it there is no text field
        std::vector<std::string> suggestions; ///< clicking one fills the text field
        bool keypad = false;                  ///< offers digits for clicking, because hosts may keep the keyboard
        bool replaces = false;                ///< the first key replaces the text instead of adding to it

        /// Says what is wrong with the text. The first button works only if there is nothing to say.
        std::function<std::string(const std::string&)> check;
    };

    /// Receives the button's index and the text. Not called when the dialog is cancelled.
    using Answer = std::function<void(int button, const std::string& text)>;

    void open(Question question, Answer answer);

    void close() { open_ = false; }

    bool isOpen() const { return open_; }

    void draw(Canvas& canvas, const Rect& window, Point mouse) const;

    /// Handles a click anywhere in the window.
    void click(Point at, const Rect& window);

    // ---- keyboard
    void type(const std::string& characters); ///< UTF-8
    void erase();                             ///< removes the last character

    void confirm() { answer(0); }

private:
    struct Places {
        Rect box, input;
        std::vector<Rect> buttons, suggestions;
    };

    const std::vector<std::string>& chips() const;
    Places places(const Rect& window) const;
    void answer(int button);

    bool open_ = false;
    Question question_;
    std::string problem_;    ///< shown instead of the body
    bool untouched_ = false; ///< the text is still the one to replace
    Answer answer_;
};

} // namespace elasto::ui
