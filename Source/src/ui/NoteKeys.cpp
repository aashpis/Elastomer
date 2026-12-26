#include "NoteKeys.hpp"
#include "core/Params.hpp"
#include <algorithm>
#include <cctype>
#include <string_view>

namespace elasto::ui {
namespace {

constexpr std::string_view kKeys = "awsedftgyhujkolp;"; ///< one semitone apart
constexpr int kLowestFirst = 0, kHighestFirst = 108, kHighestNote = 127;

unsigned plain(unsigned key) {
    return key < 128 ? static_cast<unsigned>(std::tolower(static_cast<int>(key))) : key; // Shift and Caps Lock
}

} // namespace

int NoteKeys::semitoneOf(unsigned key) {
    const size_t place = key < 128 ? kKeys.find(static_cast<char>(key)) : std::string_view::npos;
    return place == std::string_view::npos ? -1 : static_cast<int>(place);
}

bool NoteKeys::press(unsigned key) {
    key = plain(key);
    if (down_.count(key) != 0)
        return true;
    if (key == 'z' || key == 'x') {
        first_ = std::clamp(first_ + (key == 'z' ? -12 : 12), kLowestFirst, kHighestFirst);
        message_ = "The A key plays " + formatValue(p_root, static_cast<float>(first_)) + " now";
        return true;
    }
    if (key == 'c' || key == 'v') {
        velocity_ = std::clamp(velocity_ + (key == 'c' ? -20 : 20), 20, 127);
        message_ = "Velocity " + std::to_string(velocity_);
        return true;
    }
    const int semitone = semitoneOf(key), note = first_ + semitone;
    if (semitone < 0 || note > kHighestNote)
        return semitone >= 0;
    down_[key] = note;
    play_(note, velocity_);
    return true;
}

bool NoteKeys::release(unsigned key) {
    const auto found = down_.find(plain(key));
    if (found == down_.end())
        return false;
    const int note = found->second;
    down_.erase(found);
    if (!isDown(note)) // two keys can hold the same note after an octave change
        play_(note, 0);
    return true;
}

void NoteKeys::releaseAll() {
    while (!down_.empty())
        release(down_.begin()->first);
}

char NoteKeys::letterFor(int note) const {
    const int semitone = note - first_;
    if (semitone < 0 || semitone >= static_cast<int>(kKeys.size()))
        return 0;
    return static_cast<char>(std::toupper(kKeys[static_cast<size_t>(semitone)]));
}

bool NoteKeys::isDown(int note) const {
    return std::any_of(down_.begin(), down_.end(), [note](const auto& held) { return held.second == note; });
}

} // namespace elasto::ui
