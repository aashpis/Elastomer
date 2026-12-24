/**
 * @file Effects.hpp
 * @brief The individual effects. Each owns its state and works in place on stereo chunks of up to kChunk samples.
 *
 * Shared rules: prepare() may allocate and is never called on the audio thread; process() never allocates; an effect
 * whose mix is zero costs next to nothing.
 */
#pragma once
#include "../Block.hpp"
#include "../HalfBand.hpp"
#include "../Svf.hpp"
#include "DelayLine.hpp"
#include "core/Math.hpp"
#include <array>

namespace elasto {

/// Left and right channel of the current chunk.
struct StereoChunk {
    float* left;
    float* right;
    int samples;

    float* channel(int c) const { return c == 0 ? left : right; }
};

/// Sample-and-hold sample rate reduction.
class SampleRateReducer {
public:
    void reset() { *this = {}; }

    void process(const StereoChunk& audio, float amount, float sampleRate);

private:
    float phase_ = 0;
    std::array<float, 2> held_{};
    Memo rate_;
};

/// Ten tuned resonators whose frequency ratios describe a material.
class Body {
public:
    void reset();

    /// @param material index of the Material parameter  @param hz pitch  @param ring knob, 0..1
    void process(const StereoChunk& audio, float mix, int material, float hz, float ring, float sampleRate);

private:
    static constexpr int kModes = 10, kLanes = 12; ///< padded to a multiple of four for vectorisation
    using Lanes = std::array<float, kLanes>;

    void tune(int material, float hz, float ring, float sampleRate);
    float resonate(int channel, float x, float& toOther);

    std::array<Lanes, 2> y1_{}, y2_{};
    Lanes a1_{}, a2_{}, gain_{};
    int material_ = -1;
    float hz_ = -1, ring_ = -1, lastMix_ = 0;
};

/// One bell-shaped band.
class BellEq {
public:
    void reset() { *this = {}; }

    void process(const StereoChunk& audio, float hz, float gainDb, float sampleRate);

private:
    StereoSvf filter_;
    float hz_ = 1000, gainDb_ = 0;
};

class Flanger {
public:
    void prepare(float sampleRate);
    void reset();
    void process(const StereoChunk& audio, float mix, float rateKnob, float depth, float feedback, float sampleRate);

private:
    std::array<DelayLine, 2> lines_;
    float phase_ = 0, lastMix_ = 0;
    Memo rate_;
};

/// Three-band upward and downward compressor behind a single knob.
class Squash {
public:
    void reset() { *this = {}; }

    void process(const StereoChunk& audio, float amount, float sampleRate);

private:
    static constexpr int kBands = 3;

    /// Linkwitz-Riley crossovers at 120 Hz and 2.6 kHz.
    struct Crossover {
        std::array<StereoSvf, 2> low, middle;
        StereoSvf high, top;
        StereoSvf align; ///< delays the low band like the upper split delays the others
    };

    using Bands = std::array<std::array<Pair, kChunk>, kBands>;

    void split(const StereoChunk& audio, Bands& bands, float sampleRate);
    float targetGain(int band, float peak, float amount, int samples, float sampleRate);

    Crossover crossover_;
    std::array<float, kBands> envelope_{}, gain_{{1, 1, 1}};
    Memo lowerEdge_, upperEdge_;
    float blend_ = 0; ///< fades the whole effect in and out when the knob leaves or reaches zero
};

/// Stereo or ping-pong echo in time with the song.
class TempoDelay {
public:
    void prepare(float sampleRate);
    void reset();

    struct Settings {
        float send = 0; ///< negative: stereo, positive: ping-pong
        float seconds = 0.2f;
        float feedback = 0; ///< knob, 0..1; unity in the middle
        float base = 0, width = 1;
    };

    void process(const StereoChunk& audio, const Settings& settings, float sampleRate);

private:
    std::array<DelayLine, 2> lines_;
    StereoSvf highPass_, lowPass_;
    float length_ = 0, lastSend_ = 0;
    int capacity_ = 0, quietFor_ = 0; ///< samples since the line last held anything audible
    Memo baseHz_, topHz_;
};

/// Eight-line feedback delay network. Small sizes collapse into a metallic resonator on purpose.
class Reverb {
public:
    void prepare(float sampleRate);
    void reset();
    void process(const StereoChunk& audio, float mix, float size, float decay, float sampleRate);

private:
    static constexpr int kLines = 8, kDiffusers = 4;

    std::array<DelayLine, kLines> lines_;
    std::array<DelayLine, kDiffusers> diffusers_;
    std::array<float, kLines> damped_{}, gains_{};
    float size_ = 1, lastMix_ = 0, gainSize_ = -1, gainDecay_ = -1;
};

/// Oversampled soft clipper, DC blocker and output level.
class OutputStage {
public:
    void reset() { *this = {}; }

    void process(const StereoChunk& audio, float driveDb, float levelDb, float sampleRate);

private:
    std::array<Interpolator, 2> up_;
    std::array<Decimator, 2> down_;
    std::array<float, 2> dcInput_{}, dcOutput_{};
    float drive_ = 1, level_ = 1;
    Memo driveGain_, levelGain_;
};

} // namespace elasto
