/**
 * @file Telemetry.hpp
 * @brief Values the audio thread publishes for display. The interface only reads them, and nothing depends on them.
 *
 * Every field is an independent relaxed atomic: a frame may mix values of two audio blocks, which is invisible.
 */
#pragma once
#include "Lfo.hpp"
#include "core/Params.hpp"
#include <array>
#include <atomic>

namespace elasto {

struct Telemetry {
    static constexpr int kScopeSize = 1024; ///< a power of two

    template <class T>
    using Shared = std::atomic<T>;

    std::array<Shared<float>, kNumParams> values{}; ///< parameters of the lead voice after locks and modulation, 0..1
    std::array<Shared<float>, kLfos> lfos{};
    std::array<Shared<float>, kScopeSize> scope{}; ///< recent output, mono
    Shared<int> scopeHead{0};                      ///< where the next scope sample goes
    Shared<float> peakLeft{0}, peakRight{0};       ///< with a slow fall
    Shared<float> level{0};                        ///< envelope of the lead voice
    Shared<float> bpm{0};
    Shared<bool> hostTempo{false};             ///< the host sets the tempo, not the knob
    Shared<int> step{-1};                      ///< sequencer step being played, or -1
    Shared<int> lockedStep{-1};                ///< the step whose locks are heard, or -1
    Shared<bool> running{false};               ///< the sequencer is playing
    Shared<int> songBlock{-1};                 ///< block of the arrangement being played, or -1
    Shared<int> songRepeat{0};                 ///< of that block, from zero
    Shared<float> songProgress{0};             ///< through that block, 0..1
    Shared<float> compression{0}, limiting{0}; ///< how far the master chain turns the sound down, in dB
    Shared<bool> sounding{false};              ///< at least one voice is active

    template <class T>
    static T read(const Shared<T>& field) {
        return field.load(std::memory_order_relaxed);
    }

    template <class T>
    static void write(Shared<T>& field, T value) {
        field.store(value, std::memory_order_relaxed);
    }
};

} // namespace elasto
