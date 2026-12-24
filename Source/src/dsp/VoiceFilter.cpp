#include "VoiceFilter.hpp"

namespace elasto {

namespace {
/// In steep mode only the second stage carries the resonance; this is the damping of the first.
constexpr float kFirstStageDamping = 1.3f;
} // namespace

template <bool kSteep, class T, class Load, class Store>
void VoiceFilter::run(Stages<T>& state, int samples, Load&& load, Store&& store) const {
    Stages<T> s = state; // a local copy stays in registers
    for (int i = 0; i < samples; ++i) {
        const float highG = highPass.at(i), lowG = lowPass.at(i);
        const Svf::Coefficients high(highG, highPassDamping.at(i)), low(lowG, lowPassDamping.at(i));
        T x = load(i);
        if constexpr (kSteep)
            x = s.high[0].tick(x, {highG, kFirstStageDamping}).high;
        x = s.high[1].tick(x, high).high;
        if constexpr (kSteep)
            x = s.low[0].tick(x, {lowG, kFirstStageDamping}).low;
        store(i, s.low[1].tick(x, low).low);
    }
    state = s;
}

void VoiceFilter::switchToStereo() {
    for (size_t i = 0; i < 2; ++i) {
        stereo_.high[i].copyFrom(mono_.high[i]);
        stereo_.low[i].copyFrom(mono_.low[i]);
    }
}

void VoiceFilter::process(float* left, float* right, int samples, bool steep) {
    if (right == nullptr) {
        const auto load = [=](int i) { return left[i]; };
        const auto store = [=](int i, float x) { left[i] = x; };
        steep ? run<true>(mono_, samples, load, store) : run<false>(mono_, samples, load, store);
        return;
    }
    const auto load = [=](int i) { return makePair(left[i], right[i]); };
    const auto store = [=](int i, Pair x) {
        left[i] = x[0];
        right[i] = x[1];
    };
    steep ? run<true>(stereo_, samples, load, store) : run<false>(stereo_, samples, load, store);
}

} // namespace elasto
