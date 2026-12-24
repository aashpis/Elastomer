#include "ElastomerPlugin.hpp"
#if defined(__SSE__) || defined(_M_X64)
# include <xmmintrin.h>
#endif
using namespace elasto;
START_NAMESPACE_DISTRHO

static const char* const kStateKeys[4] = { "pattern", "user1", "user2", "name" };

ElastomerPlugin::ElastomerPlugin() : Plugin(kNumParams, 0, 4) { engine.prepare(getSampleRate()); }

void ElastomerPlugin::initParameter(uint32_t i, Parameter& p) {
    const ParamInfo& d = kParams[i];
    p.hints = kParameterIsAutomatable; p.name = d.name; p.shortName = d.label; p.symbol = d.key; p.ranges.min = d.min; p.ranges.max = d.max; p.ranges.def = d.def;
    if (d.kind == E) {
        p.hints |= kParameterIsInteger; const int n = (int)d.max + 1; ParameterEnumerationValue* v = new ParameterEnumerationValue[n];
        for (int k = 0; k < n; ++k) { v[k].value = (float)k; v[k].label = d.names[k]; }
        p.enumValues.count = (uint8_t)n; p.enumValues.restrictedMode = true; p.enumValues.values = v;
    } else if (d.kind == I) {
        p.hints |= kParameterIsInteger;
    }
}
void ElastomerPlugin::initState(uint32_t i, State& s) { s.key = kStateKeys[i]; s.label = kStateKeys[i]; s.defaultValue = ""; }

void ElastomerPlugin::setState(const char* key, const char* value) {
    if (!std::strcmp(key, "pattern")) { std::unique_ptr<Pattern> p(new Pattern); p->parse(value); engine.setPattern(std::move(p)); }
    else if (!std::strncmp(key, "user", 4) && (key[4] == '1' || key[4] == '2')) { UserTable t; if (t.decode(value) || !*value) engine.setUser(key[4] - '1', t.render()); }
}

void ElastomerPlugin::run(const float**, float** out, uint32_t frames, const MidiEvent* ev, uint32_t n) {
#if defined(__SSE__) || defined(_M_X64)
    const unsigned int csr = _mm_getcsr(); _mm_setcsr(csr | 0x8040);      // flush denormals for this call only
#endif
    Transport tp; const TimePosition& t = getTimePosition(); tp.playing = t.playing;
    if (t.bbt.valid) { tp.bpm = t.bbt.beatsPerMinute; const double q = 4.0 / (t.bbt.beatType > 0 ? t.bbt.beatType : 4); tp.beat = ((t.bbt.bar - 1) * (double)t.bbt.beatsPerBar + (t.bbt.beat - 1) + (t.bbt.ticksPerBeat > 0 ? t.bbt.tick / t.bbt.ticksPerBeat : 0)) * q; }
    uint32_t pos = 0; const double bps = (tp.bpm > 1 ? tp.bpm : 0) / 60.0 / getSampleRate();
    auto until = [&](uint32_t end) { if (end > frames) end = frames; if (end > pos) { engine.process(out[0] + pos, out[1] + pos, (int)(end - pos), tp); tp.beat += (end - pos) * bps; pos = end; } };
    for (uint32_t i = 0; i < n; ++i) {
        if (ev[i].size < 1 || ev[i].size > MidiEvent::kDataSize) continue; until(ev[i].frame); const uint8_t* d = ev[i].data; const uint8_t st = d[0] & 0xF0;
        if (st == 0x90 && ev[i].size >= 3 && d[2] > 0) engine.noteOn(d[1] & 127, d[2] & 127);
        else if ((st == 0x80 || st == 0x90) && ev[i].size >= 3) engine.noteOff(d[1] & 127);
        else if (st == 0xE0 && ev[i].size >= 3) engine.pitchBend((float)(((d[2] & 127) << 7 | (d[1] & 127)) - 8192) / 8192.0f);
        else if (st == 0xB0 && ev[i].size >= 3) { if (d[1] == 1) engine.modWheel((d[2] & 127) / 127.0f); else if (d[1] == 120 || d[1] == 123) engine.allOff(); }
    }
    until(frames);
#if defined(__SSE__) || defined(_M_X64)
    _mm_setcsr(csr);
#endif
}
Plugin* createPlugin() { return new ElastomerPlugin(); }
END_NAMESPACE_DISTRHO
