/**
 * @file Fft.hpp
 * @brief In-place radix-2 Fourier transform for wavetable building. Not meant for the audio thread.
 */
#pragma once
#include <complex>
#include <vector>

namespace elasto {

using Spectrum = std::vector<std::complex<float>>;

inline constexpr int kMaxFftSize = 2048;

/// Transforms the first `size` bins. `size` must be a power of two up to kMaxFftSize. The inverse is scaled by 1/size.
void fft(Spectrum& data, int size, bool inverse);

} // namespace elasto
