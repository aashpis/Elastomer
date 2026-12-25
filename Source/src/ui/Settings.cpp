#include "Settings.hpp"
#include "core/Files.hpp"
#include "core/Params.hpp"
#include "core/Text.hpp"
#include <algorithm>

namespace elasto::ui {
namespace {

constexpr std::string_view kLightPrefix = "light.", kDarkPrefix = "dark.";

void readColor(Palette& palette, std::string_view name, std::string_view value) {
    const auto color = Rgb::fromHex(value);
    if (!color)
        return;
    for (size_t i = 0; i < kRoles; ++i)
        if (name == roleInfo(static_cast<Role>(i)).key)
            palette.colors[i] = *color;
}

void writeColors(std::string& text, std::string_view prefix, const Palette& palette) {
    for (size_t i = 0; i < kRoles; ++i)
        text += std::string(prefix) + roleInfo(static_cast<Role>(i)).key + '=' + palette.colors[i].toHex() + '\n';
}

int readInt(std::string_view value, int low, int high) {
    return static_cast<int>(std::clamp(parseNumber(value), static_cast<float>(low), static_cast<float>(high)));
}

bool startsWith(std::string_view text, std::string_view prefix) {
    return text.substr(0, prefix.size()) == prefix;
}

} // namespace

Settings Settings::parse(std::string_view text) {
    Settings s;
    while (!text.empty()) {
        std::string_view value = takeUntil(text, '\n');
        const std::string_view key = trim(takeUntil(value, '='));
        value = trim(value);
        const bool on = value == "1";
        if (startsWith(key, kLightPrefix))
            readColor(s.light, key.substr(kLightPrefix.size()), value);
        else if (startsWith(key, kDarkPrefix))
            readColor(s.night, key.substr(kDarkPrefix.size()), value);
        else if (key == "dark")
            s.dark = on;
        else if (key == "tooltips")
            s.tooltips = on;
        else if (key == "keyboard")
            s.keyboard = on;
        else if (key == "reducedAnimation")
            s.animation = on ? Animation::Reduced : Animation::Smooth;
        else if (key == "scalingNoticeDismissed")
            s.scalingNoticeDismissed = on;
        else if (key == "textSize")
            s.textSize = readInt(value, kMinTextSize, kMaxTextSize);
        else if (key == "width")
            s.width = readInt(value, kMinWidth, 5000);
        else if (key == "height")
            s.height = readInt(value, kMinHeight, 4000);
    }
    return s;
}

std::string Settings::toText() const {
    std::string text;
    const auto add = [&text](const char* key, int value) {
        text += std::string(key) + '=' + std::to_string(value) + '\n';
    };
    add("dark", dark);
    add("textSize", textSize);
    add("tooltips", tooltips);
    add("keyboard", keyboard);
    add("reducedAnimation", animation == Animation::Reduced);
    add("scalingNoticeDismissed", scalingNoticeDismissed);
    add("width", width);
    add("height", height);
    writeColors(text, kLightPrefix, light);
    writeColors(text, kDarkPrefix, night);
    return text;
}

std::string Settings::filePath() {
    const std::string folder = files::settingsFolder();
    return folder.empty() ? folder : folder + "/interface.txt";
}

Settings Settings::load() {
    const std::string path = filePath();
    const auto text = path.empty() ? std::nullopt : files::read(path, 1u << 16);
    return text ? parse(*text) : Settings();
}

bool Settings::save() const {
    const std::string path = filePath();
    return !path.empty() && files::write(path, toText());
}

} // namespace elasto::ui
