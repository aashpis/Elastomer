// Elastomer - synthesis engine. No plugin-framework dependency: used by the plugin and the offline renderer.
#pragma once
#include "Fx.hpp"
#include "Params.hpp"
#include "Wavetables.hpp"
#include <atomic>
#include <memory>

namespace elasto {

struct Telemetry {                              // written by audio, read by the UI for display only
    std::atomic<int> step{-1}; std::atomic<float> peakL{0}, peakR{0}, bpm{0}; float eff[kNumParams]; std::atomic<float> semis{0}, amp{0}, lfo[3];
    float scope[1024]; std::atomic<int> scopeW{0}; std::atomic<bool> active{false};
    Telemetry() { std::memset(eff, 0, sizeof eff); std::memset(scope, 0, sizeof scope); for (auto& l : lfo) l = 0; }
};

struct Transport { bool playing = false; double beat = 0, bpm = 0; };

class Engine {
public:
    static constexpr int kVoices = 8, kChunk = 16;
    Telemetry tele;

    Engine() : bank(TableBank::get()) { for (int i = 0; i < kNumParams; ++i) raw[i] = base[i] = toNorm(i, kParams[i].def); prepare(48000); }
    ~Engine() { delete pendPat.exchange(nullptr); delete oldPat.exchange(nullptr); for (int u = 0; u < 2; ++u) { delete pendUser[u].exchange(nullptr); delete oldUser[u].exchange(nullptr); } }

    void prepare(double rate) {
        sr = (float)rate; for (auto& d : dly) d.alloc((size_t)(sr * 4.2)); for (auto& d : fl) d.alloc((size_t)(sr*0.03)); rev.prepare(sr); reset(); }
    void reset() {
        for (Voice& v : voices) v = Voice(); for (int i = 0; i < kVoices; ++i) { voices[i].noise.s = 1234567u * (i + 1); for (int u = 0; u < 7; ++u) { voices[i].phA[u] = 0.137f*u*(i+1) - std::floor(0.137f*u*(i+1)); voices[i].phB[u] = 0.311f*u - std::floor(0.311f*u); } }
        for (auto& d : dly) d.clear(); for (auto& d : fl) d.clear(); rev.reset(); squash.reset(); bodyFx.reset(); for (auto& h : dec) h.reset(); for (auto& h : cu) h.reset(); for (auto& h : cd) h.reset();
        for (auto& e : eq) e.reset(); for (auto& e : dHp) e.reset(); for (auto& e : dLp) e.reset(); nHeld = 0; seqOn = false; lead = 0; std::memset(srrH, 0, sizeof srrH); dcX[0] = dcX[1] = dcY[0] = dcY[1] = 0; }

    // ---- parameters and data (setParam may be called from any thread: single float writes)
    void setParam(int p, float v) { raw[p] = toNorm(p, v); }
    float getParam(int p) const { return fromNorm(p, raw[p]); }
    void setPattern(std::unique_ptr<Pattern> p) { delete oldPat.exchange(nullptr); delete pendPat.exchange(p.release()); }
    void setUser(int slot, std::unique_ptr<Wavetable> w) { delete oldUser[slot].exchange(nullptr); delete pendUser[slot].exchange(w.release()); }

    // ---- MIDI
    void noteOn(int note, int vel) {
        for (int i = 0; i < nHeld; ++i) if (held[i] == note) { for (int j = i; j < nHeld-1; ++j) held[j] = held[j+1]; --nHeld; break; }
        const bool first = nHeld == 0; if (nHeld < 64) { held[nHeld] = note; ++nHeld; } lastVel = vel;
        if (seqMode()) { if (first) { seqOn = true; seqArm = true; } return; }
        const int vm = now(p_voice);
        if (vm == 2) { int b = -1; for (int i = 0; i < kVoices; ++i) if (!voices[i].on) { b = i; break; } if (b < 0) { b = 0; for (int i = 1; i < kVoices; ++i) if (voices[i].age < voices[b].age) b = i; } trigger(b, note, vel, false, first ? false : true); }
        else trigger(0, note, vel, vm == 1 && !first && voices[0].on, !first); }
    void noteOff(int note) {
        for (int i = 0; i < nHeld; ++i) if (held[i] == note) { for (int j = i; j < nHeld-1; ++j) held[j] = held[j+1]; --nHeld; break; }
        if (seqMode()) { if (!nHeld) { seqOn = false; release(voices[0]); } return; }
        if (now(p_voice) == 2) { for (Voice& v : voices) if (v.on && !v.released && v.note == note) release(v); return; }
        if (!nHeld) release(voices[0]); else if (voices[0].note == note) { const bool leg = now(p_voice) == 1; trigger(0, held[nHeld-1], lastVel, leg, true); } }
    void allOff() { nHeld = 0; seqOn = false; for (Voice& v : voices) release(v); }
    void pitchBend(float b) { bendV = b; }
    void modWheel(float w) { wheel = w; }

