#pragma once
#include "DistrhoPlugin.hpp"
#include "Engine.hpp"
START_NAMESPACE_DISTRHO
class ElastomerPlugin : public Plugin {
public:
    ElastomerPlugin();
    elasto::Engine engine;
protected:
    const char* getLabel() const override { return "Elastomer"; }
    const char* getDescription() const override { return "Elastic wavetable synthesizer with per-step parameter locks"; }
    const char* getMaker() const override { return "Elastomer Audio"; }
    const char* getLicense() const override { return "MIT"; }
    uint32_t getVersion() const override { return d_version(1, 0, 0); }
    void initParameter(uint32_t index, Parameter& p) override;
    void initState(uint32_t index, State& s) override;
    float getParameterValue(uint32_t i) const override { return engine.getParam((int)i); }
    void setParameterValue(uint32_t i, float v) override { engine.setParam((int)i, v); }
    void setState(const char* key, const char* value) override;
    void activate() override { engine.reset(); }
    void sampleRateChanged(double r) override { engine.prepare(r); }
    void run(const float**, float** out, uint32_t frames, const MidiEvent* ev, uint32_t n) override;
private:
    DISTRHO_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(ElastomerPlugin)
};
END_NAMESPACE_DISTRHO
