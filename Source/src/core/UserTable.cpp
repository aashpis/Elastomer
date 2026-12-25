#include "UserTable.hpp"
#include "Fft.hpp"
#include "Math.hpp"
#include "Params.hpp"
#include "Text.hpp"
#include "WavFile.hpp"

namespace elasto {
namespace {

constexpr std::string_view kBase64 = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
constexpr float kSilence = 1e-4f;
constexpr float kFullSine = kUserFrameSize / 2;        ///< size of the spectrum line of a sine at full level
constexpr int kSampleMax = 2047, kSampleOffset = 2048; // 12 bits

const std::array<int, 256>& base64Values() {
    static const std::array<int, 256> values = [] {
        std::array<int, 256> v;
        v.fill(-1);
        for (size_t i = 0; i < kBase64.size(); ++i)
            v[static_cast<unsigned char>(kBase64[i])] = static_cast<int>(i);
        return v;
    }();
    return values;
}

Spectrum analyse(const float* wave) {
    Spectrum bins(wave, wave + kUserFrameSize);
    fft(bins, kUserFrameSize, false);
    return bins;
}

float strongest(const Spectrum& bins) {
    float peak = 0;
    for (int k = 1; k <= kEditHarmonics; ++k)
        peak = std::max(peak, std::abs(bins[static_cast<size_t>(k)]));
    return peak;
}

/// Resamples one cycle of any length through its Fourier series, so odd lengths stay clean.
void resampleCycle(const float* source, int length, float* out) {
    Spectrum bins(kUserFrameSize);
    const int harmonics = std::min(kUserFrameSize / 2 - 1, (length - 1) / 2);
    const double scale = static_cast<double>(kUserFrameSize) / length;
    for (int k = 1; k <= harmonics; ++k) {
        const std::complex<double> step = std::polar(1.0, -2 * 3.14159265358979323846 * k / length);
        std::complex<double> sum = 0, phase = 1;
        for (int i = 0; i < length; ++i) {
            sum += static_cast<double>(source[i]) * phase;
            phase *= step;
        }
        const std::complex<float> value(sum * scale);
        bins[static_cast<size_t>(k)] = value;
        bins[static_cast<size_t>(kUserFrameSize - k)] = std::conj(value);
    }
    fft(bins, kUserFrameSize, true);
    for (int i = 0; i < kUserFrameSize; ++i)
        out[i] = bins[static_cast<size_t>(i)].real();
}

} // namespace

UserTable::UserTable() : UserTable(1) {
    setSine(0);
}

UserTable UserTable::fromTable(const Wavetable& source) {
    constexpr int kCopies = 16, kLevel = 2; // level 2 holds 256 harmonics, which is all 512 samples can carry
    constexpr int kStride = Wavetable::sizeAt(kLevel) / kUserFrameSize;
    UserTable table(kCopies);
    for (int f = 0; f < kCopies; ++f) {
        const auto from = static_cast<int>(std::lround(f * (kFrames - 1) / static_cast<float>(kCopies - 1)));
        const float* const wave = source.frame(kLevel, from);
        for (int i = 0; i < kUserFrameSize; ++i)
            table.frame(f)[i] = wave[i * kStride];
    }
    return table;
}

std::optional<UserTable> UserTable::fromWav(const std::string& path, std::string& error) {
    const auto samples = readWav(path, error);
    if (!samples)
        return std::nullopt;
    const auto count = static_cast<int>(samples->size());
    const int cycle = std::min(count, kFrameSize), available = count / cycle, used = std::min(available, kFrames);
    UserTable table(used);
    for (int f = 0; f < used; ++f) {
        const int from =
            used > 1 ? static_cast<int>(std::lround(static_cast<double>(f) * (available - 1) / (used - 1))) : 0;
        resampleCycle(samples->data() + static_cast<size_t>(from) * static_cast<size_t>(cycle), cycle, table.frame(f));
        table.normalise(f);
    }
    return table;
}

void UserTable::setSine(int index) {
    for (int i = 0; i < kUserFrameSize; ++i)
        frame(index)[i] = std::sin(kTau * i / kUserFrameSize);
}

void UserTable::smooth(int index) {
    constexpr int kReach = 6;
    const std::vector<float> source(frame(index), frame(index) + kUserFrameSize);
    for (int i = 0; i < kUserFrameSize; ++i) {
        float sum = 0;
        for (int k = -kReach; k <= kReach; ++k)
            sum += source[static_cast<size_t>((i + k + kUserFrameSize) % kUserFrameSize)];
        frame(index)[i] = sum / (2 * kReach + 1);
    }
    normalise(index);
}

void UserTable::normalise(int index) {
    float* const wave = frame(index);
    float mean = 0, peak = 0;
    for (int i = 0; i < kUserFrameSize; ++i)
        mean += wave[i];
    mean /= kUserFrameSize;
    for (int i = 0; i < kUserFrameSize; ++i) {
        wave[i] -= mean;
        peak = std::max(peak, std::fabs(wave[i]));
    }
    const float gain = peak > kSilence ? 1 / peak : 0; // never blow rounding errors up to a loud noise
    for (int i = 0; i < kUserFrameSize; ++i)
        wave[i] *= gain;
}

HarmonicLevels UserTable::harmonics(int index) const {
    const Spectrum bins = analyse(frame(index));
    const float peak = strongest(bins);
    HarmonicLevels levels{};
    if (peak > kSilence * kFullSine)
        for (size_t k = 0; k < levels.size(); ++k)
            levels[k] = std::abs(bins[k + 1]) / peak;
    return levels;
}

void UserTable::setHarmonics(int index, const UserFrame& source, const HarmonicLevels& levels) {
    Spectrum bins = analyse(source.data());
    const float peak = strongest(bins), reference = peak > kSilence * kFullSine ? peak : kFullSine;
    for (size_t k = 0; k < levels.size(); ++k) {
        auto& bin = bins[k + 1];
        const float current = std::abs(bin);
        const std::complex<float> phase = current > reference * kSilence ? bin / current : std::complex<float>(0, -1);
        bin = phase * (levels[k] * reference);
        bins[kUserFrameSize - k - 1] = std::conj(bin);
    }
    fft(bins, kUserFrameSize, true);
    for (int i = 0; i < kUserFrameSize; ++i)
        frame(index)[i] = bins[static_cast<size_t>(i)].real();
    normalise(index);
}

bool UserTable::morphEnds() {
    const int last = frames() - 1;
    if (last < 2)
        return false;
    for (int f = 1; f < last; ++f)
        for (int i = 0; i < kUserFrameSize; ++i)
            frame(f)[i] = lerp(frame(0)[i], frame(last)[i], static_cast<float>(f) / static_cast<float>(last));
    return true;
}

void UserTable::cycleFrameCount(int keep) {
    const int count = frames();
    if (count >= kFrames) {
        UserTable single(1);
        std::copy_n(frame(keep), kUserFrameSize, single.frame(0));
        *this = std::move(single);
        return;
    }
    const int target = std::min(count * 2, kFrames);
    UserTable larger(target);
    for (int f = 0; f < target; ++f) {
        const float x = static_cast<float>(f * (count - 1)) / static_cast<float>(target - 1);
        const int lower = std::min(static_cast<int>(x), count - 1), upper = std::min(lower + 1, count - 1);
        for (int i = 0; i < kUserFrameSize; ++i)
            larger.frame(f)[i] = lerp(frame(lower)[i], frame(upper)[i], x - static_cast<float>(lower));
    }
    *this = std::move(larger);
}

std::string UserTable::encode() const {
    std::string text = std::to_string(frames()) + ':';
    text.reserve(text.size() + samples_.size() * 2);
    for (float x : samples_) {
        const auto value = static_cast<size_t>(std::lround(std::clamp(x, -1.0f, 1.0f) * kSampleMax) + kSampleOffset);
        text += kBase64[value >> 6];
        text += kBase64[value & 63];
    }
    return text;
}

std::optional<UserTable> UserTable::decode(std::string_view text) {
    const float count = parseNumber(takeUntil(text, ':'));
    if (!(count >= 1 && count <= kFrames))
        return std::nullopt;
    UserTable table(static_cast<int>(count));
    if (text.size() < table.samples_.size() * 2)
        return std::nullopt;
    const auto& values = base64Values();
    for (size_t i = 0; i < table.samples_.size(); ++i) {
        const int high = values[static_cast<unsigned char>(text[i * 2])],
                  low = values[static_cast<unsigned char>(text[i * 2 + 1])];
        if (high < 0 || low < 0)
            return std::nullopt;
        table.samples_[i] = static_cast<float>(high * 64 + low - kSampleOffset) / kSampleMax;
    }
    return table;
}

std::unique_ptr<Wavetable> UserTable::render() const {
    std::vector<WaveFrame> full(static_cast<size_t>(frames()));
    Spectrum bins(kFrameSize);
    for (int f = 0; f < frames(); ++f) {
        const Spectrum source = analyse(frame(f));
        std::fill(bins.begin(), bins.end(), 0.0f);
        for (size_t k = 1; k < kUserFrameSize / 2; ++k) {
            bins[k] = source[k] * static_cast<float>(kFrameSize / kUserFrameSize);
            bins[kFrameSize - k] = std::conj(bins[k]);
        }
        fft(bins, kFrameSize, true);
        for (size_t i = 0; i < kFrameSize; ++i)
            full[static_cast<size_t>(f)][i] = bins[i].real();
    }
    return std::make_unique<Wavetable>(full);
}

} // namespace elasto
