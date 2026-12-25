#include "Pattern.hpp"
#include "Text.hpp"
#include <algorithm>

namespace elasto {
namespace {

int takeInt(std::string_view& rest, int fallback, int low, int high) {
    const std::string_view field = trim(takeUntil(rest, ','));
    if (field.empty())
        return fallback;
    const float value = std::clamp(parseNumber(field), static_cast<float>(low), static_cast<float>(high));
    return static_cast<int>(value);
}

Step parseStep(std::string_view text) {
    Step step;
    std::string_view head = takeUntil(text, ';');
    step.trigger = takeInt(head, 0, 0, 1) != 0;
    step.note = takeInt(head, 0, -kMaxStepNote, kMaxStepNote);
    step.velocity = takeInt(head, 100, 1, 127);
    step.gate = takeInt(head, 50, 1, 100);
    step.slide = takeInt(head, 0, 0, 1) != 0;
    step.rolls = takeInt(head, 1, 1, kMaxRolls);
    while (!text.empty()) {
        std::string_view value = takeUntil(text, ';');
        const int param = findParam(trim(takeUntil(value, '=')));
        if (param >= 0 && paramInfo(param).canLock())
            step.locks.set(param, toNorm(param, parseNumber(value)));
    }
    return step;
}

} // namespace

int LockRow::count() const {
    return static_cast<int>(std::count_if(values_.begin(), values_.end(), [](float v) { return v > kUnlocked; }));
}

Pattern Pattern::parse(std::string_view text) {
    Pattern pattern;
    for (int i = 0; i < kSteps && !text.empty(); ++i)
        pattern[i] = parseStep(takeUntil(text, '|'));
    return pattern;
}

std::string Pattern::toText() const {
    int count = kSteps;
    while (count > 0 && (*this)[count - 1].isUntouched())
        --count;
    std::string text;
    for (int i = 0; i < count; ++i) {
        const Step& s = (*this)[i];
        if (i > 0)
            text += '|';
        text += (s.trigger ? "1," : "0,") + std::to_string(s.note) + ',' + std::to_string(s.velocity) + ',' +
                std::to_string(s.gate) + (s.slide ? ",1," : ",0,") + std::to_string(s.rolls);
        for (int p = 0; p < kNumParams; ++p)
            if (s.locks.has(p))
                text += std::string(";") + paramInfo(p).key + '=' + formatNumber(fromNorm(p, s.locks.at(p)), 2);
    }
    return text;
}

int Pattern::firstTrigger() const {
    return static_cast<int>(std::find_if(steps_.begin(), steps_.end(), [](const Step& s) { return s.trigger; }) -
                            steps_.begin());
}

bool Pattern::isEmpty() const {
    return std::none_of(steps_.begin(), steps_.end(), [](const Step& s) { return s.isActive(); });
}

} // namespace elasto
