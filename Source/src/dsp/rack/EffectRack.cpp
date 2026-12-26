#include "EffectRack.hpp"
#include <utility>

namespace elasto {
namespace {

/// Stands for an empty slot, so that nobody has to check for null.
class Nothing final : public SlotEffect {
public:
    void prepare(float) override {}

    void reset() override {}

    void process(const StereoChunk&, const KnobValues&, const EffectContext&) override {}

    bool isNothing() const override { return true; }
};

} // namespace

std::unique_ptr<SlotEffect> makeEffect(EffectType type) {
    switch (type) {
    case EffectType::Vowel:
        return makeVowelFilter();
    case EffectType::Shifter:
        return makeFrequencyShifter();
    case EffectType::Comb:
        return makeCombFilter();
    case EffectType::Stutter:
        return makeStutter();
    case EffectType::Chorus:
        return makeChorus();
    case EffectType::Phaser:
        return makePhaser();
    case EffectType::Transient:
        return makeTransientShaper();
    case EffectType::Widener:
        return makeWidener();
    case EffectType::Delay:
        return makeSlotDelay();
    case EffectType::Reverb:
        return makeSlotReverb();
    case EffectType::None:
        break;
    }
    return std::make_unique<Nothing>();
}

void EffectRack::prepare(float sampleRate) {
    sampleRate_.store(sampleRate, std::memory_order_relaxed);
    for (Slot& slot : slots_) {
        slot.box.collect(slot.effect);
        slot.effect->prepare(sampleRate);
    }
    reset();
}

void EffectRack::load(int slot, EffectType type) {
    std::unique_ptr<SlotEffect> effect = makeEffect(type);
    effect->prepare(sampleRate_.load(std::memory_order_relaxed));
    slots_[static_cast<size_t>(slot)].box.publish(std::move(effect));
}

void EffectRack::reset() {
    for (Slot& slot : slots_) {
        slot.fade = slot.amount = 0;
        slot.rests = true;
    }
}

void EffectRack::process(const StereoChunk& audio, const ParamValues& values, const EffectContext& context) {
    for (int i = 0; i < kRackSlots; ++i)
        processSlot(slots_[static_cast<size_t>(i)], i, audio, values, context);
}

void EffectRack::processSlot(Slot& slot, int index, const StereoChunk& audio, const ParamValues& values,
                             const EffectContext& context) {
    constexpr float kFadeSeconds = 0.012f;
    const bool leaving = slot.box.isPending() || !slot.on.load(std::memory_order_relaxed);
    if (slot.fade <= 0 && slot.box.isPending()) {
        slot.box.collect(slot.effect);
        slot.rests = true;
    }
    if (slot.effect->isNothing() || (leaving && slot.fade <= 0)) {
        slot.fade = slot.amount = 0;
        slot.rests = true;
        return;
    }
    if (std::exchange(slot.rests, false))
        slot.effect->reset();

    const float fadeStep = static_cast<float>(audio.samples) / (kFadeSeconds * context.sampleRate);
    slot.fade = std::clamp(slot.fade + (leaving ? -fadeStep : fadeStep), 0.0f, 1.0f);
    if (!slot.box.isPending()) // the knobs are already set for the next effect while this one fades out
        for (int k = 0; k < kSlotKnobs; ++k)
            slot.knobs[static_cast<size_t>(k)] = values[static_cast<size_t>(slotParam(index, k))];

    std::array<std::array<float, kChunk>, 2> dry;
    for (int c = 0; c < 2; ++c)
        std::copy_n(audio.channel(c), audio.samples, dry[static_cast<size_t>(c)].data());
    // It also runs while nothing of it is mixed in. Otherwise its past would be heard when Mix is turned up.
    slot.effect->process(audio, slot.knobs, context);

    const float from = slot.amount, to = slot.fade * slot.knobs[kMixKnob];
    const float step = (to - from) / static_cast<float>(audio.samples);
    slot.amount = to;
    for (int c = 0; c < 2; ++c) {
        float* const x = audio.channel(c);
        const float* const clean = dry[static_cast<size_t>(c)].data();
        for (int i = 0; i < audio.samples; ++i)
            x[i] = lerp(clean[i], x[i], from + step * static_cast<float>(i + 1));
    }
}

} // namespace elasto