    void process(float* L, float* R, int n, const Transport& tp) {
        if (Pattern* p = pendPat.exchange(nullptr)) { Pattern* o = pat.release(); pat.reset(p); delete oldPat.exchange(o); }
        for (int u = 0; u < 2; ++u) if (Wavetable* w = pendUser[u].exchange(nullptr)) { Wavetable* o = user[u].release(); user[u].reset(w); delete oldUser[u].exchange(o); }
        bpm = tp.bpm > 1 ? (float)tp.bpm : fromNorm(p_tempo, raw[p_tempo]); double beat = tp.beat;
        for (int i = 0; i < n;) { const int m = std::min(kChunk, n - i); chunk(L + i, R + i, m, tp.playing, beat); beat += m * bpm / (60.0 * sr); i += m; } }

private:
    struct Voice {
        bool on = false, released = false, fresh = false, gliding = false; int note = 60; float vel = 1; uint32_t age = 0;
        float phA[7], phB[7], phS = 0, fb = 0, t = 0, stT = 0, relV = 0, env = 0, pitchNow = 60, glideFrom = 60, glideT = 0; int stage = 0; // 0 atk 1 hold 2 dec 3 sus 4 rel
        float lfoPh[3] = {0,0,0}, lfoHold[3] = {0,0,0}, lfoIn[3] = {0,0,0}, lfoRnd[3] = {0,0,0}, lfoVal[3] = {0,0,0}; bool lfoDone[3] = {false,false,false};
        float eff[kNumParams]; Noise noise; Svf hp[2][2], lp[2][2]; float nzl[2] = {0,0}, lastL = 0, lastR = 0, dcL = 0, dcR = 0;
        float c[24]; bool primed = false;
        Voice() { std::memset(phA,0,sizeof phA); std::memset(phB,0,sizeof phB); std::memset(eff,0,sizeof eff); std::memset(c,0,sizeof c); }
    };
    enum { C_INCA, C_INCB, C_POSA, C_POSB, C_WA, C_WB, C_GA, C_GB, C_SUB, C_NOI, C_AMPL, C_AMPR, C_HG, C_HK, C_LG, C_LK, C_DRV, C_INCS, C_POST, C_NUM };

    const TableBank& bank; std::unique_ptr<Wavetable> user[2]; std::unique_ptr<Pattern> pat{new Pattern};
    std::atomic<Pattern*> pendPat{nullptr}, oldPat{nullptr}; std::atomic<Wavetable*> pendUser[2]{{nullptr},{nullptr}}, oldUser[2]{{nullptr},{nullptr}};
    Voice voices[kVoices]; float raw[kNumParams], base[kNumParams]; float sr = 48000, bpm = 130, bendV = 0, wheel = 0; int held[64], nHeld = 0, lastVel = 100, lead = 0; uint32_t ageC = 0;
    bool seqOn = false, seqArm = false; double seqPos = 0; int seqK = 0, seqR_ = 0, seqStep = -1; double gateOff = -1; const float* locks = nullptr; double lastHostBeat = -1;
    float freePh[3] = {0,0,0};
    HalfBand dec[2], cu[2], cd[2]; DelayLine dly[2], fl[2]; Reverb rev; Squash squash; Body bodyFx; Svf eq[2], dHp[2], dLp[2];
    float dcX[2] = {0,0}, dcY[2] = {0,0};
    float srrPh = 0, srrH[2], dTimeS = 0.2f, flPh = 0, flS[2] = {0,0}, bodyMS = 0, eqGS = 0, eqFS = 1000, flMS = 0, dSndS = 0, rMixS = 0, clipS = 1, outS = 1, srrM = 0;

    static int iv(const float* e, int p) { return (int)fromNorm(p, e[p]); }
    int now(int p) const { return (int)fromNorm(p, locks && seqMode() && locks[p] > kNoLock ? locks[p] : raw[p]); }  // latest value incl. step lock
    int seqMode() const { return iv(raw, p_seqM); }
    static float bi(float n) { return 2*n - 1; }
    const Wavetable& table(int t) const { static const int fallback = 0; if (t >= kFactoryTables) { const auto& u = user[t - kFactoryTables]; return u ? *u : *bank.t[fallback]; } return *bank.t[t]; }
    static float curve(float x, float k) { if (x >= 1) return 0; const float e = std::exp(-k); return (std::exp(-k*x) - e) / (1 - e); }
    static float curveK(float n) { return 0.02f + n * n * 14.0f; }

    void trigger(int idx, int note, int vel, bool legato, bool overlapping) {
        Voice& v = voices[idx]; lead = idx; const int pm = now(p_portM);
        const bool glide = v.age && (pm == 2 || (pm == 1 && (overlapping || legato)));
        v.glideFrom = glide ? lastPitch : (float)note; v.glideT = 0; v.gliding = glide; v.note = note; v.vel = vel / 127.0f; v.age = ++ageC; v.released = false;
        if (legato && v.on) { if (v.stage == 4) { v.stage = 2; v.stT = 0; } return; }
        v.dcL = v.on ? v.lastL : 0; v.dcR = v.on ? v.lastR : 0;                        // bridge the jump from the previous note
        v.on = true; v.fresh = true; v.t = 0; v.stage = 0; v.stT = 0; v.env = 0;
        if (now(p_phase) == 1) { for (int u = 0; u < 7; ++u) v.phA[u] = v.phB[u] = 0; v.phS = 0; v.fb = 0; }
        for (auto& f : v.hp) for (auto& s : f) s.reset(); for (auto& f : v.lp) for (auto& s : f) s.reset();
    }
    void release(Voice& v) { if (!v.on || v.released) return; v.released = true; if (v.stage != 4) { v.relV = v.env; v.stage = 4; v.stT = 0; } }

