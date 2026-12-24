// Elastomer - effect building blocks (all state is plain data, no allocation after prepare()).
#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <vector>

namespace elasto {
static const float kTau = 6.283185307f;
inline float clampf(float x, float a, float b) { return x < a ? a : x > b ? b : x; }
inline float dbToLin(float d) { return std::pow(10.0f, d * 0.05f); }
inline float fastTanh(float x) { x = clampf(x, -4.97f, 4.97f); const float s = x*x; return x * (135135 + s*(17325 + s*(378 + s))) / (135135 + s*(62370 + s*(3150 + s*28))); }

struct Noise { uint32_t s = 0x9E3779B9u; float operator()() { s ^= s << 13; s ^= s >> 17; s ^= s << 5; return (float)(int32_t)s * 4.656612e-10f; } };

// 2x half-band FIR, 47 taps
struct HalfBand {
    static const int N = 47, H = 12;                       // non-zero odd taps per side
    float c[H]; float buf[2 * 64]; int w = 0;
    HalfBand() { std::memset(buf, 0, sizeof buf); double s = 0; for (int i = 0; i < H; ++i) { const int k = 2*i + 1; const double x = 3.14159265358979 * k / 2, win = 0.42 + 0.5*std::cos(3.14159265358979*k/24.0) + 0.08*std::cos(2*3.14159265358979*k/24.0); c[i] = (float)(std::sin(x)/x * 0.5 * win); s += 2*c[i]; } for (float& v : c) v *= (float)(0.5 / s); }
    void reset() { std::memset(buf, 0, sizeof buf); }
    inline void push(float x) { w = (w + 1) & 63; buf[w] = buf[w + 64] = x; }
    inline float out() const { const float* p = buf + w + 64; float y = 0.5f * p[-23]; for (int i = 0; i < H; ++i) { const int k = 2*i+1; y += c[i] * (p[-23-k] + p[-23+k]); } return y; }
    inline float down(float a, float b) { push(a); push(b); return out(); }
    inline void up(float x, float& a, float& b) { push(2*x); a = out(); push(0); b = out(); }
};

// Topology-preserving state-variable filter. The band-pass state is softly limited so high Q sings instead of exploding.
struct Svf {
    float a = 0, b = 0;
    void reset() { a = b = 0; }
    inline void tick(float x, float g, float k, float& lp, float& bp, float& hp) {
        const float d = 1.0f / (1.0f + g * (g + k)); hp = (x - (g + k) * a - b) * d; const float v = g * hp; bp = v + a; a = bp + v; const float u = g * bp; lp = u + b; b = lp + u;
        if (a > 3.0f) a = 3.0f + (a - 3.0f) * 0.7f; else if (a < -3.0f) a = -3.0f + (a + 3.0f) * 0.7f;
    }
};
inline float svfG(float f, float sr) { return std::tan(3.14159265f * clampf(f, 5.0f, sr * 0.47f) / sr); }

struct DelayLine {
    std::vector<float> d; uint32_t mask = 0, w = 0;
    void alloc(size_t n) { size_t s = 64; while (s < n) s <<= 1; d.assign(s, 0.0f); mask = (uint32_t)s - 1; w = 0; }
    void clear() { std::fill(d.begin(), d.end(), 0.0f); }
    inline void write(float x) { d[w = (w + 1) & mask] = x; }
    inline float read(float n) const { const int i = (int)n; const float f = n - i; return d[(w - i) & mask] * (1 - f) + d[(w - i - 1) & mask] * f; }
};

// Modal body: ten tuned resonators whose partial ratios describe a material.
struct Body {
    static const int M = 10; float y1[2][M], y2[2][M], a1[M], a2[M], g[M]; float lastF = -1, lastD = -1; int lastT = -1;
    void reset() { std::memset(y1, 0, sizeof y1); std::memset(y2, 0, sizeof y2); lastF = -1; }
    void set(int type, float f0, float ring, float sr) {
        if (type == lastT && std::fabs(f0 - lastF) < 0.01f && std::fabs(ring - lastD) < 0.0005f) return; lastT = type; lastF = f0; lastD = ring;
        static const float R[5][M] = {
            {1,2.02f,3.08f,4.2f,5.38f,6.6f,7.9f,9.3f,10.8f,12.4f},              // rubber cord: slightly stiff string, dies fast
            {1,3.01f,5.04f,7.1f,9.2f,11.3f,13.5f,15.8f,18.1f,20.5f},             // closed plastic tube: odd modes
            {1,2.32f,4.25f,6.63f,9.38f,12.2f,15.6f,19.1f,23.0f,27.2f},           // wine-glass rim
            {1,1.58f,2.756f,3.9f,5.404f,7.1f,8.933f,11.2f,13.34f,18.64f},         // free bar plus plate modes
            {1,1.594f,2.136f,2.296f,2.653f,2.918f,3.156f,3.501f,3.6f,4.06f} };   // drum head
        static const float W[5][M] = { {1,.9f,.7f,.55f,.42f,.32f,.25f,.2f,.16f,.12f}, {1,.95f,.8f,.7f,.6f,.5f,.42f,.36f,.3f,.26f}, {.55f,1,.95f,.8f,.65f,.5f,.4f,.32f,.26f,.2f},
            {.28f,.5f,.85f,1,.95f,1,.8f,.75f,.6f,.5f}, {1,.8f,.7f,.6f,.5f,.45f,.4f,.35f,.3f,.28f} };
        static const float len[5] = {0.10f,0.22f,1.6f,2.4f,0.35f}, damp[5] = {0.75f,0.35f,0.10f,0.12f,0.30f};
        for (int m = 0; m < M; ++m) { const float f = f0 * R[type][m]; if (f > sr*0.45f) { g[m] = 0; a1[m] = a2[m] = 0; continue; }
            const float t60 = len[type] * std::pow(12.0f, 2*ring - 1) / (1 + damp[type] * m); const float r = std::exp(-6.9f / (t60 * sr)); const float w = kTau*f/sr;
            a1[m] = 2*r*std::cos(w); a2[m] = -r*r; g[m] = 1.4f * std::pow(1 - r, 0.72f) * std::sin(w) * (2.0f / std::sqrt(w + 0.02f)) * 0.26f * W[type][m]; } }
    inline void run(float& l, float& r) { float o[2] = {0,0}; const float in[2] = {l, r}; for (int c = 0; c < 2; ++c) for (int m = 0; m < M; ++m) { const float y = g[m]*in[c] + a1[m]*y1[c][m] + a2[m]*y2[c][m] + 1e-20f; y2[c][m] = y1[c][m]; y1[c][m] = y; o[(m & 1) ? 1-c : c] += y; o[c] += 0.4f*y; }
        l = fastTanh(o[0]); r = fastTanh(o[1]); }
};

// Eight-line feedback delay network. Small sizes collapse into a metallic resonator on purpose.
struct Reverb {
    DelayLine d[8]; float lp[8]; float size = 1; DelayLine ap[4];
    void prepare(float sr) { for (auto& x : d) x.alloc((size_t)(sr * 0.2f)); for (auto& x : ap) x.alloc((size_t)(sr*0.02f)); reset(); }
    void reset() { for (auto& x : d) x.clear(); for (auto& x : ap) x.clear(); std::memset(lp, 0, sizeof lp); }
    void run(float* L, float* R, int n, float sr, float mix0, float mix1, float sz, float dec) {
        static const float len[8] = {29.7f,37.1f,41.1f,43.7f,53.3f,59.9f,67.1f,73.9f}; const float tgt = 0.035f * std::pow(52.0f, sz); const float rt = 0.12f * std::pow(110.0f, dec);
        float gn[8]; for (int i = 0; i < 8; ++i) gn[i] = std::pow(10.0f, -3.0f * len[i]*0.001f*tgt / rt); const float dampC = clampf(1 - std::exp(-kTau * 9500.0f / sr), 0, 1);
        static const float apl[4] = {3.1f,4.7f,3.7f,5.3f};
        for (int s = 0; s < n; ++s) { size += (tgt - size) * 0.0006f; const float m = mix0 + (mix1-mix0)*s/n; float x[2] = {L[s], R[s]};
            for (int k = 0; k < 4; ++k) { const float z = ap[k].read(apl[k]*0.001f*sr*std::min(1.0f,size)+1), v = x[k&1] - 0.6f*z; ap[k].write(v); x[k&1] = z + 0.6f*v; }
            float o[8]; for (int i = 0; i < 8; ++i) { const float v = d[i].read(std::max(2.0f, len[i]*0.001f*sr*size)); lp[i] += dampC * (v - lp[i]) + 1e-20f; o[i] = lp[i]; }
            const float wl = o[0]-o[2]+o[4]-o[6], wr = o[1]-o[3]+o[5]-o[7];
            for (int h = 1; h < 8; h <<= 1) for (int i = 0; i < 8; i += 2*h) for (int j = i; j < i+h; ++j) { const float a = o[j], b = o[j+h]; o[j] = a+b; o[j+h] = a-b; }
            for (int i = 0; i < 8; ++i) d[i].write(clampf(o[i]*0.35355339f*gn[i] + x[i&1]*0.5f, -4, 4));
            L[s] = L[s]*(1-m*0.6f) + wl*m*0.8f; R[s] = R[s]*(1-m*0.6f) + wr*m*0.8f; } }
};

// Three-band upward + downward compressor behind a single knob.
struct Squash {
    struct LR { Svf s[2]; }; LR lo[2], hi[2], lo2[2], hi2[2], apA[2], apB[2]; float env[3] = {0,0,0}, gain[3] = {1,1,1};
    void reset() { *this = Squash(); }
    void run(float* L, float* R, int n, float sr, float amt) {
        const float g1 = svfG(120, sr), g2 = svfG(2600, sr), k = 1.41421356f; float tg[3], pk[3] = {0,0,0}, b[3][2][16]; float* io[2] = {L, R};
        for (int c = 0; c < 2; ++c) for (int i = 0; i < n; ++i) { float l, bp, h, x = io[c][i], low, mid, high;
            lo[c].s[0].tick(x,g1,k,l,bp,h); const float hh = h; lo[c].s[1].tick(l,g1,k,l,bp,h); low = l; hi[c].s[0].tick(hh,g1,k,l,bp,h); const float up = h;
            lo2[c].s[0].tick(up,g2,k,l,bp,h); const float h3 = h; lo2[c].s[1].tick(l,g2,k,l,bp,h); mid = l; hi2[c].s[0].tick(h3,g2,k,l,bp,h); high = h;
            apA[c].s[0].tick(low,g2,k,l,bp,h); low = l - k*bp + h;                                     // phase-align the low band with the upper split
            b[0][c][i] = low; b[1][c][i] = mid; b[2][c][i] = high; pk[0] = std::max(pk[0], std::fabs(low)); pk[1] = std::max(pk[1], std::fabs(mid)); pk[2] = std::max(pk[2], std::fabs(high)); }
        static const float mk[3] = {1.5f,1.0f,4.0f};
        for (int q = 0; q < 3; ++q) { const float ca = 1-std::exp(-n/(sr*(q==0?0.006f:0.0012f))), cr = 1-std::exp(-n/(sr*(q==0?0.09f:0.05f))); env[q] += (pk[q]-env[q]) * (pk[q] > env[q] ? ca : cr) + 1e-12f;
            const float db = 20*std::log10(env[q]+1e-7f); float g = 0; if (db < -28) g = std::min(q == 0 ? 9.0f : 17.0f, (-28-db)*0.5f) * clampf((db+72)/24, 0, 1); else if (db > -14) g = -(db+14)*0.6f;
            tg[q] = dbToLin((g + mk[q]) * amt); }
        for (int i = 0; i < n; ++i) { const float t = (i+1.0f)/n; float o[2] = {0,0}; for (int q = 0; q < 3; ++q) { const float g = gain[q] + (tg[q]-gain[q])*t; o[0] += b[q][0][i]*g; o[1] += b[q][1][i]*g; } L[i] = o[0]; R[i] = o[1]; }
        for (int q = 0; q < 3; ++q) gain[q] = tg[q]; }
};
} // namespace elasto
