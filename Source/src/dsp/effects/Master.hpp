/**
 * @file Master.hpp
 * @brief The master chain: equalizer, compressor and limiter for everything the instrument plays.
 *
 * Unlike the effects of a sound, the master chain belongs to the instrument: its settings are the same for every
 * sequence and are neither locked nor modulated. A part that is switched off passes the audio on unchanged, bit by bit.
 */
#pragma once
#include "../Voice.hpp"
#include "Effects.hpp"

namespace elasto {

/// Low shelf, bell and high shelf.
class MasterEq {
public:
    static constexpr int kBands = 3;

    struct Band {
        float hz, gainDb;
    };

    using Bands = std::array<Band, kBands>;

    void reset() { *this = {}; }

    void process(const StereoChunk& audio, bool on, const Bands& bands, float sampleRate);

    /// How much the three bands together change a frequency, in dB. For display.
    static float responseDb(const Bands& bands, float hz, float sampleRate = 48000);

private:
    std::array<StereoSvf, kBands> filters_;
    std::array<float, kBands> gainDb_{}, hz_{{100, 1000, 8000}};
    bool active_ = false;
};

/// Feed-forward compressor that treats both channels alike.
class MasterCompressor {
public:
    struct Settings {
        float thresholdDb, ratio, attack, release; ///< times in seconds
        float gainDb, mix;
    };

    void reset() { *this = {}; }

    void process(const StereoChunk& audio, bool on, const Settings& settings, float sampleRate);

    float reductionDb() const { return reduction_; }

    /// Output level for an input level, both in dB, without the make-up gain.
    static float curveDb(float inputDb, float thresholdDb, float ratio);

private:
    float reduction_ = 0, gain_ = 1;
    float blend_ = 0; ///< fades the compressor in and out when it is switched
    Memo attack_, release_;
};

/**
 * Keeps every sample below the ceiling.
 *
 * It reacts within the same sample instead of looking ahead, so it adds no delay and the host has nothing to
 * compensate. The gain is held for longer than half a cycle of a low bass note before it recovers, which keeps
 * sustained sounds free of distortion.
 */
class Limiter {
public:
    void reset() { *this = {}; }

    void process(const StereoChunk& audio, bool on, float gainDb, float ceilingDb, float release, float sampleRate);

    float reductionDb() const { return reduction_; } ///< largest one in the last chunk

private:
    float gain_ = 1, drive_ = 1, ceiling_ = 1, reduction_ = 0;
    int hold_ = 0;
    float blend_ = 0; ///< fades the limiter in and out when it is switched
    Memo driveGain_, ceilingGain_, release_;
};

class MasterChain {
public:
    void reset();

    /// @param knobs normalised parameters of the instrument
    void process(const StereoChunk& audio, const ParamValues& knobs, float sampleRate);

    float compressionDb() const { return compressor_.reductionDb(); }

    float limitingDb() const { return limiter_.reductionDb(); }

private:
    MasterEq eq_;
    MasterCompressor compressor_;
    Limiter limiter_;
};

/// Equalizer settings from normalised parameters, looked up with `at(param)`.
template <class F>
MasterEq::Bands masterEqBands(F&& at) {
    const auto gain = [&](int param) { return toBipolar(at(param)) * units::kMasterEqDb; };
    return {{{units::cutoffHz(at(p_mLowF)), gain(p_mLowG)},
             {units::cutoffHz(at(p_mMidF)), gain(p_mMidG)},
             {units::cutoffHz(at(p_mHighF)), gain(p_mHighG)}}};
}

} // namespace elasto
