#include "WavFile.hpp"
#include "Files.hpp"
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>

namespace elasto {
namespace {

constexpr size_t kMaxBytes = 64u << 20;
constexpr size_t kMinSamples = 16;
constexpr int kPcm = 1, kFloat = 3, kExtensible = 0xFFFE;

/// Bounds-checked little-endian access; reading past the end yields zeros.
class Bytes {
public:
    explicit Bytes(const std::string& data) : data_(data) {}

    size_t size() const { return data_.size(); }

    uint32_t u8(size_t at) const { return at < data_.size() ? static_cast<unsigned char>(data_[at]) : 0u; }

    uint32_t u16(size_t at) const { return u8(at) | u8(at + 1) << 8; }

    uint32_t u32(size_t at) const { return u16(at) | u16(at + 2) << 16; }

    bool tag(size_t at, const char* name) const { return data_.compare(at, 4, name) == 0; }

private:
    const std::string& data_;
};

struct Format {
    int encoding = 0;
    size_t channels = 0;
    size_t bytesPerSample = 0;
    size_t dataStart = 0, dataSize = 0;

    bool supported() const {
        const bool integer = encoding == kPcm && bytesPerSample >= 1 && bytesPerSample <= 4;
        return dataStart > 0 && channels > 0 && (integer || (encoding == kFloat && bytesPerSample == 4));
    }
};

Format readFormat(const Bytes& bytes) {
    Format format;
    for (size_t at = 12; at + 8 <= bytes.size();) {
        const size_t size = bytes.u32(at + 4), body = at + 8;
        if (bytes.tag(at, "fmt ")) {
            format.encoding = static_cast<int>(bytes.u16(body));
            format.channels = bytes.u16(body + 2);
            const uint32_t bits = bytes.u16(body + 14);
            format.bytesPerSample = bits % 8 == 0 ? bits / 8 : 0; // 0: unsupported
            if (format.encoding == kExtensible)
                format.encoding = static_cast<int>(bytes.u16(body + 24));
        } else if (bytes.tag(at, "data")) {
            format.dataStart = body;
            format.dataSize = std::min(size, bytes.size() - body);
            break;
        }
        at = body + size + (size & 1); // chunks are padded to an even length
    }
    return format;
}

float readSample(const Bytes& bytes, size_t at, const Format& format) {
    if (format.encoding == kFloat) {
        const uint32_t raw = bytes.u32(at);
        float value;
        std::memcpy(&value, &raw, sizeof value);
        return std::isfinite(value) ? value : 0.0f;
    }
    if (format.bytesPerSample == 1) // the only unsigned integer format
        return (static_cast<float>(bytes.u8(at)) - 128.0f) / 128.0f;
    uint32_t raw = 0;
    for (size_t k = 0; k < format.bytesPerSample; ++k)
        raw |= bytes.u8(at + k) << (8 * (4 - format.bytesPerSample + k));
    return static_cast<float>(static_cast<int32_t>(raw)) / 2147483648.0f;
}

} // namespace

std::optional<std::vector<float>> readWav(const std::string& path, std::string& error) {
    const auto content = files::read(path, kMaxBytes);
    if (!content) {
        error = "Could not open that file";
        return std::nullopt;
    }
    const Bytes bytes(*content);
    if (bytes.size() < 12 || !bytes.tag(0, "RIFF") || !bytes.tag(8, "WAVE")) {
        error = "That isn't a WAV file";
        return std::nullopt;
    }
    const Format format = readFormat(bytes);
    if (!format.supported()) {
        error = "That WAV format isn't supported. Use 16, 24 or 32 bits";
        return std::nullopt;
    }
    const size_t stride = format.bytesPerSample * format.channels, count = format.dataSize / stride;
    if (count < kMinSamples) {
        error = "That WAV is too short";
        return std::nullopt;
    }
    std::vector<float> samples(count);
    for (size_t i = 0; i < count; ++i)
        samples[i] = readSample(bytes, format.dataStart + i * stride, format);
    return samples;
}

} // namespace elasto
