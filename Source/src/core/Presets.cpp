#include "Presets.hpp"
#include "Text.hpp"

namespace elasto {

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

} // namespace elasto
