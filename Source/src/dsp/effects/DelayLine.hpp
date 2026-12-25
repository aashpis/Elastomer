/**
 * @file DelayLine.hpp
 * @brief Ring buffer with fractional reads.
 */
#pragma once
#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <vector>

namespace elasto {

class DelayLine {
public:
    /// Allocates room for `samples`, rounded up to a power of two. Not for the audio thread.
    void allocate(size_t samples) {
        size_t size = 64;
        while (size < samples)
            size <<= 1;
        buffer_.assign(size, 0.0f);
        mask_ = static_cast<uint32_t>(size - 1);
        head_ = 0;
    }

    void clear() { std::fill(buffer_.begin(), buffer_.end(), 0.0f); }

    void write(float x) { buffer_[head_ = (head_ + 1) & mask_] = x; }

    /// Reads `delay` samples back from the last written one, interpolating linearly.
    float read(float delay) const {
        const auto whole = static_cast<uint32_t>(delay);
        const float t = delay - static_cast<float>(whole);
        return buffer_[(head_ - whole) & mask_] * (1 - t) + buffer_[(head_ - whole - 1) & mask_] * t;
    }

private:
    std::vector<float> buffer_;
    uint32_t mask_ = 0, head_ = 0;
};

} // namespace elasto
