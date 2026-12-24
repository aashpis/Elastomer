/**
 * @file Oscillator.hpp
 * @brief Wavetable oscillator with nine ways of bending the wave.
 */
#pragma once
#include "Block.hpp"
#include "core/Wavetable.hpp"

namespace elasto {

enum class Warp { Off, Sync, Formant, Bend, Squeeze, Mirror, Steps, Fold, FM, Ring };

/// True for warps that read the other oscillator.
constexpr bool needsPartner(Warp warp) {
    return warp == Warp::FM || warp == Warp::Ring;
}

/// Per-chunk settings of one oscillator.
struct OscillatorSetup {
    const Wavetable* table = nullptr;
    Warp warp = Warp::Off;
    bool digital = false;  ///< raw 512-step, 12-bit reading with aliasing
    float bits = 0;        ///< normalised bit reduction, 0 = off
    float highestWarp = 0; ///< largest warp amount within the chunk
    float highestStep = 0; ///< largest phase increment within the chunk, including detune
    Ramp step;             ///< phase increment per sample
    Ramp position;         ///< 0..1 through the table
    Ramp amount;           ///< warp amount
};

/**
 * Reads one wavetable for the duration of one chunk.
 *
 * Everything the unison voices share (table position, warp amount, elapsed phase) is computed once in the constructor.
 * render() then works in short passes over small arrays, all of which vectorise except the table lookups themselves.
 */
class Oscillator {
public:
    /// `samples` must not exceed kVoiceChunk.
    Oscillator(const OscillatorSetup& setup, int samples);

    /// Produces a single sample. Used where the oscillators depend on each other sample by sample.
    float sample(float phase, float position, float amount, float partner) const;

    /**
     * Renders the whole chunk, much faster than calling sample().
     * @param phase   running phase, updated
     * @param detune  factor applied to the phase increment
     * @param partner output of the other oscillator, or null if the warp does not need it
     */
    void render(float& phase, float detune, const float* partner, float* out) const;

private:
    template <Warp kWarp>
    void renderWarp(float& phase, float detune, const float* partner, float* out) const;

    float reduceBits(float y) const;

    const OscillatorSetup& setup_;
    int samples_;
    const float* frames_;
    int stride_;
    float size_;
    float quantiseUp_ = 0, quantiseDown_ = 0; ///< zero when bit reduction is off

    // per sample, shared by all unison voices
    float elapsed_[kVoiceChunk]; ///< phase since the start of the chunk, without detune
    float amount_[kVoiceChunk];
    float frameMix_[kVoiceChunk];
    int frameOffset_[kVoiceChunk];
};

/// Draws one cycle for the display, using the same code as the sound.
void previewWave(const OscillatorSetup& setup, float position, float amount, const Wavetable& partner,
                 float partnerPosition, float* out, int points);

} // namespace elasto
