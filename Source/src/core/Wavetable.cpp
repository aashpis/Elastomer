#include "Wavetable.hpp"
#include "Fft.hpp"
#include "Math.hpp"

namespace elasto {
namespace {

/// Blends two neighbouring input frames so that output position `index` lines up with the input range.
void loadInterpolated(const std::vector<WaveFrame>& frames, int index, Spectrum& out) {
    const int last = static_cast<int>(frames.size()) - 1;
    const float x = last > 0 ? static_cast<float>(index * last) / (kFrames - 1) : 0.0f;
    const int lower = std::min(static_cast<int>(x), last), upper = std::min(lower + 1, last);
    const float t = x - static_cast<float>(lower);
    const WaveFrame &a = frames[static_cast<size_t>(lower)], &b = frames[static_cast<size_t>(upper)];
    for (size_t i = 0; i < kFrameSize; ++i)
        out[i] = a[i] * (1 - t) + b[i] * t;
}

} // namespace

Wavetable::Wavetable(const std::vector<WaveFrame>& frames) {
    int total = 0;
    for (int level = 0; level < kMipLevels; ++level) {
        offsets_[static_cast<size_t>(level)] = total;
        total += kFrames * (sizeAt(level) + 1);
    }
    samples_.assign(static_cast<size_t>(total), 0.0f);

    Spectrum full(kFrameSize), limited(kFrameSize);
    for (int f = 0; f < kFrames; ++f) {
        loadInterpolated(frames, f, full);
        fft(full, kFrameSize, false);
        for (int level = 0; level < kMipLevels; ++level) {
            const int size = sizeAt(level), harmonics = std::min(harmonicsAt(level), size / 2 - 1);
            const float scale = static_cast<float>(size) / kFrameSize;
            std::fill(limited.begin(), limited.begin() + size, 0.0f);
            for (int k = 1; k <= harmonics; ++k) { // bin 0 stays empty, which removes any DC offset
                const auto c = full[static_cast<size_t>(k)] * scale;
                limited[static_cast<size_t>(k)] = c;
                limited[static_cast<size_t>(size - k)] = std::conj(c);
            }
            fft(limited, size, true);
            float* const out = samples_.data() + offsets_[static_cast<size_t>(level)] + f * (size + 1);
            for (int i = 0; i < size; ++i)
                out[i] = limited[static_cast<size_t>(i)].real();
            out[size] = out[0];
        }
    }
}

const Wavetable& factoryTable(int index) {
    static const std::vector<Wavetable> bank = [] {
        std::vector<Wavetable> tables;
        tables.reserve(kFactoryTables);
        std::vector<WaveFrame> frames(kFrames);
        for (int t = 0; t < kFactoryTables; ++t) {
            for (int f = 0; f < kFrames; ++f)
                frames[static_cast<size_t>(f)] = makeFactoryFrame(t, static_cast<float>(f) / (kFrames - 1));
            tables.emplace_back(frames);
        }
        return tables;
    }();
    return bank[static_cast<size_t>(index)];
}

} // namespace elasto
