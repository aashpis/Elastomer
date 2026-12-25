#include "Song.hpp"
#include "Params.hpp"
#include "Text.hpp"

namespace elasto {
namespace {

int readInt(std::string_view text, int lowest, int highest) {
    return static_cast<int>(std::clamp(parseNumber(text), static_cast<float>(lowest), static_cast<float>(highest)));
}

} // namespace

std::string Song::toText() const {
    std::string text = loops ? "loop" : "once";
    for (const SongBlock& b : blocks)
        text += ';' + std::to_string(b.slot) + ',' + std::to_string(b.repeats) + ',' + std::to_string(b.transpose);
    return text;
}

Song Song::parse(std::string_view text) {
    constexpr int kLastSlot = 15;
    Song song;
    song.loops = trim(takeUntil(text, ';')) != "once";
    while (!text.empty() && !song.isFull()) {
        std::string_view entry = trim(takeUntil(text, ';'));
        if (entry.empty() || entry[0] < '0' || entry[0] > '9')
            continue;
        SongBlock block;
        block.slot = readInt(takeUntil(entry, ','), 0, kLastSlot);
        block.repeats = readInt(takeUntil(entry, ','), 1, SongBlock::kMostRepeats);
        block.transpose = readInt(entry, -SongBlock::kMostTranspose, SongBlock::kMostTranspose);
        song.blocks.push_back(block);
    }
    return song;
}

} // namespace elasto