    // ---- LFO shapes, all in -1..1 (EXP and RMP are one-sided so they can stand in for envelopes)
    static float lfoShape(int w, float p, float rnd) {
        switch (w) { case 0: return std::sin(kTau*p); case 1: return p < .25f ? 4*p : p < .75f ? 2-4*p : 4*p-4; case 2: return -lfoShape(1,p,0); case 3: return 1-2*p; case 4: return 2*p-1; case 5: return p < .5f ? 1.f : -1.f; case 6: return p < .5f ? -1.f : 1.f;
            case 7: return std::exp(-5*p); case 8: return -std::exp(-5*p); case 9: return 1-p; case 10: return p-1; default: return rnd; } }

    void control(Voice& v, float dt) {       // evaluate every parameter for this voice at time v.t
        float* e = v.eff; std::memcpy(e, base, sizeof base);
        if (locks && seqMode() && &v == &voices[0]) for (int p = 0; p < kNumParams; ++p) if (locks[p] > kNoLock) e[p] = locks[p];
        const DestList& D = dests(); auto add = [&](int destParam, float amt) { const int k = iv(e, destParam); if (k > 0 && k < D.count) e[D.id[k]] += amt; };
        add(p_vDest, bi(e[p_vAmt]) * v.vel); add(p_xDest, bi(e[p_xAmt]) * bi(e[p_padX])); add(p_yDest, bi(e[p_yAmt]) * clampf(bi(e[p_padY]) + wheel, -1, 1));
        e[p_aPos] += 0; for (int i = 0; i < 3; ++i) { const int o = p_l1Dest + i * (p_l2Dest - p_l1Dest); // LFOs run in order so LFO 1 can bend LFO 2 and 3
            const int trig = iv(e, o+1), wave = iv(e, o+2), mult = iv(e, o+3); const float spd = clampf(e[o+4],0,1)*127.0f, inc = spd * (1 << mult) / 128.0f * bpm / 240.0f * dt;
            if (&v == &voices[lead]) { freePh[i] += inc; if (freePh[i] >= 1) { freePh[i] -= std::floor(freePh[i]); } }
            if (v.fresh) { v.lfoPh[i] = 0; v.lfoDone[i] = false; v.lfoIn[i] = 0; v.lfoRnd[i] = v.noise(); if (trig == 2) v.lfoHold[i] = wave == 11 ? v.noise() : lfoShape(wave, freePh[i], 0); }
            else if (!v.lfoDone[i]) { v.lfoPh[i] += inc; const float lim = trig == 4 ? 0.5f : 1.0f; if (trig >= 3 && v.lfoPh[i] >= lim) { v.lfoPh[i] = lim - 1e-4f; v.lfoDone[i] = true; } else if (v.lfoPh[i] >= 1) { v.lfoPh[i] -= std::floor(v.lfoPh[i]); v.lfoRnd[i] = v.noise(); } }
            float x; if (trig == 2) x = v.lfoHold[i]; else { const float ph = trig == 0 ? freePh[i] : v.lfoPh[i]; if (trig == 0 && wave == 11 && ph < inc) v.lfoRnd[i] = v.noise(); x = lfoShape(wave, ph, v.lfoRnd[i]); }
            const float in = clampf(e[o+5],0,1); if (in > 0.002f) { v.lfoIn[i] += 1.5f * std::pow(60.0f, in) * dt; v.lfoIn[i] -= std::floor(v.lfoIn[i]); if (v.lfoIn[i] > 0.5f) x = 0; }
            v.lfoVal[i] = x; add(o, x * bi(clampf(e[o+6],0,1))); }
        // wave envelope and filter envelope: attack/decay, both write straight into the positions they shape
        auto ad = [&](int a, int d) { const float ta = tTime(clampf(e[a],0,1)), td = tTime(clampf(e[d],0,1)); return v.t < ta && e[a] > 0.001f ? v.t/ta : curve((v.t - (e[a] > 0.001f ? ta : 0)) / td, 4.0f); };
        const float we = ad(p_wAtk, p_wDec), fe = ad(p_fAtk, p_fDec); e[p_aPos] += we * bi(clampf(e[p_wAmtA],0,1)); e[p_bPos] += we * bi(clampf(e[p_wAmtB],0,1)); e[p_base] += fe * bi(clampf(e[p_bOfs],0,1)); e[p_width] += fe * bi(clampf(e[p_wOfs],0,1));
        for (int p = 0; p < kNumParams; ++p) e[p] = clampf(e[p], 0, 1);
    }

    float lastPitch = 60;
public:
    static float pitchCurve(const float* e, float t) {
        float s = bi(e[p_pitch]) * 48.0f; s += bi(e[p_pAmt]) * 64.0f * curve(t / tTime(e[p_pTime]), curveK(e[p_pCurve]));
        const float sp = bi(e[p_sAmt]) * 24.0f; if (std::fabs(sp) > 0.01f) { const float hz = tSpringHz(e[p_sRate]); s += sp * std::cos(kTau * hz * t) * std::exp(-t * hz * (0.05f + 3.0f * e[p_sDamp]*e[p_sDamp])); }
        return s; }
    static float quantise(float s, int q) {
        static const float st[7] = {0,1,2,3,5,7,12}; if (!q) return s; if (q < 7) return std::floor(s/st[q] + 0.5f) * st[q];
        static const int maj[8] = {0,2,4,5,7,9,11,12}, mn[8] = {0,2,3,5,7,8,10,12}; const int* sc = q == 7 ? maj : mn; const float o = std::floor(s/12), r = s - o*12; int b = 0; for (int i = 1; i < 8; ++i) if (std::fabs(sc[i]-r) < std::fabs(sc[b]-r)) b = i; return o*12 + sc[b]; }

