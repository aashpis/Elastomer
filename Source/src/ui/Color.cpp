#include "Color.hpp"
#include <algorithm>
#include <cmath>
#include <cstdio>

namespace elasto::ui {
namespace {

uint8_t toByte(float x) {
    return static_cast<uint8_t>(std::lround(std::clamp(x, 0.0f, 1.0f) * 255.0f));
}

float linear(uint8_t channel) {
    const float x = static_cast<float>(channel) / 255.0f;
    return x <= 0.03928f ? x / 12.92f : std::pow((x + 0.055f) / 1.055f, 2.4f);
}

int hexDigit(char c) {
    if (c >= '0' && c <= '9')
        return c - '0';
    if (c >= 'a' && c <= 'f')
        return c - 'a' + 10;
    if (c >= 'A' && c <= 'F')
        return c - 'A' + 10;
    return -1;
}

} // namespace

Rgb Rgb::fromHsv(Hsv hsv) {
    const float hue = (hsv.h - std::floor(hsv.h)) * 6.0f;
    const auto channel = [&](float offset) {
        const float k = std::fmod(offset + hue, 6.0f);
        return hsv.v - hsv.v * hsv.s * std::clamp(std::min(k, 4.0f - k), 0.0f, 1.0f);
    };
    Rgb c;
    c.r = toByte(channel(5));
    c.g = toByte(channel(3));
    c.b = toByte(channel(1));
    return c;
}

Hsv Rgb::toHsv() const {
    const float red = static_cast<float>(r) / 255, green = static_cast<float>(g) / 255,
                blue = static_cast<float>(b) / 255;
    const float high = std::max({red, green, blue}), low = std::min({red, green, blue}), range = high - low;
    Hsv hsv{0, high > 0 ? range / high : 0, high};
    if (range <= 0)
        return hsv;
    if (high == red)
        hsv.h = (green - blue) / range + (green < blue ? 6.0f : 0.0f);
    else if (high == green)
        hsv.h = (blue - red) / range + 2;
    else
        hsv.h = (red - green) / range + 4;
    hsv.h /= 6;
    return hsv;
}

std::string Rgb::toHex() const {
    char text[8];
    std::snprintf(text, sizeof text, "#%02x%02x%02x", static_cast<unsigned>(r), static_cast<unsigned>(g),
                  static_cast<unsigned>(b));
    return text;
}

std::optional<Rgb> Rgb::fromHex(std::string_view text) {
    if (!text.empty() && text.front() == '#')
        text.remove_prefix(1);
    if (text.size() != 6)
        return std::nullopt;
    uint32_t value = 0;
    for (char c : text) {
        const int digit = hexDigit(c);
        if (digit < 0)
            return std::nullopt;
        value = value * 16 + static_cast<uint32_t>(digit);
    }
    return Rgb(value);
}

Rgb Rgb::mixed(Rgb other, float amount) const {
    const auto blend = [amount](uint8_t a, uint8_t z) {
        return static_cast<uint8_t>(std::lround(static_cast<float>(a) + static_cast<float>(z - a) * amount));
    };
    Rgb c;
    c.r = blend(r, other.r);
    c.g = blend(g, other.g);
    c.b = blend(b, other.b);
    return c;
}

float Rgb::luminance() const {
    return 0.2126f * linear(r) + 0.7152f * linear(g) + 0.0722f * linear(b);
}

float contrast(Rgb a, Rgb b) {
    const float x = a.luminance(), y = b.luminance();
    return (std::max(x, y) + 0.05f) / (std::min(x, y) + 0.05f);
}

Rgb readableOn(Rgb background) {
    const Rgb dark(0x15161c), light(0xffffff);
    // Prefer white on strong colours: it reads better at small sizes than the bare ratio suggests.
    return contrast(light, background) >= 2.8f ? light : dark;
}

} // namespace elasto::ui
