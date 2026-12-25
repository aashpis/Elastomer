#include "Lfo.hpp"

namespace elasto {

float lfoValue(LfoShape shape, float p, float random) {
    const auto triangle = [p] { return p < .25f ? 4 * p : p < .75f ? 2 - 4 * p : 4 * p - 4; };
    switch (shape) {
    case LfoShape::Sine:
        return std::sin(kTau * p);
    case LfoShape::Tri:
        return triangle();
    case LfoShape::TriDown:
        return -triangle();
    case LfoShape::Saw:
        return 1 - 2 * p;
    case LfoShape::SawUp:
        return 2 * p - 1;
    case LfoShape::Square:
        return p < .5f ? 1.f : -1.f;
    case LfoShape::SquareUp:
        return p < .5f ? -1.f : 1.f;
    case LfoShape::Exp:
        return std::exp(-5 * p);
    case LfoShape::ExpUp:
        return -std::exp(-5 * p);
    case LfoShape::Ramp:
        return 1 - p;
    case LfoShape::RampUp:
        return p - 1;
    case LfoShape::Random:
        break;
    }
    return random;
}

void FreeLfoClock::advance(int index, float cycles) {
    float& phase = phases_[static_cast<size_t>(index)];
    phase = wrap01(phase + cycles);
}

float LfoBank::tick(int index, const float* values, float seconds, float bpm, FreeLfoClock& clock, bool drivesClock,
                    Noise& noise) {
    constexpr float kInterlaceOff = 0.002f;
    State& s = state_[static_cast<size_t>(index)];
    const auto choice = [&](LfoField field) {
        return stepIndex(lfoParam(index, field), values[lfoParam(index, field)]);
    };
    const auto amount = [&](LfoField field) { return std::clamp(values[lfoParam(index, field)], 0.0f, 1.0f); };

    const auto trigger = static_cast<LfoTrigger>(choice(kLfoTrigger));
    const auto shape = static_cast<LfoShape>(choice(kLfoShape));
    const float barsPerSecond = bpm / 240.0f;
    const float cyclesPerBar = amount(kLfoSpeed) * 127.0f * static_cast<float>(1 << choice(kLfoMult)) / 128.0f;
    const float cycles = cyclesPerBar * barsPerSecond * seconds;

    if (drivesClock)
        clock.advance(index, cycles);

    if (restart_) {
        s.phase = s.gatePhase = 0;
        s.finished = false;
        s.random = noise();
        if (trigger == LfoTrigger::Hold)
            s.held = shape == LfoShape::Random ? noise() : lfoValue(shape, clock.phase(index), 0);
    } else if (!s.finished) {
        s.phase += cycles;
        const float end = trigger == LfoTrigger::Half ? 0.5f : 1.0f;
        if (trigger >= LfoTrigger::One && s.phase >= end) {
            s.phase = end - 1e-4f;
            s.finished = true;
        } else if (s.phase >= 1.0f) {
            s.phase = wrap01(s.phase);
            s.random = noise();
        }
    }

    float value = s.held;
    if (trigger != LfoTrigger::Hold) {
        const bool free = trigger == LfoTrigger::Free;
        const float phase = free ? clock.phase(index) : s.phase;
        if (free && shape == LfoShape::Random && phase < cycles)
            s.random = noise(); // the shared clock just wrapped around
        value = lfoValue(shape, phase, s.random);
    }

    const float interlace = amount(kLfoInterlace);
    if (interlace > kInterlaceOff) {
        s.gatePhase =
            wrap01(s.gatePhase + s.gateRate(interlace, [](float n) { return 1.5f * std::pow(60.0f, n); }) * seconds);
        if (s.gatePhase > 0.5f)
            value = 0;
    }
    return s.output = value;
}

} // namespace elasto