    static void preview(const Wavetable& t, const Wavetable& other, float posN, int mode, float w, float bits, bool digi, float otherPosN, float* out, int n) {
        Osc o; const int L = digi ? 0 : 2; o.size = t.size[L]; o.fsz = (float)o.size; o.mode = mode; o.digi = digi; o.t0[0] = t.frame(L, 0); o.q = bits < 0.004f ? 0 : std::pow(2.0f, tBits(bits)-1); o.qi = o.q > 0 ? 1/o.q : 0;
        const float p = clampf(posN,0,1)*(kFrames-1); const int i = std::min((int)p, kFrames-2); const float* a = t.frame(L, i); const float* b = t.frame(L, i+1); const float* m = other.frame(3, (int)(clampf(otherPosN,0,1)*(kFrames-1)));
        for (int k = 0; k < n; ++k) { const float ph = (float)k/n; out[k] = osc(o, a, b, p-i, ph, clampf(w,0,1), m[(int)(ph*other.size[3])]); } }
    static float lfoShape_(int w, float p, float r) { return lfoShape(w, p, r); } static float curveK_(float n) { return curveK(n); } static float curve_(float x, float k) { return curve(x, k); }
private:
    // Turn the evaluated parameters into the interpolated coefficient set used by the sample loop.
    void coeffs(Voice& v, float* c, float osr) {
        const float* e = v.eff; float nt = (float)v.note; if (v.gliding) { const float g = v.glideT / tTime(e[p_port]); if (g >= 1) v.gliding = false; else nt = v.glideFrom + (nt - v.glideFrom) * (1 - curve(g, 3.0f)); } v.pitchNow = nt; if (&v == &voices[lead]) lastPitch = nt;
        const float s = nt + quantise(pitchCurve(e, v.t), iv(e, p_quant)) + bi(e[p_fine]) + bendV * fromNorm(p_bend, e[p_bend]); const float f = 440.0f * std::pow(2.0f, (s - 69) / 12.0f), fA = clampf(f, 1, osr*0.45f);
        const float bs = std::floor(fromNorm(p_bSemi, e[p_bSemi]) * 1.0f + 0.5f) + bi(e[p_bFine]); if (&v == &voices[lead]) tele.semis = s;
        c[C_INCA] = fA / osr; c[C_INCB] = clampf(f * std::pow(2.0f, bs/12.0f), 1, osr*0.45f) / osr; c[C_INCS] = f * (iv(e, p_subOct) ? 0.25f : 0.5f) / osr; if (c[C_INCS] > 0.4f) c[C_INCS] = 0.4f;
        c[C_POSA] = e[p_aPos] * (kFrames-1); c[C_POSB] = e[p_bPos] * (kFrames-1); c[C_WA] = e[p_aWarp]; c[C_WB] = e[p_bWarp];
        c[C_GA] = std::cos(e[p_mix]*1.5707963f); c[C_GB] = std::sin(e[p_mix]*1.5707963f); if (c[C_GB] < 1e-4f) c[C_GB] = 0; if (c[C_GA] < 1e-4f) c[C_GA] = 0; c[C_SUB] = e[p_sub]*e[p_sub]*1.2f; c[C_NOI] = e[p_noise]*e[p_noise]*1.2f;
        const float lv = 0.62f * dbToLin(tVolDb(e[p_vol])) * (1 - e[p_vSens] * (1 - v.vel)) * v.env, pn = e[p_pan]; c[C_AMPL] = lv * std::min(1.0f, 2*(1-pn)); c[C_AMPR] = lv * std::min(1.0f, 2*pn);
        const int tr = iv(e, p_track); const float ref = 440.0f * std::pow(2.0f, (nt-69)/12.0f) * 0.25f;
        const float hf = (tr & 1) ? ref * std::pow(2.0f, e[p_base]*15.875f) : tCut(e[p_base]), sum = e[p_base] + e[p_width], lf = (tr & 2) ? ref * std::pow(2.0f, sum*15.875f) : 20.0f*std::pow(1000.0f, std::min(sum, 1.1f));
        c[C_HG] = svfG(std::min(hf, 20000.0f), osr); c[C_LG] = svfG(std::min(lf, 32000.0f), osr); const float hq = e[p_hpq], lq = e[p_lpq]; c[C_HK] = 1.35f * std::pow(1-hq, 1.6f) + 0.025f; c[C_LK] = 1.35f * std::pow(1-lq, 1.6f) + 0.025f;
        const float dd = tDriveDb(e[p_drive]); c[C_DRV] = dbToLin(dd); c[C_POST] = dd > 0 ? dbToLin(-dd*0.32f) : 1.0f;
    }

