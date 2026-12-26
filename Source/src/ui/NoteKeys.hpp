/**
 * @file NoteKeys.hpp
 * @brief Turns a computer keyboard into a piano, for the standalone app.
 */
#pragma once
#include <functional>
#include <map>
#include <string>
#include <utility>

namespace elasto::ui {

/**
 * The row A S D F ... holds the white keys and the row above it the black ones, like in most music programs.
 * Z and X move everything by an octave, C and V change how hard the keys are struck.
 *
 * Every note that was started is ended with the pitch it was started with, whatever happens to the octave meanwhile.
 */
class NoteKeys {
public:
    /// Receives notes; velocity zero ends one.
    using Play = std::function<void(int note, int velocity)>;

    explicit NoteKeys(Play play) : play_(std::move(play)) {}

    /// Returns true if the key means something here. Repeated presses of a key that is down are swallowed.
    bool press(unsigned key);
    bool release(unsigned key);

    /// Ends all notes, for example when another window takes over the keyboard.
    void releaseAll();

    /// The letter that plays a note, or 0.
    char letterFor(int note) const;

    bool isDown(int note) const;

    /// What the last press of Z, X, C or V changed, for people. Empty afterwards.
    std::string takeMessage() { return std::exchange(message_, {}); }

private:
    static int semitoneOf(unsigned key); ///< above the first key, or -1

    Play play_;
    std::map<unsigned, int> down_; ///< notes by key
    int first_ = 60;               ///< note of the A key
    int velocity_ = 100;
    std::string message_;
};

} // namespace elasto::ui
