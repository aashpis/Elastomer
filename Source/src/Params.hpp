// Elastomer - parameter table shared by the engine, plugin wrapper, UI and preset code.
#pragma once
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>

namespace elasto {

enum Kind { U, B, E, I };          // unipolar 0..127, bipolar -64..64, enum, integer range
enum Fmt  { F_NUM, F_PCT, F_TIME, F_CUT, F_SEMI, F_CENT, F_DB24, F_DROP, F_SPR, F_SPRR, F_BITS, F_BEAT, F_FRATE, F_SRR, F_EQF, F_DRIVE, F_CLIP, F_VOL, F_WSEMI };

static const char* const N_TABLE[] = { "SHAPES","LATEX","BUBBLE","ELASTIC","VOWEL","SQUEAK","SHEET METAL","GLASS","PLASTIC","FIZZ",
                                       "SUGAR","CHIP","FM BELL","FM GROWL","SYNC SAW","SHARDS","FOLDER","BABBLE","HOLLOW","ZIPPER","USER 1","USER 2" };
static const char* const N_WARP[]  = { "OFF","SYNC","FORMANT","BEND","SQUEEZE","MIRROR","STEPS","FOLD","FM","RING" };
static const char* const N_SUB[]   = { "-1 OCT","-2 OCT" };
static const char* const N_UNI[]   = { "1","2","3","4","5","6","7" };
static const char* const N_PHASE[] = { "FREE","RESET" };
static const char* const N_CHAR[]  = { "CLEAN","DIGI" };
static const char* const N_PORT[]  = { "OFF","LEGATO","ALWAYS" };
static const char* const N_QUANT[] = { "OFF","1 ST","2 ST","3 ST","5 ST","7 ST","12 ST","MAJOR","MINOR" };
static const char* const N_VOICE[] = { "MONO","LEGATO","POLY" };
static const char* const N_TRACK[] = { "OFF","HP","LP","HP+LP" };
static const char* const N_SLOPE[] = { "12 DB","24 DB" };
static const char* const N_DRV[]   = { "SOFT","HARD","FOLD","RECT" };
static const char* const N_BODY[]  = { "RUBBER","PLASTIC","GLASS","METAL","SKIN" };
static const char* const N_LTRIG[] = { "FREE","TRIG","HOLD","ONE","HALF" };
static const char* const N_LWAVE[] = { "SIN","TRI","TRI-","SAW","SAW-","SQR","SQR-","EXP","EXP-","RMP","RMP-","RND" };
static const char* const N_MULT[]  = { "1x","2x","4x","8x","16x","32x","64x","128x","256x" };
static const char* const N_SEQ[]   = { "OFF","KEY","HOST" };
static const char* const N_RATE[]  = { "1/4","1/8","1/8T","1/16","1/16T","1/32" };

// X(id, label, long name, kind, min, max, default, fmt, names, modulatable)
#define ELASTO_PARAMS(X) \
X(aWave,  "TABLE", "A Table",        E,0,21,0,  F_NUM, N_TABLE,0) \
X(aPos,   "POS",   "A Position",     U,0,127,0, F_NUM, nullptr,1) \
X(aMode,  "WARP",  "A Warp Mode",    E,0,9,0,   F_NUM, N_WARP,0) \
X(aWarp,  "AMOUNT","A Warp",         U,0,127,0, F_NUM, nullptr,1) \
X(aBits,  "BITS",  "A Bit Reduction",U,0,127,0, F_BITS,nullptr,1) \
X(bWave,  "TABLE", "B Table",        E,0,21,0,  F_NUM, N_TABLE,0) \
X(bPos,   "POS",   "B Position",     U,0,127,0, F_NUM, nullptr,1) \
X(bMode,  "WARP",  "B Warp Mode",    E,0,9,0,   F_NUM, N_WARP,0) \
X(bWarp,  "AMOUNT","B Warp",         U,0,127,0, F_NUM, nullptr,1) \
X(bBits,  "BITS",  "B Bit Reduction",U,0,127,0, F_BITS,nullptr,1) \
X(bSemi,  "SEMI",  "B Semitones",    B,-36,36,0,F_WSEMI,nullptr,1) \
X(bFine,  "FINE",  "B Fine",         B,-64,64,0,F_CENT,nullptr,1) \
X(mix,    "A / B", "Oscillator Mix", U,0,127,0, F_PCT, nullptr,1) \
X(sub,    "SUB",   "Sub Level",      U,0,127,0, F_PCT, nullptr,1) \
X(subOct, "SUB OCT","Sub Octave",    E,0,1,0,   F_NUM, N_SUB,0) \
X(noise,  "NOISE", "Noise Level",    U,0,127,0, F_PCT, nullptr,1) \
X(nColor, "COLOR", "Noise Color",    B,-64,64,0,F_NUM, nullptr,1) \
X(uni,    "UNISON","Unison Voices",  E,0,6,0,   F_NUM, N_UNI,0) \
X(uDet,   "DETUNE","Unison Detune",  U,0,127,30,F_NUM, nullptr,1) \
X(uWid,   "WIDTH", "Unison Width",   U,0,127,90,F_PCT, nullptr,1) \
X(phase,  "PHASE", "Phase Mode",     E,0,1,1,   F_NUM, N_PHASE,0) \
X(digi,   "CORE",  "Oscillator Core",E,0,1,0,   F_NUM, N_CHAR,0) \
X(wAtk,   "ATK",   "Wave Env Attack",U,0,127,0, F_TIME,nullptr,1) \
X(wDec,   "DEC",   "Wave Env Decay", U,0,127,64,F_TIME,nullptr,1) \
X(wAmtA,  "TO A",  "Wave Env To A",  B,-64,64,0,F_NUM, nullptr,1) \
X(wAmtB,  "TO B",  "Wave Env To B",  B,-64,64,0,F_NUM, nullptr,1) \
X(pitch,  "PITCH", "Pitch",          B,-48,48,0,F_SEMI,nullptr,1) \
X(fine,   "FINE",  "Fine Tune",      B,-64,64,0,F_CENT,nullptr,1) \
X(pAmt,   "SWEEP", "Pitch Sweep",    B,-64,64,0,F_DROP,nullptr,1) \
X(pTime,  "TIME",  "Pitch Time",     U,0,127,56,F_TIME,nullptr,1) \
X(pCurve, "CURVE", "Pitch Curve",    U,0,127,64,F_NUM, nullptr,1) \
X(sAmt,   "SPRING","Spring Amount",  B,-64,64,0,F_SPR, nullptr,1) \
X(sRate,  "RATE",  "Spring Rate",    U,0,127,50,F_SPRR,nullptr,1) \
X(sDamp,  "DAMP",  "Spring Damping", U,0,127,64,F_NUM, nullptr,1) \
X(quant,  "QUANT", "Pitch Quantize", E,0,8,0,   F_NUM, N_QUANT,0) \
X(port,   "GLIDE", "Portamento",     U,0,127,40,F_TIME,nullptr,1) \
X(portM,  "GLIDE", "Portamento Mode",E,0,2,0,   F_NUM, N_PORT,0) \
X(voice,  "VOICE", "Voice Mode",     E,0,2,0,   F_NUM, N_VOICE,0) \
X(bend,   "BEND",  "Bend Range",     I,0,48,12, F_NUM, nullptr,0) \
X(atk,    "ATK",   "Amp Attack",     U,0,127,0, F_TIME,nullptr,1) \
X(hold,   "HOLD",  "Amp Hold",       U,0,127,20,F_TIME,nullptr,1) \
X(dec,    "DEC",   "Amp Decay",      U,0,127,80,F_TIME,nullptr,1) \
X(sus,    "SUS",   "Amp Sustain",    U,0,127,90,F_PCT, nullptr,1) \
X(rel,    "REL",   "Amp Release",    U,0,127,45,F_TIME,nullptr,1) \
X(snap,   "SNAP",  "Amp Curve",      U,0,127,60,F_NUM, nullptr,1) \
X(vol,    "VOL",   "Volume",         U,0,127,100,F_VOL,nullptr,1) \
X(pan,    "PAN",   "Pan",            B,-64,64,0,F_NUM, nullptr,1) \
X(base,   "BASE",  "Filter Base",    U,0,127,0, F_CUT, nullptr,1) \
X(width,  "WIDTH", "Filter Width",   U,0,127,127,F_NUM,nullptr,1) \
X(hpq,    "HP Q",  "Highpass Q",     U,0,127,0, F_NUM, nullptr,1) \
X(lpq,    "LP Q",  "Lowpass Q",      U,0,127,0, F_NUM, nullptr,1) \
X(fAtk,   "ATK",   "Filter Attack",  U,0,127,0, F_TIME,nullptr,1) \
X(fDec,   "DEC",   "Filter Decay",   U,0,127,60,F_TIME,nullptr,1) \
X(bOfs,   "BASE+", "Filter Base Env",B,-64,64,0,F_NUM, nullptr,1) \
X(wOfs,   "WIDTH+","Filter Width Env",B,-64,64,0,F_NUM,nullptr,1) \
X(track,  "TRACK", "Filter Tracking",E,0,3,0,   F_NUM, N_TRACK,0) \
X(slope,  "SLOPE", "Filter Slope",   E,0,1,1,   F_NUM, N_SLOPE,0) \
X(drive,  "DIST",  "Distortion",     B,-64,64,0,F_DRIVE,nullptr,1) \
X(drvT,   "TYPE",  "Distortion Type",E,0,3,0,   F_NUM, N_DRV,0) \
X(srr,    "SRR",   "Sample Rate Red.",U,0,127,0,F_SRR, nullptr,1) \
X(body,   "MATERIAL","Body Material",E,0,4,0,   F_NUM, N_BODY,0) \
X(bodyM,  "MIX",   "Body Mix",       U,0,127,0, F_PCT, nullptr,1) \
X(bodyD,  "RING",  "Body Ring",      U,0,127,60,F_NUM, nullptr,1) \
X(bodyT,  "TUNE",  "Body Tune",      B,-36,36,0,F_SEMI,nullptr,1) \
X(eqF,    "FREQ",  "EQ Frequency",   U,0,127,64,F_EQF, nullptr,1) \
X(eqG,    "GAIN",  "EQ Gain",        B,-64,64,0,F_DB24,nullptr,1) \
X(flM,    "MIX",   "Flanger Mix",    U,0,127,0, F_PCT, nullptr,1) \
X(flR,    "RATE",  "Flanger Rate",   U,0,127,40,F_FRATE,nullptr,1) \
X(flD,    "DEPTH", "Flanger Depth",  U,0,127,64,F_NUM, nullptr,1) \
X(flF,    "FDBK",  "Flanger Feedback",B,-64,64,20,F_NUM,nullptr,1) \
X(dSnd,   "SEND",  "Delay Send",     B,-64,64,0,F_NUM, nullptr,1) \
X(dTim,   "TIME",  "Delay Time",     U,0,127,48,F_BEAT,nullptr,1) \
X(dFb,    "FDBK",  "Delay Feedback", U,0,127,30,F_NUM, nullptr,1) \
X(dBas,   "BASE",  "Delay Base",     U,0,127,20,F_CUT, nullptr,1) \
X(dWid,   "WIDTH", "Delay Width",    U,0,127,110,F_NUM,nullptr,1) \
X(rMix,   "MIX",   "Reverb Mix",     U,0,127,0, F_PCT, nullptr,1) \
X(rSize,  "SIZE",  "Reverb Size",    U,0,127,60,F_NUM, nullptr,1) \
X(rDec,   "DECAY", "Reverb Decay",   U,0,127,60,F_NUM, nullptr,1) \
X(squash, "SQUASH","Squash",         U,0,127,0, F_PCT, nullptr,1) \
X(clip,   "CLIP",  "Clipper Drive",  U,0,127,0, F_CLIP,nullptr,1) \
X(out,    "OUT",   "Output Level",   U,0,127,100,F_VOL,nullptr,0) \
X(l1Dest, "DEST",  "LFO1 Dest",      I,0,96,0,  F_NUM, nullptr,0) \
X(l1Trig, "TRIG",  "LFO1 Trig",      E,0,4,1,   F_NUM, N_LTRIG,0) \
X(l1Wave, "WAVE",  "LFO1 Wave",      E,0,11,1,  F_NUM, N_LWAVE,0) \
X(l1Mult, "MULT",  "LFO1 Mult",      E,0,8,3,   F_NUM, N_MULT,0) \
X(l1Spd,  "SPD",   "LFO1 Speed",     U,0,127,32,F_NUM, nullptr,1) \
X(l1Intl, "INTL",  "LFO1 Interlace", U,0,127,0, F_NUM, nullptr,1) \
X(l1Dpth, "DPTH",  "LFO1 Depth",     B,-64,64,0,F_NUM, nullptr,1) \
X(l2Dest, "DEST",  "LFO2 Dest",      I,0,96,0,  F_NUM, nullptr,0) \
X(l2Trig, "TRIG",  "LFO2 Trig",      E,0,4,1,   F_NUM, N_LTRIG,0) \
X(l2Wave, "WAVE",  "LFO2 Wave",      E,0,11,1,  F_NUM, N_LWAVE,0) \
X(l2Mult, "MULT",  "LFO2 Mult",      E,0,8,3,   F_NUM, N_MULT,0) \
X(l2Spd,  "SPD",   "LFO2 Speed",     U,0,127,32,F_NUM, nullptr,1) \
X(l2Intl, "INTL",  "LFO2 Interlace", U,0,127,0, F_NUM, nullptr,1) \
X(l2Dpth, "DPTH",  "LFO2 Depth",     B,-64,64,0,F_NUM, nullptr,1) \
X(l3Dest, "DEST",  "LFO3 Dest",      I,0,96,0,  F_NUM, nullptr,0) \
X(l3Trig, "TRIG",  "LFO3 Trig",      E,0,4,1,   F_NUM, N_LTRIG,0) \
X(l3Wave, "WAVE",  "LFO3 Wave",      E,0,11,1,  F_NUM, N_LWAVE,0) \
X(l3Mult, "MULT",  "LFO3 Mult",      E,0,8,3,   F_NUM, N_MULT,0) \
X(l3Spd,  "SPD",   "LFO3 Speed",     U,0,127,32,F_NUM, nullptr,1) \
X(l3Intl, "INTL",  "LFO3 Interlace", U,0,127,0, F_NUM, nullptr,1) \
X(l3Dpth, "DPTH",  "LFO3 Depth",     B,-64,64,0,F_NUM, nullptr,1) \
X(vDest,  "VEL TO","Velocity Dest",  I,0,96,0,  F_NUM, nullptr,0) \
X(vAmt,   "AMT",   "Velocity Amount",B,-64,64,0,F_NUM, nullptr,0) \
X(vSens,  "VEL",   "Velocity To Volume",U,0,127,50,F_PCT,nullptr,0) \
X(xDest,  "X TO",  "Pad X Dest",     I,0,96,0,  F_NUM, nullptr,0) \
X(xAmt,   "AMT",   "Pad X Amount",   B,-64,64,32,F_NUM,nullptr,0) \
X(yDest,  "Y TO",  "Pad Y Dest",     I,0,96,0,  F_NUM, nullptr,0) \
X(yAmt,   "AMT",   "Pad Y Amount",   B,-64,64,32,F_NUM,nullptr,0) \
X(padX,   "PAD X", "Pad X",          B,-64,64,0,F_NUM, nullptr,0) \
X(padY,   "PAD Y", "Pad Y",          B,-64,64,0,F_NUM, nullptr,0) \
X(seqM,   "SEQ",   "Sequencer Mode", E,0,2,0,   F_NUM, N_SEQ,0) \
X(seqR,   "RATE",  "Sequencer Rate", E,0,5,3,   F_NUM, N_RATE,0) \
X(seqL,   "LEN",   "Sequencer Length",I,1,16,16,F_NUM, nullptr,0) \
X(seqS,   "SWING", "Sequencer Swing",U,0,127,0, F_PCT, nullptr,0) \
X(tempo,  "BPM",   "Fallback Tempo", I,60,200,130,F_NUM,nullptr,0)

enum ParamId {
#define X(id,...) p_##id,
    ELASTO_PARAMS(X)
#undef X
    kNumParams
};

struct ParamInfo { const char* key; const char* label; const char* name; Kind kind; float min, max, def; Fmt fmt; const char* const* names; bool mod; };

static const ParamInfo kParams[kNumParams] = {
#define X(id,label,name,kind,mn,mx,df,fmt,names,mod) { #id, label, name, kind, mn, mx, df, fmt, names, mod != 0 },
    ELASTO_PARAMS(X)
#undef X
};

inline float toNorm(int p, float v) { const ParamInfo& i = kParams[p]; float n = (v - i.min) / (i.max - i.min); return n < 0 ? 0 : n > 1 ? 1 : n; }
inline float fromNorm(int p, float n) { const ParamInfo& i = kParams[p]; float v = i.min + n * (i.max - i.min); return (i.kind == E || i.kind == I) ? std::floor(v + 0.5f) : v; }
inline int findParam(const char* key, size_t len) {
    for (int i = 0; i < kNumParams; ++i) if (std::strlen(kParams[i].key) == len && !std::strncmp(kParams[i].key, key, len)) return i;
    return -1;
}

// ---- modulation destinations: entry 0 is "none", the rest are every modulatable parameter in table order
struct DestList {
    int count = 1; int id[kNumParams + 1]; int indexOf[kNumParams];
    DestList() { id[0] = -1; for (int i = 0; i < kNumParams; ++i) { indexOf[i] = 0; if (kParams[i].mod) { indexOf[i] = count; id[count++] = i; } } }
};
inline const DestList& dests() { static const DestList d; return d; }
inline bool isDest(int p) { return p==p_l1Dest||p==p_l2Dest||p==p_l3Dest||p==p_vDest||p==p_xDest||p==p_yDest; }
// Parameters that make no sense to lock per step.
inline bool lockable(int p) { return !(p==p_out||p==p_voice||p==p_bend||p>=p_vDest); }

// ---- unit mappings (n = normalised 0..1)
inline float tTime(float n)   { return 0.0005f * std::pow(20000.0f, n); }                 // 0.5 ms .. 10 s
inline float tCut(float n)    { return 20.0f * std::pow(1000.0f, n); }                    // 20 Hz .. 20 kHz
inline float tSpringHz(float n){ return 1.0f * std::pow(80.0f, n); }                      // 1 .. 80 Hz
inline float tDriveDb(float n){ float b = 2*n-1; return b < 0 ? b * 24.0f : b * 42.0f; }
inline float tBits(float n)   { return 12.0f - 11.0f * n; }
inline float tSrr(float n)    { return 2800.0f * std::pow(24000.0f/2800.0f, 1.0f - n); }
inline float tFlRate(float n) { return 0.03f * std::pow(300.0f, n); }
inline float tVolDb(float n)  { return n <= 0.0001f ? -120.0f : 40.0f * std::log10(n * 1.27f); } // 100 is unity
inline float tBeat(float n)   { float k = n * 127.0f; return (k < 0.5f ? 0.5f : k) / 64.0f; } // beats, 64 = one beat

inline void formatValue(int p, float v, char* o, size_t sz) {
    const ParamInfo& i = kParams[p]; const float n = toNorm(p, v), b = 2*n-1;
    if (isDest(p)) { int k = (int)(v + 0.5f); std::snprintf(o, sz, "%s", k <= 0 || k >= dests().count ? "NONE" : kParams[dests().id[k]].name); return; }
    if (i.kind == E) { std::snprintf(o, sz, "%s", i.names[(int)(v + 0.5f)]); return; }
    switch (i.fmt) {
    case F_PCT:   std::snprintf(o, sz, "%.0f %%", n*100); break;
    case F_TIME: { float t = tTime(n); if (p==p_hold && n > 0.995f) std::snprintf(o, sz, "INF"); else if (t < 0.0995f) std::snprintf(o, sz, "%.1f ms", t*1000); else if (t < 1) std::snprintf(o, sz, "%.0f ms", t*1000); else std::snprintf(o, sz, "%.2f s", t); break; }
    case F_CUT: case F_EQF: { float f = tCut(n); if (f < 1000) std::snprintf(o, sz, "%.0f Hz", f); else std::snprintf(o, sz, "%.1f kHz", f/1000); break; }
    case F_SEMI: case F_WSEMI: std::snprintf(o, sz, "%+.1f st", v); break;
    case F_CENT:  std::snprintf(o, sz, "%+.0f ct", b*100); break;
    case F_DROP:  std::snprintf(o, sz, "%+.1f st", b*64); break;
    case F_SPR:   std::snprintf(o, sz, "%+.1f st", b*24); break;
    case F_SPRR:  std::snprintf(o, sz, "%.1f Hz", tSpringHz(n)); break;
    case F_DB24:  std::snprintf(o, sz, "%+.1f dB", b*24); break;
    case F_DRIVE: std::snprintf(o, sz, "%+.1f dB", tDriveDb(n)); break;
    case F_CLIP:  std::snprintf(o, sz, "+%.1f dB", n*30); break;
    case F_VOL:   if (n < 0.001f) std::snprintf(o, sz, "-inf"); else std::snprintf(o, sz, "%+.1f dB", tVolDb(n)); break;
    case F_BITS:  if (n < 0.004f) std::snprintf(o, sz, "OFF"); else std::snprintf(o, sz, "%.1f bit", tBits(n)); break;
    case F_SRR:   if (n < 0.004f) std::snprintf(o, sz, "OFF"); else std::snprintf(o, sz, "%.1f kHz", tSrr(n)/1000); break;
    case F_BEAT:  std::snprintf(o, sz, "%.0f/64", v < 0.5f ? 0.5f : v); break;
    case F_FRATE: std::snprintf(o, sz, "%.2f Hz", tFlRate(n)); break;
    default:      if (i.kind == B) std::snprintf(o, sz, "%+.0f", v); else std::snprintf(o, sz, "%.0f", v);
    }
}

// ---- step pattern
static const int kSteps = 16;
static const float kNoLock = -1000.0f;
struct Step { bool trig = false, slide = false; int note = 0, vel = 100, gate = 50, ratchet = 1; float lock[kNumParams];
    Step() { clearLocks(); }
    void clearLocks() { for (float& l : lock) l = kNoLock; }
    bool hasLocks() const { for (float l : lock) if (l > kNoLock) return true; return false; } };
struct Pattern {
    Step s[kSteps];
    // text form: "trig,note,vel,gate,slide,ratchet;key=val;key=val|..." - locks are stored in knob units
    void parse(const char* t) {
        for (Step& st : s) st = Step();
        for (int i = 0; i < kSteps && *t; ++i) {
            int a=0,b=0,c=100,d=50,e=0,f=1;
            std::sscanf(t, "%d,%d,%d,%d,%d,%d", &a,&b,&c,&d,&e,&f);
            auto cl = [](int v, int lo, int hi) { return v < lo ? lo : v > hi ? hi : v; };
            s[i].trig = a != 0; s[i].note = cl(b,-36,36); s[i].vel = cl(c,1,127); s[i].gate = cl(d,1,100); s[i].slide = e != 0; s[i].ratchet = cl(f,1,8);
            while (*t && *t != '|' && *t != ';') ++t;
            while (*t == ';') {
                ++t; const char* eq = t; while (*eq && *eq != '=' && *eq != ';' && *eq != '|') ++eq;
                if (*eq == '=') { int p = findParam(t, (size_t)(eq - t)); if (p >= 0 && lockable(p)) s[i].lock[p] = toNorm(p, (float)std::atof(eq + 1)); }
                while (*t && *t != '|' && *t != ';') ++t;
            }
            if (*t == '|') ++t;
        }
    }
    template <class Str> void write(Str& o) const {
        char buf[64];
        for (int i = 0; i < kSteps; ++i) {
            std::snprintf(buf, sizeof buf, "%s%d,%d,%d,%d,%d,%d", i ? "|" : "", s[i].trig, s[i].note, s[i].vel, s[i].gate, s[i].slide, s[i].ratchet); o += buf;
            for (int p = 0; p < kNumParams; ++p) if (s[i].lock[p] > kNoLock) { std::snprintf(buf, sizeof buf, ";%s=%.2f", kParams[p].key, fromNorm(p, s[i].lock[p])); o += buf; }
        }
    }
};
} // namespace elasto
