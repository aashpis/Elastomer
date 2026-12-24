#include "Presets.hpp"
#include "Files.hpp"
#include "Text.hpp"

namespace elasto {
namespace {

constexpr const char* kFileHeader = "ELASTOMER1";

/// Value of the line starting with "<key>=", or an empty view.
std::string_view findLine(std::string_view text, std::string_view key) {
    while (!text.empty()) {
        std::string_view line = takeUntil(text, '\n');
        if (takeUntil(line, '=') == key)
            return trim(line);
    }
    return {};
}

std::string tableKey(size_t slot) {
    return "user" + std::to_string(slot + 1);
}

} // namespace

ParamSet::ParamSet() {
    for (int p = 0; p < kNumParams; ++p)
        (*this)[p] = paramInfo(p).def;
}

void ParamSet::apply(std::string_view text) {
    while (!text.empty()) {
        std::string_view value = takeUntil(text, ';');
        const int param = findParam(trim(takeUntil(value, '=')));
        value = trim(value);
        if (param < 0 || value.empty())
            continue;
        if (selectsTarget(param)) {
            const int target = findParam(value);
            (*this)[param] = target < 0 ? 0.0f : static_cast<float>(ModTargets::get().targetOf(target));
        } else {
            (*this)[param] = sanitise(param, parseNumber(value));
        }
    }
}

std::string ParamSet::toText() const {
    std::string text;
    for (int p = 0; p < kNumParams; ++p) {
        text += paramInfo(p).key;
        text += '=';
        if (selectsTarget(p)) {
            const int target = ModTargets::get().paramOf(static_cast<int>((*this)[p]));
            text += target < 0 ? "none" : paramInfo(target).key;
        } else {
            text += formatNumber((*this)[p], 3);
        }
        text += ';';
    }
    return text;
}

int findFactoryPreset(std::string_view name) {
    const auto& presets = factoryPresets();
    for (size_t i = 0; i < presets.size(); ++i)
        if (name == presets[i].name)
            return static_cast<int>(i);
    return -1;
}

std::optional<PresetFile> PresetFile::load(const std::string& path, std::string& error) {
    constexpr size_t kMaxBytes = 2u << 20;
    const std::optional<std::string> text = files::read(path, kMaxBytes);
    if (!text) {
        error = "Could not open that file";
        return std::nullopt;
    }
    if (text->compare(0, std::string_view(kFileHeader).size(), kFileHeader) != 0) {
        error = "That isn't an Elastomer preset";
        return std::nullopt;
    }
    PresetFile file;
    file.params.apply(findLine(*text, "params"));
    file.pattern = Pattern::parse(findLine(*text, "pattern"));
    for (size_t i = 0; i < file.tables.size(); ++i)
        if (const auto table = UserTable::decode(findLine(*text, tableKey(i))))
            file.tables[i] = *table;
    return file;
}

bool PresetFile::save(const std::string& path, std::string& error) const {
    std::string text =
        std::string(kFileHeader) + "\nparams=" + params.toText() + "\npattern=" + pattern.toText() + '\n';
    for (size_t i = 0; i < tables.size(); ++i)
        text += tableKey(i) + '=' + tables[i].encode() + '\n';
    if (files::write(path, text))
        return true;
    error = "Could not save there";
    return false;
}

} // namespace elasto
