#include "Wavetables.hpp"
#include <algorithm>
#include <cstdio>
#include <cstring>
#ifdef _WIN32
# define WIN32_LEAN_AND_MEAN
# define NOMINMAX
# include <windows.h>
#endif

namespace elasto {
typedef std::complex<float> cf;
FILE* openUtf8(const char* path, const char* mode) {
#ifdef _WIN32
    wchar_t w[1024], m[8]; if (MultiByteToWideChar(CP_UTF8, 0, path, -1, w, 1024) > 0 && MultiByteToWideChar(CP_UTF8, 0, mode, -1, m, 8) > 0) return _wfopen(w, m);
#endif
    return std::fopen(path, mode);
}
static const float kPi = 3.14159265358979f, k2Pi = 6.28318530717959f;

void fft(cf* a, int n, bool inv) {
    for (int i = 1, j = 0; i < n; ++i) { int bit = n >> 1; for (; j & bit; bit >>= 1) j ^= bit; j ^= bit; if (i < j) std::swap(a[i], a[j]); }
    static const std::vector<cf> tw = [] { std::vector<cf> t(kTopSize/2); for (int k = 0; k < kTopSize/2; ++k) { const double x = -2 * 3.14159265358979323846 * k / kTopSize; t[k] = cf((float)std::cos(x), (float)std::sin(x)); } return t; }();
    for (int len = 2; len <= n; len <<= 1) {
        const int h = len / 2, st = kTopSize / len; const float sg = inv ? -1.0f : 1.0f;
        for (int i = 0; i < n; i += len) for (int k = 0; k < h; ++k) {
            const cf w = tw[k*st], x = a[i+k+h], u = a[i+k]; const float wi = w.imag()*sg; const cf v(x.real()*w.real() - x.imag()*wi, x.real()*wi + x.imag()*w.real()); a[i+k] = u + v; a[i+k+h] = u - v; }
    }
    if (inv) for (int i = 0; i < n; ++i) a[i] /= (float)n;
}

void Wavetable::build(const std::vector<std::array<float, kTopSize>>& fr) {
    for (int L = 0; L < kLevels; ++L) { size[L] = levelSize(L); level[L].assign((size_t)kFrames * (size[L] + 1), 0.0f); }
    std::vector<cf> s(kTopSize), b(kTopSize);
    const int nf = (int)fr.size();
    for (int f = 0; f < kFrames; ++f) {
        // Resample the frame axis so every table has kFrames positions.
        const float x = nf > 1 ? (float)f * (nf - 1) / (kFrames - 1) : 0.0f; const int i0 = std::min((int)x, nf - 1), i1 = std::min(i0 + 1, nf - 1); const float fx = x - i0;
        for (int i = 0; i < kTopSize; ++i) s[i] = fr[i0][i] * (1 - fx) + fr[i1][i] * fx;
        fft(s.data(), kTopSize, false);
        for (int L = 0; L < kLevels; ++L) {
            const int n = size[L], h = std::min(levelHarm(L), n / 2 - 1);
            std::fill(b.begin(), b.begin() + n, cf(0, 0));
            for (int k = 1; k <= h; ++k) { const cf c = s[k] * ((float)n / kTopSize); b[k] = c; b[n-k] = std::conj(c); }
            fft(b.data(), n, true);
            float* o = level[L].data() + f * (n + 1);
            for (int i = 0; i < n; ++i) o[i] = b[i].real();
            o[n] = o[0];
        }
    }
}

// ------------------------------------------------------------------ factory tables
namespace {
struct Rng { uint32_t s; explicit Rng(uint32_t x) : s(x) {} float operator()() { s ^= s << 13; s ^= s >> 17; s ^= s << 5; return (float)(s >> 8) / 16777216.0f; } };
typedef std::array<float, kTopSize> Frame;
inline float saw(float p) { return 1 - 2 * p; }
inline float frac(float x) { return x - std::floor(x); }
inline float lerp(float a, float b, float t) { return a + (b - a) * t; }
inline float smooth(float x) { return x < 0 ? 0 : x > 1 ? 1 : x * x * (3 - 2 * x); }

void additive(Frame& o, const std::vector<float>& amp, const std::vector<float>& ph) {
    std::vector<cf> b(kTopSize, cf(0,0));
    for (size_t k = 1; k < amp.size() && k < kTopSize/2; ++k) { cf c = std::polar(amp[k] * kTopSize * 0.5f, k2Pi * ph[k] - kPi/2); b[k] = c; b[kTopSize-k] = std::conj(c); }
    fft(b.data(), kTopSize, true);
    for (int i = 0; i < kTopSize; ++i) o[i] = b[i].real();
}
// Vocal-tract style spectrum: three resonant peaks over a glottal roll-off, written for a ~110 Hz fundamental.
void formant(Frame& o, const float (*v)[3], int nv, float t, float scale, float tilt) {
    const float x = t * (nv - 1); const int i = std::min((int)x, nv - 2); const float f = smooth(x - i);
    std::vector<float> a(400, 0.0f), p(400, 0.0f);
    for (int k = 1; k < 400; ++k) {
        const float hz = 110.0f * k; float s = 0.02f / k;
        static const float g[3] = { 1.0f, 0.65f, 0.4f };
        for (int j = 0; j < 3; ++j) { const float c = lerp(v[i][j], v[i+1][j], f) * scale, bw = 45 + c * 0.06f, d = (hz - c) / bw; s += g[j] / (1 + d * d); }
        a[k] = s * std::pow((float)k, -tilt); p[k] = 0.25f * std::sin(k * 1.7f) ;
    }
    a[1] = std::max(a[1], 0.35f);
    additive(o, a, p);
}

void makeFrame(int table, float t, Frame& o) {
    const float N = kTopSize;
    #define FOR for (int i = 0; i < kTopSize; ++i) { const float p = i / N; (void)p;
    switch (table) {
    case 0: { // SHAPES: sine > triangle > saw > square > spike
        const float x = t * 4; const int k = std::min((int)x, 3); const float f = x - k;
        auto sh = [](int w, float p) { switch (w) { case 0: return std::sin(k2Pi*p); case 1: return p < .25f ? 4*p : p < .75f ? 2-4*p : 4*p-4; case 2: return saw(p); case 3: return p < .5f ? .8f : -.8f; default: return p < .06f ? 1.f : -.06f; } };
        FOR o[i] = lerp(sh(k,p), sh(k+1,p), f); } break; }
    case 1: { // LATEX: a rubbery resonance stretched across each cycle
        const float r = 1 + t * 15, d = 1.5f + t * 4;
        FOR o[i] = std::tanh(1.8f * (std::sin(k2Pi*p) * (0.9f - .5f*t) + std::sin(k2Pi*p*r) * std::exp(-d*p) * std::sin(kPi*p) * 1.8f)); } break; }
    case 2: { // BUBBLE: chirp rising inside the cycle
        const float q = 1 + t * 4.0f, m = 1 + std::floor(t * 6.99f), m2 = m + 1, f = frac(t * 6.99f);
        FOR const float c = std::pow(p, q), w = std::pow(std::sin(kPi*p), 0.6f); o[i] = w * lerp(std::sin(k2Pi*c*m), std::sin(k2Pi*c*m2), f); } break; }
    case 3: { // ELASTIC: self-modulating sine, snapping towards a stretched saw
        const float b = t * 1.6f;
        FOR float y = 0; for (int k = 0; k < 24; ++k) y = .5f*y + .5f*std::sin(k2Pi*p + b*y); o[i] = y + .35f*t*std::sin(k2Pi*2*p + 3*t*y); } break; }
    case 4: { static const float v[5][3] = {{730,1090,2440},{530,1840,2480},{270,2290,3010},{570,840,2410},{300,870,2240}}; formant(o, v, 5, t, 1.0f, 0.25f); break; }
    case 5: { // SQUEAK: hard-synced sine with a rounded tail, like a pinched balloon neck
        const float r = 1 + t * 11; FOR const float e = 1 - std::pow(p, 6.0f); o[i] = e * (std::sin(k2Pi*p*r) + .35f*std::sin(k2Pi*p*r*2.0f)); } break; }
    case 6: { // SHEET METAL: dense stretched partials, re-weighted across the table
        std::vector<float> a(520, 0.0f), ph(520, 0.0f); Rng r(9177); a[1] = .5f - .3f*t;
        for (int n = 1; n < 60; ++n) { const int k = (int)std::lround(std::pow((float)n, 1.52f)); const float w = r(), c = r(), z = r(); if (k >= 520) break;
            const float centre = std::pow(520.0f, .15f + .75f*t), d = std::log2(k / centre); a[k] += (.3f + w) * std::exp(-d*d*.35f) * .5f * (.55f + .45f*std::sin(k2Pi*(c + t*2))); ph[k] = z; }
        additive(o, a, ph); break; }
    case 7: { // GLASS: a few widely spaced partials
        static const int q[8] = {1,3,7,13,21,34,55,89}; std::vector<float> a(100, 0.0f), ph(100, 0.0f);
        for (int n = 0; n < 8; ++n) { const float d = n - t * 7; a[q[n]] = std::exp(-d*d*.32f) + (n == 0 ? .45f : 0); ph[q[n]] = n * .13f; } additive(o, a, ph); break; }
    case 8: { // PLASTIC: hollow double pulse, moulded edges
        const float w = .5f - .46f*t, g = .08f + .3f*t; FOR float s = (p < w ? 1.f : -1.f) - .75f * (frac(p - g) < w ? 1.f : -1.f); o[i] = s * .6f + .25f*std::sin(k2Pi*p); } break; }
    case 9: { // FIZZ: noise band climbing the harmonic series
        std::vector<float> a(900, 0.0f), ph(900, 0.0f); Rng r(4242); const float c = 3 + 500 * t * t, w = 4 + c * .55f; a[1] = .3f*(1-t);
        for (int k = 1; k < 900; ++k) { const float d = (k - c) / w, u = r(); ph[k] = r(); a[k] += std::exp(-d*d) * (.2f + u) / std::sqrt(w) * 1.6f; } additive(o, a, ph); break; }
    case 10:{ // SUGAR: saws stacked in octaves, sweetness moves upward
        FOR float s = 0; for (int k = 0; k < 6; ++k) { const float d = k - t*5; s += saw(frac(p * (1 << k) + k*.11f)) * std::exp(-d*d*.45f); } o[i] = s + .3f*std::sin(k2Pi*p)*t; } break; }
    case 11:{ // CHIP: triangle, narrowing pulses, then triangle AND pulse
        const float x = t * 6; const int k = std::min((int)x, 5); const float f = x - k;
        auto sh = [](int w, float p) { static const float pw[6] = {0,.5f,.25f,.125f,.0625f,0}; if (w == 0) { float v = p < .5f ? 4*p-1 : 3-4*p; return std::floor(v*8)/8; }
            if (w < 5) return p < pw[w] ? .85f : -.85f; const int tri = (int)((p < .5f ? p*2 : 2-p*2) * 255); const int ramp = (int)(p*255); return ((tri & ramp) / 127.5f - (w == 5 ? .7f : 1.0f)); };
        FOR o[i] = k < 5 ? lerp(sh(k,p), sh(k+1,p), f) : sh(5,p) * (1-f) + f * (((int)(p*255) ^ (int)(frac(p*3)*255)) / 127.5f - 1); } break; }
    case 12:{ const float I = t * 5; FOR o[i] = std::sin(k2Pi*p + I*std::sin(k2Pi*7*p)) + .3f*t*std::sin(k2Pi*4*p + I*.6f*std::sin(k2Pi*11*p)); } break; }
    case 13:{ const float I = t * 7; FOR const float m = std::sin(k2Pi*p + 1.2f*t*std::sin(k2Pi*3*p)); o[i] = std::sin(k2Pi*p + I*m) + .5f*std::sin(k2Pi*2*p + I*1.3f*m*m); } break; }
    case 14:{ const float r = 1 + 9*t; FOR o[i] = saw(frac(p*r)) * (1 - .5f*p*t); } break; }
    case 15:{ // SHARDS: random staircase, finer with position
        const float x = t * 5; const int k = std::min((int)x, 4); const float f = x - k; float v[2][128]; for (int q = 0; q < 2; ++q) { Rng r(777 + 31*(k+q)); for (float& z : v[q]) z = r()*2-1; }
        const int n0 = 4 << k, n1 = 4 << (k+1 > 4 ? 4 : k+1); FOR o[i] = lerp(v[0][(int)(p*n0)], v[1][(int)(p*n1)], f) + .4f*std::sin(k2Pi*p); } break; }
    case 16:{ const float g = 1 + 11*t; FOR o[i] = std::sin(kPi/2 * g * (std::sin(k2Pi*p) + .12f*t)); } break; }
    case 17:{ static const float v[6][3] = {{340,900,2700},{300,2900,3700},{950,1500,3300},{420,1100,2900},{620,2400,3400},{260,3200,4100}}; formant(o, v, 6, t, 1.45f, 0.1f); break; }
    case 18:{ // HOLLOW: odd harmonics with a travelling notch
        std::vector<float> a(400, 0.0f), ph(400, 0.0f); const float c = 1.5f * std::pow(40.0f, t); for (int k = 1; k < 400; k += 2) { const float d = std::log2(k / c); a[k] = (1 - .97f*std::exp(-d*d*2.5f)) / std::pow((float)k, 1.05f - .35f*t); } additive(o, a, ph); break; }
    default:{ // ZIPPER: quantised ramp with teeth
        const float n = 2 * std::pow(40.0f, t); FOR const float q = std::floor(p*n) / n; o[i] = 1 - 2*q - .6f*t*(frac(p*n) - .5f)*2 + .25f*std::sin(k2Pi*p); } break; }
    }
    #undef FOR
    // Even out loudness between frames so morphing does not jump: remove DC, then match RMS within a peak ceiling.
    float dc = 0, pk = 1e-6f, rms = 0; for (float x : o) dc += x; dc /= N;
    for (float& x : o) { x -= dc; pk = std::max(pk, std::fabs(x)); rms += x*x; } rms = std::sqrt(rms / N) + 1e-6f;
    const float g = std::min(1.0f / pk, 0.6f / rms); for (float& x : o) x *= g;
}
} // namespace

