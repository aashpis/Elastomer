// Renders a short original demo track. Every sound is a factory preset; the mixer adds only level, pan and kick ducking.
#include "../src/Engine.hpp"
#include "../src/Presets.hpp"
#include <cstdint>
using namespace elasto;
static const int SR = 48000; static const double BPM = 130, BT = 60/BPM;
struct Ev { double t; int n, v; bool on; };
struct Track { const char* preset; float gain, pan; bool duck; std::vector<Ev> ev; const char* tweak = ""; void note(double beat, double len, int n, int v = 105) { ev.push_back({beat*BT, n, v, true}); ev.push_back({(beat+len)*BT, n, 0, false}); } };
int main(int, char** a) {
    const double bars = 17; const size_t N = (size_t)(bars*4*BT*SR); std::vector<float> L(N), R(N), duck(N, 0); std::vector<Track> T;
    const int root[4] = {25,27,29,32}; const int ch[4][4] = {{61,65,68,72},{63,67,70,75},{60,65,68,72},{60,63,68,72}};
    std::vector<double> kicks; for (int b = 8; b < 16; ++b) { if (b == 11) { kicks.insert(kicks.end(), {b*4.0, b*4+1.5}); continue; } const double p[5] = {0,1,2,3,3.75}; for (int i = 0; i < (b % 2 ? 5 : 4); ++i) kicks.push_back(b*4 + p[i]); } kicks.push_back(64);
    { Track t{"Pressure Kick", 0.66f, 0, false, {}}; for (double k : kicks) t.note(k, .42, 29, 120); T.push_back(t); }
    { Track t{"Vinyl Glove Slap", 1.00f, .05f, false, {}}; for (int b = 8; b < 16; ++b) if (b != 11) { t.note(b*4+1, .4, 60); t.note(b*4+3, .4, 60); } T.push_back(t); }
    { Track t{"Whip Iron", 0.78f, -.2f, false, {}}; for (double x : {28.0, 31.5, 45.0, 46.0, 46.75, 47.5, 62.5, 63.25, 64.0}) t.note(x, .5, 48 + ((int)(x*4) % 3)*5); T.push_back(t); }
    { Track t{"Latex Bass", 0.62f, 0, true, {}}; const double p[6] = {.5,1.5,1.75,2.5,3.25,3.5}; const int o[6] = {0,0,12,0,12,7}; for (int b = 4; b < 16; ++b) if (b != 11) for (int i = 0; i < 6; ++i) t.note(b*4+p[i], i == 2 || i == 4 ? .24 : .46, root[b%4]+12+o[i], 90+(i%2)*25); T.push_back(t); }
    { Track t{"Elastic Band", 0.50f, 0, false, {}}; t.note(44, 1.4, 41); t.note(46, .9, 53); t.note(47, .9, 36); t.note(64, 3, 29); T.push_back(t); }
    { Track t{"Candy Pluck", 0.92f, .18f, true, {}}; const double p[7] = {0,.75,1.5,2,2.5,3,3.5}; const int r[4][7] = {{80,77,72,84,80,77,75},{82,79,75,87,82,79,77},{80,77,72,89,84,80,77},{84,80,75,87,84,80,79}}; for (int b = 0; b < 16; ++b) if (b != 11) for (int i = 0; i < 7; ++i) t.note(b*4+p[i], .3, r[b%4][i], 80+(i%3)*18); T.push_back(t); }
    { Track t{"Cold Pool", 0.36f, 0, true, {}}; for (int b = 4; b < 16; ++b) for (int n : ch[b%4]) t.note(b*4, 3.9, n, 90); T.push_back(t); }
    { Track t{"Gloss Stab", 0.66f, 0, true, {}}; for (int b = 12; b < 16; ++b) for (double x : {0.0,.75,1.5}) for (int n : ch[b%4]) t.note(b*4+x, .4, n, 105); T.push_back(t); }
    { Track t{"Sugar Lead", 0.62f, 0, true, {}}; struct M { double b, l; int n; }; const M m[] = {{0,.75,80},{.75,.75,84},{1.5,.5,87},{2,1,84},{3,.5,82},{3.5,.5,80},{4,1.5,82},{5.5,.5,79},{6,1,75},{7,1,79},{8,.75,80},{8.75,.75,84},{9.5,.5,89},{10,1.5,87},{11.5,.5,84}}; for (int s = 0; s < 2; ++s) for (const M& x : m) t.note(32+s*16+x.b, x.l*.95, x.n-12); t.note(60,.75,72+8); t.note(60.75,.75,75); t.note(61.5,2,72+8); T.push_back(t); }
    { Track t{"Bubble Bath", 0.85f, -.1f, false, {}}; t.note(0, 15.5, 68); t.note(16, 15.5, 72); T.push_back(t); }
    { Track t{"Balloon Squeak", 0.40f, .3f, false, {}}; for (double x : {7.0, 15.0, 23.0, 39.0, 55.0}) { t.note(x, .3, 72); t.note(x+.375, .5, 79); } T.push_back(t); }
    { Track t{"Doll Vowel", 0.52f, -.22f, false, {}}; for (int b : {9, 13, 15}) { t.note(b*4+2, .45, 68); t.note(b*4+2.5, .45, 72); t.note(b*4+3, .8, 75); } T.push_back(t); }
    { Track t{"Coil Toy", 0.50f, .25f, false, {}}; for (double x : {30.0, 42.5, 58.5}) t.note(x, .8, 56); T.push_back(t); }
    { Track t{"Squeal", 0.36f, 0, false, {}}; t.note(28, 3.9, 56); t.note(44, 3.8, 63); T.push_back(t); }
    { Track t{"Crystal Bell", 0.50f, -.3f, false, {}}; for (int b = 0; b < 8; b += 2) t.note(b*4, 2, ch[b%4][3]+12); t.note(64, 3, 80); T.push_back(t); }
    for (double k : kicks) { const size_t s = (size_t)(k*BT*SR); for (size_t i = 0; i < SR*.28 && s+i < N; ++i) duck[s+i] = std::max(duck[s+i], .72f*(1-(float)i/(SR*.28f))); }
    for (Track& t : T) { const Preset* P = nullptr; for (const Preset& p : kPresets) if (!std::strcmp(p.name, t.preset)) P = &p; if (!P) { printf("missing %s\n", t.preset); return 1; } Engine e; e.prepare(SR); parseParams(P->params, [&](int p, float x) { e.setParam(p, x); }); std::unique_ptr<Pattern> pt(new Pattern); pt->parse(P->pattern); e.setPattern(std::move(pt)); Transport tp; tp.bpm = BPM; float tmp[2][512]; for (int i = 0; i < 40; ++i) e.process(tmp[0], tmp[1], 512, tp);
        std::stable_sort(t.ev.begin(), t.ev.end(), [](const Ev& x, const Ev& y) { return x.t != y.t ? x.t < y.t : x.on < y.on; }); size_t pos = 0, j = 0; const float gl = t.gain*std::min(1.f,1-t.pan), gr = t.gain*std::min(1.f,1+t.pan);
        while (pos < N) { while (j < t.ev.size() && (size_t)(t.ev[j].t*SR) <= pos) { const Ev& x = t.ev[j++]; if (x.on) e.noteOn(x.n, x.v); else e.noteOff(x.n); } size_t end = std::min(N, pos+512); if (j < t.ev.size()) end = std::min(end, std::max(pos+1, (size_t)(t.ev[j].t*SR))); e.process(tmp[0], tmp[1], (int)(end-pos), tp); for (size_t i = pos; i < end; ++i) { const float d = t.duck ? 1-duck[i] : 1; L[i] += tmp[0][i-pos]*gl*d; R[i] += tmp[1][i-pos]*gr*d; } pos = end; } }
    FILE* f = fopen(a[1], "wb"); if (!f) return 1; auto u32 = [&](uint32_t v) { fwrite(&v,4,1,f); }; auto u16 = [&](uint16_t v) { fwrite(&v,2,1,f); }; const uint32_t n = (uint32_t)N*4; fwrite("RIFF",1,4,f); u32(36+n); fwrite("WAVEfmt ",1,8,f); u32(16); u16(1); u16(2); u32(SR); u32(SR*4); u16(4); u16(16); fwrite("data",1,4,f); u32(n); float pk = 0;
    for (size_t i = 0; i < N; ++i) { const float fade = i > N-SR ? (float)(N-i)/SR : 1; pk = std::max(pk, std::max(std::fabs(L[i]),std::fabs(R[i]))); const int16_t s[2] = {(int16_t)(fastTanh(L[i]*1.25f)*.95f*fade*32767), (int16_t)(fastTanh(R[i]*1.25f)*.95f*fade*32767)}; fwrite(s,2,2,f); } fclose(f); printf("sum peak %.2f\n", pk); }
