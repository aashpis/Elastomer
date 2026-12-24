#include "Effects.hpp"

namespace elasto {
namespace {

struct Material {
    float ratios[10]; ///< partials relative to the fundamental
    float levels[10];
    float seconds; ///< ring time in the middle of the knob
    float damping; ///< how much faster the upper partials die
};

constexpr Material kMaterials[] = {
    // a slightly stiff rubber cord that dies fast
    {{1, 2.02f, 3.08f, 4.2f, 5.38f, 6.6f, 7.9f, 9.3f, 10.8f, 12.4f},
     {1, .9f, .7f, .55f, .42f, .32f, .25f, .2f, .16f, .12f},
     0.10f,
     0.75f},
    // a plastic tube closed at one end: odd partials
    {{1, 3.01f, 5.04f, 7.1f, 9.2f, 11.3f, 13.5f, 15.8f, 18.1f, 20.5f},
     {1, .95f, .8f, .7f, .6f, .5f, .42f, .36f, .3f, .26f},
     0.22f,
     0.35f},
    // the rim of a wine glass
    {{1, 2.32f, 4.25f, 6.63f, 9.38f, 12.2f, 15.6f, 19.1f, 23.0f, 27.2f},
     {.55f, 1, .95f, .8f, .65f, .5f, .4f, .32f, .26f, .2f},
     1.6f,
     0.10f},
    // a free metal bar with some plate modes in between
    {{1, 1.58f, 2.756f, 3.9f, 5.404f, 7.1f, 8.933f, 11.2f, 13.34f, 18.64f},
     {.28f, .5f, .85f, 1, .95f, 1, .8f, .75f, .6f, .5f},
     2.4f,
     0.12f},
    // a drum head
    {{1, 1.594f, 2.136f, 2.296f, 2.653f, 2.918f, 3.156f, 3.501f, 3.6f, 4.06f},
     {1, .8f, .7f, .6f, .5f, .45f, .4f, .35f, .3f, .28f},
     0.35f,
     0.30f},
};

constexpr float kOwnSide = 0.4f; ///< share of every partial that stays on its own side; the rest alternates
constexpr float kNoDenormals = 1e-20f;

} // namespace

void Body::reset() {
    y1_ = y2_ = {};
    hz_ = -1; // forces a retune
    lastMix_ = 0;
}

void Body::tune(int material, float hz, float ring, float sampleRate) {
    if (material == material_ && std::fabs(hz - hz_) < 0.01f && std::fabs(ring - ring_) < 0.0005f)
        return;
    material_ = material;
    hz_ = hz;
    ring_ = ring;
    const Material& m = kMaterials[material];
    for (size_t k = 0; k < kModes; ++k) {
        const float partial = hz * m.ratios[k];
        if (partial > sampleRate * 0.45f) {
            gain_[k] = a1_[k] = a2_[k] = 0;
            continue;
        }
        const float seconds = m.seconds * std::pow(12.0f, toBipolar(ring)) / (1 + m.damping * static_cast<float>(k));
        const float radius = std::exp(-6.9f / (seconds * sampleRate)), angle = kTau * partial / sampleRate;
        a1_[k] = 2 * radius * std::cos(angle);
        a2_[k] = -radius * radius;
        const float loudness = std::pow(1 - radius, 0.72f) * std::sin(angle) * (2.0f / std::sqrt(angle + 0.02f));
        gain_[k] = 1.4f * 0.26f * loudness * m.levels[k];
    }
}

inline float Body::resonate(int channel, float x, float& toOther) {
    Lanes &y1 = y1_[static_cast<size_t>(channel)], &y2 = y2_[static_cast<size_t>(channel)];
    float even[4] = {}, odd[4] = {};
    for (size_t k = 0; k < kLanes; ++k) {
        const float y = gain_[k] * x + a1_[k] * y1[k] + a2_[k] * y2[k] + kNoDenormals;
        y2[k] = y1[k];
        y1[k] = y;
    }
    for (size_t k = 0; k < kModes; k += 2) {
        even[(k / 2) & 3] += y1[k];
        odd[(k / 2) & 3] += y1[k + 1];
    }
    const float evens = even[0] + even[1] + even[2] + even[3], odds = odd[0] + odd[1] + odd[2] + odd[3];
    toOther += odds;
    return evens + kOwnSide * (evens + odds);
}

void Body::process(const StereoChunk& audio, float mix, int material, float hz, float ring, float sampleRate) {
    constexpr float kOff = 0.001f, kWetGain = 1.5f;
    const float from = lastMix_;
    lastMix_ = mix;
    if (mix <= kOff && from <= kOff)
        return;
    tune(material, hz, ring, sampleRate);
    const float step = (mix - from) / static_cast<float>(audio.samples);
    for (int i = 0; i < audio.samples; ++i) {
        const float m = from + step * static_cast<float>(i + 1);
        float left = 0, right = 0;
        left += resonate(0, audio.left[i], right);
        right += resonate(1, audio.right[i], left);
        audio.left[i] += (fastTanh(left) * kWetGain - audio.left[i]) * m;
        audio.right[i] += (fastTanh(right) * kWetGain - audio.right[i]) * m;
    }
}

} // namespace elasto
