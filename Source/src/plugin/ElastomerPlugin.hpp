/**
 * @file ElastomerPlugin.hpp
 * @brief Adapter between the DPF plugin framework and the Engine.
 */
#pragma once
#include "DistrhoPlugin.hpp"
#include "dsp/Engine.hpp"

START_NAMESPACE_DISTRHO

class ElastomerPlugin final : public Plugin {
public:
    ElastomerPlugin();

    /// For display only, see Telemetry.
    const elasto::Telemetry& telemetry() const { return engine_.telemetry(); }

protected:
    // ---- information
    const char* getLabel() const override { return "Elastomer"; }

    const char* getDescription() const override {
        return "Elastic wavetable synthesizer with per-step parameter locks";
    }

    const char* getMaker() const override { return "Elastomer Audio"; }

    const char* getLicense() const override { return "MIT"; }

    uint32_t getVersion() const override { return d_version(1, 1, 0); }

    // ---- parameters and state
    void initParameter(uint32_t index, Parameter& parameter) override;
    void initState(uint32_t index, State& state) override;

    float getParameterValue(uint32_t index) const override { return engine_.getParam(static_cast<int>(index)); }

    void setParameterValue(uint32_t index, float value) override { engine_.setParam(static_cast<int>(index), value); }

    void setState(const char* key, const char* value) override;

    // ---- audio
    void activate() override { engine_.reset(); }

    void sampleRateChanged(double rate) override { engine_.prepare(rate); }

    void run(const float** inputs, float** outputs, uint32_t frames, const MidiEvent* events,
             uint32_t eventCount) override;

private:
    elasto::Transport readTransport() const;
    void handleMidi(const MidiEvent& event);

    elasto::Engine engine_;

    DISTRHO_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(ElastomerPlugin)
};

END_NAMESPACE_DISTRHO
