/**
 * @file Block.hpp
 * @brief Block size used by the control loop and a linearly ramped parameter.
 */
#pragma once

namespace elasto {

/// Modulation is evaluated once per chunk of at most this many samples (0.33 ms at 48 kHz).
inline constexpr int kChunk = 16;

/// Voices run at twice the host rate to keep distortion and sync clean.
inline constexpr int kOversampling = 2;
inline constexpr int kVoiceChunk = kChunk * kOversampling;

/// Glides from the previous chunk's value to the current one, which removes zipper noise.
class Ramp {
public:
    /// Restarts at `target` without a glide.
    void jump(float target) { from_ = to_ = target; }

    /// Begins a glide to `target` over `samples` samples.
    void glide(float target, int samples) {
        from_ = to_;
        to_ = target;
        step_ = (to_ - from_) / static_cast<float>(samples);
    }

    /// Value after `i + 1` samples of the glide.
    float at(int i) const { return from_ + step_ * static_cast<float>(i + 1); }

    float target() const { return to_; }

    float start() const { return from_; }

    float highest() const { return from_ > to_ ? from_ : to_; }

    /// True if the value is zero (or negligible) for the whole glide.
    bool isSilent(float threshold = 1e-5f) const { return highest() < threshold; }

private:
    float from_ = 0, to_ = 0, step_ = 0;
};

} // namespace elasto