    void ampEnv(Voice& v, float dt) {
        const float* e = v.eff; const float k = curveK(e[p_snap]), S = e[p_sus]*e[p_sus]; v.stT += dt;
        for (int guard = 0; guard < 5; ++guard) {
            if (v.stage == 0) { const float a = tTime(e[p_atk]); if (e[p_atk] > 0.001f && v.stT < a) { v.env = v.stT / a; return; } v.stT -= e[p_atk] > 0.001f ? a : 0; v.stage = 1; }
            if (v.stage == 1) { const float h = e[p_hold] < 0.004f ? 0 : tTime(e[p_hold]); if (e[p_hold] > 0.995f || v.stT < h) { v.env = 1; return; } v.stT -= h; v.stage = 2; }
            if (v.stage == 2) { const float d = tTime(e[p_dec]); if (v.stT < d) { v.env = S + (1-S)*curve(v.stT/d, k); return; } v.stage = 3; }
            if (v.stage == 3) { v.env = S; if (S < 1e-4f) v.on = false; return; }
            const float r = tTime(e[p_rel]); if (v.stT < r) v.env = v.relV * curve(v.stT/r, std::max(k, 2.0f)); else { v.env = 0; v.on = false; } return; } }

    // ---- oscillator core
    struct Osc { const float* t0[2]; const float* t1[2]; int size; float fsz; int mode; bool digi; float q, qi; };
    static inline float look(const Osc& o, const float* a, const float* b, float ph, float fr) { const float x = ph * o.fsz; const int i = (int)x; const float f = x - i; const float u = a[i] + (a[i+1]-a[i])*f, w = b[i] + (b[i+1]-b[i])*f; return u + (w-u)*fr; }
    static inline float osc(const Osc& o, const float* fa, const float* fb, float fr, float ph, float w, float mod) {
        float amp = 1;
        switch (o.mode) {
        case 1: { ph *= 1 + 7*w*w + 2*w; ph -= (int)ph; break; }
        case 2: { const float r = 1 + 11*w; const float x = ph*r; const float z = 2*ph - 1; amp = w < 0.02f ? 1 - (w*50)*(z*z) : (1 - z*z); amp *= 1 + 0.4f*w; ph = x - (int)x; break; }
        case 3: { const float d = 0.5f - 0.485f*w; ph = ph < d ? 0.5f*ph/d : 0.5f + 0.5f*(ph-d)/(1-d); break; }
        case 4: { ph = ph / (1 - 0.96f*w); if (ph >= 1) ph = 0.99999f; break; }
        case 5: { const float m = 1 - std::fabs(2*ph-1); ph += (m-ph)*w; break; }
        case 6: { const float n = 3 + 125*(1-w)*(1-w)*(1-w); if (w > 0.002f) ph = ((int)(ph*n)) / n; break; }
        case 8: { ph += mod * w*w * 2.5f; ph -= std::floor(ph); break; }
        default: break; }
        if (ph >= 1) ph = 0.99999f; else if (ph < 0) ph = 0;
        if (o.digi) ph = ((int)(ph*512)) * (1/512.0f);
        float y = look(o, fa, fb, ph, fr) * amp;
        if (o.mode == 7) { const float g = 1 + 9*w*w; y = y*(1-std::min(1.0f,w*8)) + std::sin(1.5707963f*y*g)*std::min(1.0f,w*8); } else if (o.mode == 9) y += (y*mod*1.6f - y)*w;
        if (o.q > 0) y = std::floor(y*o.q + 0.5f) * o.qi;
        return y; }
    void setupOsc(Osc& o, int tb, int mode, float w, float bits, float inc, bool digi, float osr) const {
        const Wavetable& t = table(tb); float st = 1; switch (mode) { case 1: st = 1 + 7*w*w + 2*w; break; case 2: st = 1+11*w; break; case 3: st = 0.5f/(0.5f-0.485f*w); if (st > 6) st = 6; break; case 4: st = 1/(1-0.96f*w); if (st > 8) st = 8; break; case 5: st = 1+w; break; default: break; }
        int L = 0; const float maxH = 0.75f / (inc * st); (void)osr; if (!digi) while (L < kLevels-1 && levelHarm(L) > maxH) ++L; o.size = t.size[L]; o.fsz = (float)o.size; o.mode = mode; o.digi = digi; o.t0[0] = t.frame(L, 0);
        const float b = digi && bits < 0.004f ? 12.0f : tBits(bits); o.q = (bits < 0.004f && !digi) ? 0 : std::pow(2.0f, b-1); o.qi = o.q > 0 ? 1/o.q : 0; }

    static inline float shape(int type, float x) {
        switch (type) { case 0: return fastTanh(x); case 1: return clampf(x, -1, 1)*0.92f; case 2: return std::sin(clampf(x,-60,60)*1.35f)*0.95f; default: { const float y = fastTanh(x); return y > 0 ? y : -0.75f*y*y + 0.25f*y; } } }

