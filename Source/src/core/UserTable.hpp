/**
 * @file UserTable.hpp
 * @brief Editable wavetable: drawing, harmonic editing, WAV import and the text form stored in projects.
 */
#pragma once
#include "Wavetable.hpp"
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace elasto {

inline constexpr int kUserFrameSize = 512; ///< samples per drawn wave
inline constexpr int kEditHarmonics = 32;  ///< bars in the harmonics editor

using HarmonicLevels = std::array<float, kEditHarmonics>;
using UserFrame = std::array<float, kUserFrameSize>;

/// Up to kFrames drawn waves of kUserFrameSize samples each.
class UserTable {
public:
    /// One sine wave.
    UserTable();

    /// True for the untouched table: one sine wave.
    bool isPlain() const { return frames() == 1 && samples_ == UserTable().samples_; }

    int frames() const { return static_cast<int>(samples_.size()) / kUserFrameSize; }

    float* frame(int index) { return samples_.data() + index * kUserFrameSize; }

    const float* frame(int index) const { return samples_.data() + index * kUserFrameSize; }

    // ---- creating
    static UserTable fromTable(const Wavetable& source);

    /// Imports a WAV: 2048-sample frames if it is long enough, otherwise one single cycle.
    static std::optional<UserTable> fromWav(const std::string& path, std::string& error);

    // ---- editing one frame
    void setSine(int index);
    void smooth(int index);

    /// Removes DC and scales the peak to full level.
    void normalise(int index);

    /// Levels of the first kEditHarmonics harmonics, relative to the strongest (0..1).
    HarmonicLevels harmonics(int index) const;

    /**
     * @brief Rebuilds a wave from `source` with other harmonic levels, at full loudness.
     * @param source The wave as it was before the edit; its phases and everything above the edited harmonics are kept.
     * @param levels Relative to the strongest harmonic of `source`, or to a full sine if that is silent.
     */
    void setHarmonics(int index, const UserFrame& source, const HarmonicLevels& levels);

    // ---- editing the whole table
    /// Replaces everything between the first and last frame with a gradual blend. Needs three frames or more.
    bool morphEnds();

    /// Doubles the number of frames by interpolation, or returns to only `keep` once the table is full.
    void cycleFrameCount(int keep);

    // ---- storing
    /// "<frames>:" followed by two base64 characters (12 bits) per sample.
    std::string encode() const;
    static std::optional<UserTable> decode(std::string_view text);

    /// Builds the band-limited version the oscillators play. Takes about 2 ms, so never on the audio thread.
    std::unique_ptr<Wavetable> render() const;

private:
    explicit UserTable(int frames) : samples_(static_cast<size_t>(frames) * kUserFrameSize, 0.0f) {}

    std::vector<float> samples_;
};

} // namespace elasto
