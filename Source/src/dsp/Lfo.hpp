/**
 * @file Lfo.hpp
 * @brief The three per-voice LFOs with triggering, one-shot modes and interlacing.
 */
#pragma once
#include "core/Math.hpp"
#include "core/Params.hpp"
#include <array>

namespace elasto {

inline constexpr int kLfos = 3;

/// Offsets from an LFO's first parameter, p_l1Dest / p_l2Dest / p_l3Dest.
enum LfoField { kLfoTarget, kLfoTrigger, kLfoShape, kLfoMult, kLfoSpeed, kLfoInterlace, kLfoDepth, kLfoFieldCount };

/// Parameter id of a field of LFO `index`.
constexpr int lfoParam(int index, LfoField field) {
    return p_l1Dest + index * kLfoFieldCount + field;
}

enum class LfoTrigger { Free, Trig, Hold, One, Half };
enum class LfoShape { Sine, Tri, TriDown, Saw, SawUp, Square, SquareUp, Exp, ExpUp, Ramp, RampUp, Random };

/// Value of a shape at `phase` (0..1). Exp and Ramp are one-sided so that they can stand in for envelopes.
/// `random` is returned as is for LfoShape::Random.
float lfoValue(LfoShape shape, float phase, float random);

/// Phases of the free-running LFOs, shared by all voices.
class FreeLfoClock {
public:
    float phase(int index) const { return phases_[static_cast<size_t>(index)]; }

    void advance(int index, float cycles);

private:
    std::array<float, kLfos> phases_{};
};

/// LFO state of one voice.
class LfoBank {
public:
    /// Restarts the triggered LFOs at the next tick.
    void restart() { restart_ = true; }

    /**
     * Runs one LFO for `seconds`, reading its settings from the normalised `values`.
     * If `drivesClock` is set the shared free-running phase moves on as well (one voice does this per tick).
     * @return the output, -1..1, before depth is applied
     */
    float tick(int index, const float* values, float seconds, float bpm, FreeLfoClock& clock, bool drivesClock,
               Noise& noise);

    /// Call after all LFOs ran once.
    void endTick() { restart_ = false; }

    float output(int index) const { return state_[static_cast<size_t>(index)].output; }

private:
    struct State {
        float phase = 0, held = 0, gatePhase = 0, random = 0, output = 0;
        bool finished = false;
        Memo gateRate;
    };

    std::array<State, kLfos> state_;
    bool restart_ = false;
};

} // namespace elasto