    void renderVoice(Voice& v, float* L, float* R, int n, float dt) {  // L,R hold 2n samples at twice the host rate
        const float osr = 2*sr; float c1[C_NUM];
        if (v.fresh) { control(v, 0); ampEnv(v, 0); coeffs(v, v.c, osr); v.fresh = false; for (int i = 0; i < 2; ++i) v.nzl[i] = 0; }
        v.t += dt; v.glideT += dt; control(v, dt); ampEnv(v, dt); coeffs(v, c1, osr);
        const float* e = v.eff; const int m = 2*n; const int uc = iv(e, p_uni) + 1, dT = iv(e, p_drvT); const bool s24 = iv(e, p_slope) == 1, dg = iv(e, p_digi) == 1;
        const int mA = iv(e, p_aMode), mB = iv(e, p_bMode); const bool needB = v.c[C_GB] > 0 || c1[C_GB] > 0 || mA >= 8, needA = v.c[C_GA] > 0 || c1[C_GA] > 0 || mB >= 8;
        const float det = 1.2f * e[p_uDet]*e[p_uDet]; float dr[7], gl[7], gr[7]; const float ug = 1 / std::sqrt((float)uc), wd = e[p_uWid];
        for (int u = 0; u < uc; ++u) { const float x = uc > 1 ? 2.0f*u/(uc-1) - 1 : 0; dr[u] = std::pow(2.0f, x*det/12.0f); const float p = 0.5f + 0.5f*wd*((u & 1) ? -x : x); gl[u] = ug * std::sqrt(2*(1-p)); gr[u] = ug * std::sqrt(2*p); }
        Osc oa, ob; const float incM = std::max(v.c[C_INCA], c1[C_INCA])*dr[uc-1], incN = std::max(v.c[C_INCB], c1[C_INCB])*dr[uc-1]; setupOsc(oa, iv(e,p_aWave), mA, std::max(v.c[C_WA],c1[C_WA]), e[p_aBits], incM, dg, osr); setupOsc(ob, iv(e,p_bWave), mB, std::max(v.c[C_WB],c1[C_WB]), e[p_bBits], incN, dg, osr);
        float c[C_NUM], d[C_NUM]; const float im = 1.0f/m; for (int k = 0; k < C_NUM; ++k) { c[k] = v.c[k]; d[k] = (c1[k]-v.c[k])*im; }
        const float nc = bi(e[p_nColor]), ncG = svfG(nc < 0 ? 200*std::pow(100.0f, 1+nc) : 40*std::pow(200.0f, nc), osr), ncC = ncG/(1+ncG); const float dcK = std::exp(-1.0f/(0.0012f*osr));
        const int as = oa.size+1, bs = ob.size+1; const float* const a0 = oa.t0[0]; const float* const b0 = ob.t0[0];
        for (int i = 0; i < m; ++i) {
            for (int k = 0; k < C_NUM; ++k) c[k] += d[k];
            const int ia = std::min((int)c[C_POSA], kFrames-2), ib = std::min((int)c[C_POSB], kFrames-2); const float fa = c[C_POSA]-ia, fbx = c[C_POSB]-ib; const float *a1 = a0+ia*as, *a2 = a1+as, *b1 = b0+ib*bs, *b2 = b1+bs;
            float l = 0, r = 0;
            for (int u = 0; u < uc; ++u) { float ya = 0, yb = 0; v.phA[u] += c[C_INCA]*dr[u]; if (v.phA[u] >= 1) v.phA[u] -= 1; v.phB[u] += c[C_INCB]*dr[u]; if (v.phB[u] >= 1) v.phB[u] -= 1;
                if (needB) yb = osc(ob, b1, b2, fbx, v.phB[u], c[C_WB], v.fb); if (needA) ya = osc(oa, a1, a2, fa, v.phA[u], c[C_WA], yb); if (u == 0) v.fb = ya;
                const float s = ya*c[C_GA] + yb*c[C_GB]; l += s*gl[u]; r += s*gr[u]; }
            if (c[C_NOI] > 1e-5f) { float w[2] = {v.noise(), v.noise()}; for (int q = 0; q < 2; ++q) { const float z = (w[q]-v.nzl[q])*ncC, lo = z + v.nzl[q]; v.nzl[q] = lo + z; if (nc < -0.01f) w[q] = lo * (1 - nc*1.5f); else if (nc > 0.01f) w[q] -= lo; } const float wm = 0.5f*(w[0]+w[1]); l += (wm + (w[0]-wm)*wd)*c[C_NOI]; r += (wm + (w[1]-wm)*wd)*c[C_NOI]; }
            float bp, x, y; // highpass then lowpass; when both slopes are steep only the last stage carries the resonance
            if (s24) { v.hp[0][0].tick(l,c[C_HG],1.3f,x,bp,y); l = y; v.hp[1][0].tick(r,c[C_HG],1.3f,x,bp,y); r = y; } v.hp[0][1].tick(l,c[C_HG],c[C_HK],x,bp,y); l = y; v.hp[1][1].tick(r,c[C_HG],c[C_HK],x,bp,y); r = y;
            if (s24) { v.lp[0][0].tick(l,c[C_LG],1.3f,y,bp,x); l = y; v.lp[1][0].tick(r,c[C_LG],1.3f,y,bp,x); r = y; } v.lp[0][1].tick(l,c[C_LG],c[C_LK],y,bp,x); l = y; v.lp[1][1].tick(r,c[C_LG],c[C_LK],y,bp,x); r = y;
            v.phS += c[C_INCS]; if (v.phS >= 1) v.phS -= 1; if (c[C_SUB] > 1e-5f) { const float s = std::sin(kTau*v.phS)*c[C_SUB]; l += s; r += s; }
            l = shape(dT, l*c[C_DRV])*c[C_POST]*c[C_AMPL]; r = shape(dT, r*c[C_DRV])*c[C_POST]*c[C_AMPR];
            v.dcL *= dcK; v.dcR *= dcK; l += v.dcL; r += v.dcR; L[i] += l; R[i] += r; v.lastL = l; v.lastR = r; }
        std::memcpy(v.c, c1, sizeof c1); if (!std::isfinite(v.lastL + v.lastR)) { const uint32_t a = v.age; v = Voice(); v.age = a; for (int i = 0; i < m; ++i) L[i] = R[i] = 0; }
    }

