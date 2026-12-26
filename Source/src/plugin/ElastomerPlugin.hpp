/**
 * @file ElastomerPlugin.hpp
 * @brief Adapter between the DPF plugin framework and the Engine.
 */
#pragma once
#include "DistrhoPlugin.hpp"
#include "core/Sequence.hpp"
#include "dsp/Engine.hpp"
#include <array>
#include <memory>
#include <mutex>

START_NAMESPACE_DISTRHO

class ElastomerPlugin final : public Plugin {
public:
    ElastomerPlugin();

    /// What the interface shares with the engine without going through the host.
    elasto::LiveState& live() { return engine_.live(); }

protected:
    // ---- information
    const char* getLabel() const override { return "Elastomer"; }

    const char* getDescription() const override {
        return "Elastic wavetable synthesizer with per-step parameter locks";
    }

    const char* getMaker() const override { return "Elastomer Audio"; }

    const char* getLicense() const override { return "MIT"; }

    uint32_t getVersion() const override { return d_version(1, 4, 0); }

    // ---- parameters and state
    void initParameter(uint32_t index, Parameter& parameter) override;
    void initState(uint32_t index, State& state) override;

    float getParameterValue(uint32_t index) const override { return engine_.getParam(static_cast<int>(index)); }

    void setParameterValue(uint32_t index, float value) override { engine_.setParam(static_cast<int>(index), value); }

    void setState(const char* key, const char* value) override;
    String getState(const char* key) const override;

    // ---- audio
    void activate() override { engine_.reset(); }

    void sampleRateChanged(double rate) override { engine_.prepare(rate); }

    void run(const float** inputs, float** outputs, uint32_t frames, const MidiEvent* events,
             uint32_t eventCount) override;

private:
    /// Brings the parts of the bank up to date that change in the engine: the current sequence and all sounds.
    void refreshBank() const;

    /// Passes parts of a sequence on to the engine. `parts` are bits of Sequence::Part.
    void sendToEngine(int slot, unsigned parts);

    void sendSong(); ///< the arrangement

    elasto::Transport readTransport() const;
    void handleMidi(const MidiEvent& event);

    elasto::Engine engine_;

    mutable std::mutex bankMutex_; ///< hosts save and load from several threads; never taken by the audio thread
    std::unique_ptr<elasto::SequenceBank> bank_ = std::make_unique<elasto::SequenceBank>();
    std::array<std::array<bool, elasto::kUserTables>, elasto::kSequences> drawn_{}; ///< the engine has a drawn table

    DISTRHO_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(ElastomerPlugin)
};

END_NAMESPACE_DISTRHO
