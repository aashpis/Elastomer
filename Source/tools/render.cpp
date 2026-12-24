// Offline renderer: plays presets through the engine and writes 16-bit WAV files. Usage: elastomer_render <outdir> [--stats]
#include "../src/Engine.hpp"
#include "../src/Presets.hpp"
#include <chrono>
#include <string>
using namespace elasto;
static void wav(const std::string& p, const std::vector<float>& L, const std::vector<float>& R, int sr) {
    FILE* f = fopen(p.c_str(), "wb"); if (!f) { perror(p.c_str()); exit(1); } auto u32 = [&](uint32_t v) { fwrite(&v,4,1,f); }; auto u16 = [&](uint16_t v) { fwrite(&v,2,1,f); };
    const uint32_t n = (uint32_t)L.size()*4; fwrite("RIFF",1,4,f); u32(36+n); fwrite("WAVEfmt ",1,8,f); u32(16); u16(1); u16(2); u32(sr); u32(sr*4); u16(4); u16(16); fwrite("data",1,4,f); u32(n);
    for (size_t i = 0; i < L.size(); ++i) { int16_t s[2] = {(int16_t)(clampf(L[i],-1,1)*32767),(int16_t)(clampf(R[i],-1,1)*32767)}; fwrite(s,2,2,f); } fclose(f); }
int main(int c, char** v) {
    const std::string dir = c > 1 ? v[1] : "."; const int sr = 48000; const std::string only = c > 2 ? v[2] : "";
    for (int k = 0; k < kNumPresets; ++k) { const Preset& P = kPresets[k]; if (!only.empty() && only != P.name) continue; Engine e; e.prepare(sr); parseParams(P.params, [&](int p, float x) { e.setParam(p, x); });
        if (*P.pattern) { std::unique_ptr<Pattern> pt(new Pattern); pt->parse(P.pattern); e.setPattern(std::move(pt)); }
        const std::string cat = P.category; struct Ev { double t; int n; bool on; }; std::vector<Ev> ev; auto note = [&](double t, double d, int n) { ev.push_back({t,n,true}); ev.push_back({t+d,n,false}); }; const double b = 60/130.0; double len = 5;
        if (cat == "SEQUENCES" || std::string(P.name) == "Bubble Bath") { note(0, b*8, P.note); len = b*8+1.2; }
        else if (cat == "CHORDS" || std::string(P.name) == "Foam Choir" || std::string(P.name) == "Plastic Organ") { const int q[2][4] = {{0,7,15,22},{-4,8,12,19}}; for (int h = 0; h < 2; ++h) for (int i = 0; i < 4; ++i) note(h*b*4, b*3.8, P.note+q[h][i]); len = b*8+1.8; }
        else { const int m[8] = {0,0,12,3,0,7,-2,10}; const double d[8] = {1.4,.45,.9,.9,1.4,.45,.9,1.8}; double t = 0; for (int i = 0; i < 8; ++i) { note(t, d[i]*b*(cat=="BASS"||cat=="VOICES"||cat=="LEADS" ? 1.02 : .8), P.note+m[i]); t += (i==0||i==4?1.5:i==1||i==5?.5:i==7?2:1)*b; } len = t+1; }
        std::stable_sort(ev.begin(), ev.end(), [](const Ev& a, const Ev& b) { return a.t < b.t; }); const size_t N = (size_t)(len*sr); std::vector<float> L(N), R(N); size_t pos = 0, j = 0; Transport tp; { float a[512], b2[512]; for (int i = 0; i < 40; ++i) e.process(a, b2, 512, tp); } auto t0 = std::chrono::steady_clock::now();
        while (pos < N) { while (j < ev.size() && (size_t)(ev[j].t*sr) <= pos) { if (ev[j].on) e.noteOn(ev[j].n, 105); else e.noteOff(ev[j].n); ++j; } size_t end = j < ev.size() ? std::min(N, (size_t)(ev[j].t*sr)) : N; end = std::min(end, pos+512); if (end <= pos) end = pos+1; e.process(&L[pos], &R[pos], (int)(end-pos), tp); pos = end; }
        const double cpu = std::chrono::duration<double>(std::chrono::steady_clock::now()-t0).count()/len*100; float pk = 0; std::vector<double> bl; double a = 0; for (size_t i = 0; i < N; ++i) { pk = std::max(pk, std::max(std::fabs(L[i]),std::fabs(R[i]))); a += 0.5*(L[i]*L[i]+R[i]*R[i]); if (i % 4800 == 4799) { bl.push_back(a/4800); a = 0; } }
        std::sort(bl.rbegin(), bl.rend()); double r = 0; const size_t q = std::max<size_t>(1, bl.size()/3); for (size_t i = 0; i < q; ++i) r += bl[i]/q; std::string nm = P.name; for (char& ch : nm) if (ch == ' ') ch = '_'; char num[8]; snprintf(num, 8, "%02d_", k);
        printf("%-24s peak %.2f loud %.1f dB cpu %.1f%%\n", P.name, pk, 10*std::log10(r+1e-12), cpu); wav(dir + "/" + num + nm + ".wav", L, R, sr); }
}