    // ---- step sequencer
    double stepBeats() const { static const double r[6] = {1.0,0.5,1.0/3,0.25,1.0/6,0.125}; return r[iv(base, p_seqR)]; }
    double stepStart(int k) const { const double s = stepBeats(); return k*s + ((k & 1) ? base[p_seqS]*0.5*s : 0); }
    void fire(const Step& s) { if (!nHeld) return; const int note = std::max(0, std::min(127, held[nHeld-1] + s.note)); trigger(0, note, std::max(1, s.vel*lastVel/127), s.slide && voices[0].on, s.slide); }
    void sequence(int n, bool playing, double hostBeat) {
        if (!seqMode()) { if (seqOn) { seqOn = false; if (!nHeld) release(voices[0]); } locks = nullptr; seqStep = -1; return; }
        if (!seqOn) { seqStep = -1; return; }
        const bool host = iv(base, p_seqM) == 2 && playing; const double s = stepBeats(); const int len = std::max(1, iv(base, p_seqL));
        if (seqArm) { seqArm = false; seqPos = host ? hostBeat : 0; seqK = (int)std::floor(seqPos/s) - 1; if (host && seqPos - (seqK+1)*s > 0.35*s) ++seqK; seqR_ = 99; gateOff = -1; }
        else if (host) { if (std::fabs(hostBeat - seqPos) > 0.05) { seqK = (int)std::floor(hostBeat/s) - 1; seqR_ = 99; } seqPos = hostBeat; }
        for (int guard = 0; guard < 4 && seqPos >= stepStart(seqK+1) - 1e-9; ++guard) { ++seqK; seqStep = ((seqK % len) + len) % len; const Step& st = pat->s[seqStep]; if (st.trig || st.hasLocks()) locks = st.lock; seqR_ = 0; }
        if (seqStep >= 0) { const Step& st = pat->s[seqStep]; const double t0 = stepStart(seqK), sub = s/st.ratchet;
            if (gateOff >= 0 && seqPos >= gateOff) { gateOff = -1; release(voices[0]); }
            while (st.trig && seqR_ < st.ratchet && seqPos >= t0 + seqR_*sub - 1e-9) { fire(st); ++seqR_; const Step& nx = pat->s[(seqStep+1)%len]; const bool tie = seqR_ == st.ratchet && nx.trig && nx.slide; gateOff = tie || st.gate >= 100 ? -1 : t0 + (seqR_-1)*sub + sub*st.gate/100.0; } }
        seqPos += n * bpm / (60.0*sr);
    }

    void chunk(float* L, float* R, int n, bool playing, double hostBeat) {
        const float dt = n / sr, sm = 1 - std::exp(-dt/0.004f);
        for (int p = 0; p < kNumParams; ++p) { if (kParams[p].kind == E || kParams[p].kind == I) base[p] = raw[p]; else base[p] += (raw[p]-base[p])*sm; if (std::fabs(raw[p]-base[p]) < 1e-5f) base[p] = raw[p]; }
        sequence(n, playing, hostBeat);
        float a[2*kChunk] = {0}, b[2*kChunk] = {0}; bool any = false;
        for (int i = 0; i < kVoices; ++i) { if (voices[i].on) { renderVoice(voices[i], a, b, n, dt); any = true; } else if (i == lead) { voices[i].t += dt; control(voices[i], dt); if (std::fabs(voices[i].dcL)+std::fabs(voices[i].dcR) > 0) voices[i].dcL = voices[i].dcR = 0; } }
        for (int i = 0; i < n; ++i) { L[i] = dec[0].down(a[2*i], a[2*i+1]); R[i] = dec[1].down(b[2*i], b[2*i+1]); }
        effects(L, R, n, dt);
        Voice& lv = voices[lead]; std::memcpy(tele.eff, lv.eff, sizeof lv.eff); tele.step = seqStep; tele.amp = any ? lv.env : 0; tele.active = any; tele.bpm = bpm; for (int i = 0; i < 3; ++i) tele.lfo[i] = lv.lfoVal[i];
    }

