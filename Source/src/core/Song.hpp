/**
 * @file Song.hpp
 * @brief The arrangement: which sequences play one after the other, and where in it a moment of the song falls.
 */
#pragma once
#include <algorithm>
#include <cmath>
#include <string>
#include <string_view>
#include <vector>

namespace elasto {

/// One sequence, played a number of times.
struct SongBlock {
    static constexpr int kMostRepeats = 32, kMostTranspose = 24;

    int slot = 0;
    int repeats = 1;
    int transpose = 0; ///< semitones, added to every note

    bool operator==(const SongBlock& o) const {
        return slot == o.slot && repeats == o.repeats && transpose == o.transpose;
    }
};

struct Song {
    static constexpr size_t kMostBlocks = 64;

    std::vector<SongBlock> blocks;
    bool loops = true; ///< starts again after the last block, instead of ending

    bool isFull() const { return blocks.size() >= kMostBlocks; }

    bool operator==(const Song& o) const { return loops == o.loops && blocks == o.blocks; }

    /// "loop;slot,repeats,transpose;..." on a single line. Reading ignores damaged blocks and clamps every number.
    std::string toText() const;
    static Song parse(std::string_view text);
};

/// Where a moment falls. The block is -1 before the start and after the end.
struct SongPlace {
    int block = -1;
    int repeat = 0;    ///< how often the block's sequence has been played completely
    double start = 0;  ///< of the block, in quarter notes on the same scale as the moment asked for
    double length = 0; ///< of the block with all repeats
};

/**
 * Finds the block at `beat`. The result depends on nothing but the position, so a place in the song sounds the same
 * whether it was played from the start or jumped to.
 *
 * @param sequenceBeats called with a slot number, returns the length of that sequence in quarter notes
 */
template <class F>
SongPlace placeInSong(const Song& song, double beat, F&& sequenceBeats) {
    constexpr double kEarly = 1e-9; // the tolerance of the Sequencer
    beat += kEarly;
    double total = 0;
    for (const SongBlock& b : song.blocks)
        total += b.repeats * sequenceBeats(b.slot);
    SongPlace place;
    if (beat < 0 || total <= 0 || (!song.loops && beat >= total))
        return place;
    place.start = song.loops ? std::floor(beat / total) * total : 0.0;
    const auto last = static_cast<int>(song.blocks.size()) - 1;
    for (place.block = 0;; ++place.block) {
        const SongBlock& b = song.blocks[static_cast<size_t>(place.block)];
        const double once = sequenceBeats(b.slot);
        place.length = b.repeats * once;
        if (beat < place.start + place.length || place.block == last) {
            place.repeat = std::min(static_cast<int>((beat - place.start) / once), b.repeats - 1);
            return place;
        }
        place.start += place.length;
    }
}

} // namespace elasto
