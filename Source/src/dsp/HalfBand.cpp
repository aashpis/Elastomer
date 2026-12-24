#include "HalfBand.hpp"

namespace elasto::halfband {

const std::array<float, kTaps>& taps() {
    static const std::array<float, kTaps> table = [] {
        constexpr double pi = 3.14159265358979;
        constexpr int half = kTaps / 2;
        std::array<double, half> side{};
        double sum = 0;
        for (int i = 0; i < half; ++i) {
            const int k = 2 * i + 1; // distance from the centre in high-rate samples
            const double x = pi * k / 2;
            const double window = 0.42 + 0.5 * std::cos(pi * k / kTaps) + 0.08 * std::cos(2 * pi * k / kTaps);
            side[static_cast<size_t>(i)] = std::sin(x) / x * 0.5 * window;
            sum += 2 * side[static_cast<size_t>(i)];
        }
        std::array<float, kTaps> t{};
        for (int i = 0; i < half; ++i) {
            const auto value = static_cast<float>(static_cast<float>(side[static_cast<size_t>(i)]) * (0.5 / sum));
            t[static_cast<size_t>(half + i)] = value;
            t[static_cast<size_t>(half - 1 - i)] = value;
        }
        return t;
    }();
    return table;
}

} // namespace elasto::halfband