    void effects(float* L, float* R, int n, float dt) {
        const float* e = voices[lead].eff; const float in = 1.0f/n; float* io[2] = {L, R};
        // sample-rate reduction
        const float sq = e[p_srr]; if (sq > 0.004f) { const float inc = tSrr(sq)/sr; for (int i = 0; i < n; ++i) { srrPh += inc; if (srrPh >= 1) { srrPh -= std::floor(srrPh); srrH[0] = L[i]; srrH[1] = R[i]; } L[i] = srrH[0]; R[i] = srrH[1]; } }
        // body
        const float bm = e[p_bodyM]; if (bm > 0.001f || bodyMS > 0.001f) { const float nt = voices[lead].pitchNow + fromNorm(p_bodyT, e[p_bodyT]); bodyFx.set(iv(e,p_body), clampf(440*std::pow(2.0f,(nt-69)/12), 20, 12000), e[p_bodyD], sr); for (int i = 0; i < n; ++i) { const float m = bodyMS + (bm-bodyMS)*(i+1)*in; float x = L[i], y = R[i]; bodyFx.run(x, y); L[i] += (x*1.5f-L[i])*m; R[i] += (y*1.5f-R[i])*m; } } bodyMS = bm;
        // one-band EQ, constant-Q bell
        { const float g = bi(e[p_eqG])*24.0f, f = tCut(e[p_eqF]); eqGS += (g-eqGS)*0.5f; eqFS += (f-eqFS)*0.5f; if (std::fabs(eqGS) > 0.05f) { const float A = std::pow(10.0f, eqGS/40), gg = svfG(eqFS, sr), k = 1.0f/(1.1f*A); for (int c = 0; c < 2; ++c) for (int i = 0; i < n; ++i) { float lp, bp, hp; eq[c].tick(io[c][i], gg, k, lp, bp, hp); io[c][i] += k*(A*A-1)*bp; } } }
        // flanger
        { const float m = e[p_flM]; const float inc = tFlRate(e[p_flR])/sr, dp = e[p_flD], fbk = bi(e[p_flF])*0.96f; if (m > 0.001f || flMS > 0.001f) for (int i = 0; i < n; ++i) { flPh += inc; if (flPh >= 1) flPh -= 1; const float mm = flMS + (m-flMS)*(i+1)*in; for (int c = 0; c < 2; ++c) { float p = flPh + c*0.23f; if (p >= 1) p -= 1; const float tri = 1 - std::fabs(2*p-1), ms = 0.25f + 7.5f*dp*tri*tri; const float w = fl[c].read(std::max(1.0f, ms*0.001f*sr)); fl[c].write(fastTanh(io[c][i] + w*fbk)); io[c][i] = io[c][i]*(1-0.35f*mm) + w*mm*0.85f; } } flMS = m; }
        squash.run(L, R, n, sr, e[p_squash]);
        // tempo delay; time changes slide the read head like tape
        { const float snd = bi(e[p_dSnd]), tgt = clampf(tBeat(e[p_dTim])*60/bpm*sr, 32.0f, sr*4.0f), fn = e[p_dFb], fbk = fn < 0.5f ? 2*fn : 1 + (fn-0.5f)*0.6f; const float hg = svfG(tCut(e[p_dBas]), sr), lg = svfG(20*std::pow(1000.0f, std::min(1.0f, e[p_dBas]+e[p_dWid])), sr); const float ts = 1-std::exp(-1/(0.05f*sr)); if (dTimeS < 32) dTimeS = tgt;
          for (int i = 0; i < n; ++i) { dTimeS += (tgt-dTimeS)*ts; const float s = dSndS + (snd-dSndS)*(i+1)*in, g = std::fabs(s); float w[2] = {dly[0].read(dTimeS), dly[1].read(dTimeS)}; const bool pp = s > 0; for (int c = 0; c < 2; ++c) { float lp, bp, hp; dHp[c].tick(w[c], hg, 1.41f, lp, bp, hp); dLp[c].tick(hp, lg, 1.41f, lp, bp, hp); w[c] = lp; }
            const float il = pp ? 0.7f*(L[i]+R[i]) : L[i], ir = pp ? 0 : R[i]; dly[0].write(fastTanh(il*g + (pp ? w[1] : w[0])*fbk)); dly[1].write(fastTanh(ir*g + (pp ? w[0] : w[1])*fbk)); L[i] += w[0]; R[i] += w[1]; } dSndS = snd; }
        const float rm = e[p_rMix]; if (rm > 0.001f || rMixS > 0.0f) rev.run(L, R, n, sr, rMixS, rm, e[p_rSize], e[p_rDec]); rMixS = rm;
        // output clipper, oversampled
        const float cg = dbToLin(e[p_clip]*30.0f), og = 0.74f * dbToLin(tVolDb(raw[p_out])); float pl = 0, pr = 0;
        for (int i = 0; i < n; ++i) { const float g = clipS + (cg-clipS)*(i+1)*in, o = outS + (og-outS)*(i+1)*in; for (int c = 0; c < 2; ++c) { float x, y; cu[c].up(io[c][i]*g, x, y); auto sh = [](float q) { const float a = std::fabs(q); if (a < 0.6f) return q; const float z = 0.6f + 0.38f*fastTanh((a-0.6f)/0.38f); return q < 0 ? -z : z; }; io[c][i] = cd[c].down(sh(x), sh(y))*o; const float z = io[c][i], hp = z - dcX[c] + (1 - 32.0f/sr)*dcY[c]; dcX[c] = z; dcY[c] = hp + 1e-20f; io[c][i] = clampf(hp, -1.0f, 1.0f); } pl = std::max(pl, std::fabs(L[i])); pr = std::max(pr, std::fabs(R[i])); }
        clipS = cg; outS = og; if (!std::isfinite(pl+pr)) { for (int i = 0; i < n; ++i) L[i] = R[i] = 0; const int l = lead; reset(); lead = l; pl = pr = 0; }
        const float dk = std::exp(-dt/0.25f); tele.peakL = std::max(pl, tele.peakL*dk); tele.peakR = std::max(pr, tele.peakR*dk);
        int w = tele.scopeW; for (int i = 0; i < n; ++i) { tele.scope[w] = 0.5f*(L[i]+R[i]); w = (w+1) & 1023; } tele.scopeW = w;
    }
};
} // namespace elasto