const TableBank& TableBank::get() {
    static const TableBank bank = [] {
        TableBank b; std::vector<Frame> fr(kFrames);
        for (int k = 0; k < kFactoryTables; ++k) { for (int f = 0; f < kFrames; ++f) makeFrame(k, (float)f / (kFrames - 1), fr[f]); b.t.emplace_back(new Wavetable); b.t.back()->build(fr); }
        return b;
    }();
    return bank;
}

// ------------------------------------------------------------------ user tables
UserTable::UserTable() { for (int i = 0; i < kUserSize; ++i) data[i] = std::sin(k2Pi * i / kUserSize); }

static const char* B64 = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
// Two base64 characters per sample = 12 bits, which is also the DigiPRO word length.
std::string UserTable::encode() const {
    char h[16]; std::snprintf(h, sizeof h, "%d:", frames); std::string s = h; s.reserve(frames * kUserSize * 2 + 8);
    for (int i = 0; i < frames * kUserSize; ++i) { int v = (int)std::lround(std::max(-1.0f, std::min(1.0f, data[i])) * 2047) + 2048; s += B64[v >> 6]; s += B64[v & 63]; }
    return s;
}
bool UserTable::decode(const char* s) {
    int f = 0; const char* c = std::strchr(s, ':'); if (!c || std::sscanf(s, "%d", &f) != 1 || f < 1 || f > kFrames) return false; ++c;
    if (std::strlen(c) < (size_t)f * kUserSize * 2) return false;
    static const std::array<int8_t, 256> dec = [] { std::array<int8_t, 256> d; d.fill(0); for (int i = 0; i < 64; ++i) d[(uint8_t)B64[i]] = (int8_t)i; return d; }();
    frames = f; for (int i = 0; i < f * kUserSize; ++i) data[i] = (dec[(uint8_t)c[i*2]] * 64 + dec[(uint8_t)c[i*2+1]] - 2048) / 2047.0f;
    return true;
}
std::unique_ptr<Wavetable> UserTable::render() const {
    std::vector<Frame> fr(frames); std::vector<cf> a(kUserSize), b(kTopSize);
    for (int f = 0; f < frames; ++f) {
        for (int i = 0; i < kUserSize; ++i) a[i] = frame(f)[i]; fft(a.data(), kUserSize, false);
        std::fill(b.begin(), b.end(), cf(0,0)); for (int k = 1; k < kUserSize/2; ++k) { cf c = a[k] * (float)(kTopSize / kUserSize); b[k] = c; b[kTopSize-k] = std::conj(c); }
        fft(b.data(), kTopSize, true); for (int i = 0; i < kTopSize; ++i) fr[f][i] = b[i].real();
    }
    std::unique_ptr<Wavetable> w(new Wavetable); w->build(fr); return w;
}
void UserTable::fromFactory(int t) {
    const Wavetable& w = *TableBank::get().t[t]; frames = 16; const int L = 2, step = w.size[L] / kUserSize; // 256 harmonics
    for (int f = 0; f < frames; ++f) { const float* s = w.frame(L, (int)std::lround(f * (kFrames - 1) / (float)(frames - 1))); for (int i = 0; i < kUserSize; ++i) frame(f)[i] = s[i * step]; }
}
void UserTable::normalise(int f) {
    float dc = 0, pk = 1e-6f; float* d = frame(f); for (int i = 0; i < kUserSize; ++i) dc += d[i]; dc /= kUserSize;
    for (int i = 0; i < kUserSize; ++i) { d[i] -= dc; pk = std::max(pk, std::fabs(d[i])); } for (int i = 0; i < kUserSize; ++i) d[i] /= pk;
}
bool UserTable::loadWav(const char* path, std::string& err) {
    FILE* fp = openUtf8(path, "rb"); if (!fp) { err = "Could not open file"; return false; }
    std::vector<uint8_t> d; std::fseek(fp, 0, SEEK_END); const long n = std::ftell(fp); std::fseek(fp, 0, SEEK_SET);
    if (n < 44 || n > 64L*1024*1024) { std::fclose(fp); err = "Not a usable WAV"; return false; } d.resize(n); const size_t got = std::fread(d.data(), 1, n, fp); std::fclose(fp);
    auto u16 = [&](size_t o) { return (uint32_t)d[o] | d[o+1] << 8; }; auto u32 = [&](size_t o) { return u16(o) | u16(o+2) << 16; };
    if (got != (size_t)n || std::memcmp(d.data(), "RIFF", 4) || std::memcmp(&d[8], "WAVE", 4)) { err = "Not a WAV file"; return false; }
    int fmt = 0, ch = 0, bits = 0; size_t off = 0, len = 0;
    for (size_t p = 12; p + 8 <= d.size();) { const size_t sz = u32(p+4); if (!std::memcmp(&d[p], "fmt ", 4) && sz >= 16 && p + 24 <= d.size()) { fmt = u16(p+8); ch = u16(p+10); bits = u16(p+22); if (fmt == 0xFFFE && sz >= 26 && p + 34 <= d.size()) fmt = u16(p+32); }
        else if (!std::memcmp(&d[p], "data", 4)) { off = p + 8; len = std::min(sz, d.size() - off); break; } p += 8 + sz + (sz & 1); }
    const int by = bits / 8; if (!off || ch < 1 || !((fmt == 1 && by >= 1 && by <= 4) || (fmt == 3 && by == 4))) { err = "Unsupported WAV format"; return false; }
    const size_t ns = len / (by * ch); if (ns < 16) { err = "WAV is too short"; return false; }
    std::vector<float> x(ns); for (size_t i = 0; i < ns; ++i) { const uint8_t* q = &d[off + i*by*ch]; float v; if (fmt == 3) { std::memcpy(&v, q, 4); if (!std::isfinite(v)) v = 0; } else if (by == 1) v = (q[0]-128)/128.f; else { uint32_t w = 0; for (int k = 0; k < by; ++k) w |= (uint32_t)q[k] << (8*(4-by+k)); v = (float)(int32_t)w / 2147483648.0f; } x[i] = v; }
    // 2048-sample frames is the common wavetable layout; anything shorter is taken as one cycle.
    const int cyc = ns >= 2048 ? 2048 : (int)ns; const int total = (int)(ns / cyc); frames = std::min(total, kFrames);
    for (int f = 0; f < frames; ++f) {
        const int src = frames > 1 ? (int)std::lround((double)f * (total - 1) / (frames - 1)) : 0; const float* s = &x[(size_t)src * cyc];
        // Direct Fourier resample so short or odd-length cycles stay clean.
        std::vector<cf> b(kUserSize, cf(0,0)); const int hm = std::min(kUserSize/2 - 1, (cyc - 1) / 2);
        for (int k = 1; k <= hm; ++k) { std::complex<double> c(0,0), r = std::polar(1.0, -2*3.14159265358979323846*k/cyc), ph(1,0); for (int i = 0; i < cyc; ++i) { c += (double)s[i] * ph; ph *= r; } const cf v((float)(c.real()*kUserSize/cyc), (float)(c.imag()*kUserSize/cyc)); b[k] = v; b[kUserSize-k] = std::conj(v); }
        fft(b.data(), kUserSize, true); for (int i = 0; i < kUserSize; ++i) frame(f)[i] = b[i].real(); normalise(f);
    }
    return true;
}
} // namespace elasto
