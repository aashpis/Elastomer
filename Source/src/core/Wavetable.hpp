/**
 * @file Wavetable.hpp
 * @brief Band-limited wavetable storage and the factory table bank.
 */
#pragma once
#include <array>
#include <memory>
#include <vector>

namespace elasto {

inline constexpr int kFrames = 32;      ///< waves per table
inline constexpr int kFrameSize = 2048; ///< samples of a full-resolution wave
inline constexpr int kMipLevels = 11;
inline constexpr int kFactoryTables = 20;
inline constexpr int kUserTables = 2;
inline constexpr int kTables = kFactoryTables + kUserTables;

using WaveFrame = std::array<float, kFrameSize>;

/**
 * A set of kFrames waves, each stored at several bandwidths.
 *
 * Mip level L keeps the first (1024 >> L) harmonics, so an oscillator can pick the richest level that does not alias.
 * Every wave is followed by a copy of its first sample, which lets interpolation read one past the end.
 */
class Wavetable {
public:
    /// Builds all levels. Any number of input frames (at least one) is spread over the kFrames positions.
    explicit Wavetable(const std::vector<WaveFrame>& frames);

    static constexpr int harmonicsAt(int level) { return 1024 >> level; }

    /// Samples per wave at a level: at least four per harmonic kept, but never fewer than 64.
    static constexpr int sizeAt(int level) {
        const int size = harmonicsAt(level) * 4;
        return size > kFrameSize ? kFrameSize : size < 64 ? 64 : size;
    }

    const float* frame(int level, int index) const {
        return samples_.data() + offsets_[static_cast<size_t>(level)] + index * (sizeAt(level) + 1);
    }

private:
    std::array<int, kMipLevels> offsets_{};
    std::vector<float> samples_;
};

/// The factory tables. Computed once per process on first use (about 30 ms) and shared by all plugin instances.
const Wavetable& factoryTable(int index);

/// Computes one factory wave. `position` runs from 0 to 1 across the table. Implemented in FactoryTables.cpp.
WaveFrame makeFactoryFrame(int table, float position);

} // namespace elasto
