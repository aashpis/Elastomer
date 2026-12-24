// Elastomer - interface. One widget, drawn in a 1280 x 840 design space and scaled to the window.
#include "DistrhoUI.hpp"
#include "ElastomerPlugin.hpp"
#include "Fonts.hpp"
#include "Presets.hpp"
#include <chrono>
#include <functional>
#include <string>
#include <vector>
using namespace elasto;
START_NAMESPACE_DISTRHO

static const float DW = 1280, DH = 840;
static Color hex(uint32_t c, float a = 1.0f) { return Color((int)(c >> 16 & 255), (int)(c >> 8 & 255), (int)(c & 255), a); }
static const uint32_t INK = 0x1B1620, SOFT = 0x6A6272, BODY = 0xE7E4EA, CARD = 0xF6F4F8, LINE = 0xCFC9D6, GLOSS = 0x140F18;
static const uint32_t PINK = 0xFF2E93, BLUE = 0x1E8BFF, ORANGE = 0xFF5A1F, GREEN = 0x06B877, VIOLET = 0x8B3DFF, COAL = 0x3A3342, LOCK = 0xFFC400;

class ElastomerUI : public UI {
    struct R { float x, y, w, h; bool in(float px, float py) const { return px >= x && px < x+w && py >= y && py < y+h; } };
    enum Kind { KNOB, SELECT, BUTTON, WAVE, STEP_NOTE, STEP_TRIG, STEP_SEL, PAD, KEYS, MINI };
    struct Ctl { Kind k; R r; int p; uint32_t col; int aux; };
    struct Menu { bool open = false; float x = 0, y = 0, colW = 130; int rows = 20; struct It { std::string s; int v; bool head; bool on; }; std::vector<It> it; std::function<void(int)> pick; R box() const { const int c = ((int)it.size() + rows - 1) / rows; return { x, y, c*colW + 12, std::min((int)it.size(), rows)*18.0f + 12 }; } } menu;

    float val[kNumParams]; Pattern pat; UserTable user[2]; std::unique_ptr<Wavetable> userW[2]; std::string presetName = "Init"; int presetIdx = 0;
    std::vector<Ctl> ctl; FontId fDisp, fText, fBold; Engine* eng = nullptr;
    int hot = -1, drag = -1, sel = -1; float mx = 0, my = 0, lastX = 0, lastY = 0, dragN = 0; bool shift = false; bool patDirty = false, userDirty[2] = {false,false}; int keyDown = -1;
    int view[2] = {0,0}; int drawFrame[2] = {0,0}; float lastDrawI = -1, lastDrawV = 0; double lastClick = 0; int lastClickCtl = -1; std::string toast; double toastT = -10; int fileOp = 0; double lastSend = 0;
    double now() const { return std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count(); }

public:
    ElastomerUI() : UI(DISTRHO_UI_DEFAULT_WIDTH, DISTRHO_UI_DEFAULT_HEIGHT) {
        for (int i = 0; i < kNumParams; ++i) val[i] = kParams[i].def;
        fDisp = createFontFromMemory("disp", kFontDisplay, sizeof kFontDisplay, false); fText = createFontFromMemory("text", kFontText, sizeof kFontText, false); fBold = createFontFromMemory("bold", kFontBold, sizeof kFontBold, false);
        for (int u = 0; u < 2; ++u) userW[u] = user[u].render();
        if (ElastomerPlugin* p = static_cast<ElastomerPlugin*>(getPluginInstancePointer())) eng = &p->engine;
        const double s = getScaleFactor(); setGeometryConstraints(800, 525, true, false); if (s > 1.01) setSize((uint)(DISTRHO_UI_DEFAULT_WIDTH*s), (uint)(DISTRHO_UI_DEFAULT_HEIGHT*s));
        build();
    }

protected:
    void parameterChanged(uint32_t i, float v) override { if (i < (uint32_t)kNumParams) val[i] = v; }
    void stateChanged(const char* k, const char* v) override {
        if (!std::strcmp(k, "pattern")) { if (!patDirty) pat.parse(v); } else if (!std::strcmp(k, "name")) { presetName = *v ? v : "Init"; presetIdx = 0; for (int i = 0; i < kNumPresets; ++i) if (presetName == kPresets[i].name) presetIdx = i; }
        else if (!std::strncmp(k, "user", 4)) { const int u = k[4] == '2'; UserTable t; if (t.decode(v) || !*v) { user[u] = t; userW[u] = user[u].render(); } } }
    void uiIdle() override {
        const double t = now(); if (t - lastSend > 0.06) { if (patDirty) { std::string s; pat.write(s); setState("pattern", s.c_str()); patDirty = false; lastSend = t; } for (int u = 0; u < 2; ++u) if (userDirty[u]) { setState(u ? "user2" : "user1", user[u].encode().c_str()); userDirty[u] = false; lastSend = t; } }
        repaint(); }

    // ------------------------------------------------------------ values
    // Show the sounding value while a note plays, unless a control is being dragged.
    bool showLive() const { return eng && eng->tele.active && (drag < 0 || ctl[drag].k == KEYS || ctl[drag].k == PAD); }
    int shown(int p) const { return showLive() ? (int)fromNorm(p, eng->tele.eff[p]) : (int)getV(p); }
    bool locking(int p) const { return sel >= 0 && lockable(p); }
    float getV(int p) const { return locking(p) && pat.s[sel].lock[p] > kNoLock ? fromNorm(p, pat.s[sel].lock[p]) : val[p]; }
    void setV(int p, float v, bool gesture = true) {
        const ParamInfo& i = kParams[p]; v = v < i.min ? i.min : v > i.max ? i.max : v; if (i.kind == E || i.kind == I || p == p_bSemi) v = std::floor(v + 0.5f); if (isDest(p)) v = std::min(v, (float)dests().count - 1);
        if (locking(p)) { pat.s[sel].lock[p] = toNorm(p, v); patDirty = true; return; }
        if (gesture) editParameter(p, true); val[p] = v; setParameterValue(p, v); if (gesture) editParameter(p, false); }
    void say(const std::string& s) { toast = s; toastT = now(); }
    const Wavetable& tab(int t) const { return t >= kFactoryTables ? *userW[t - kFactoryTables] : *TableBank::get().t[t]; }
    void setName(const std::string& n) { presetName = n; setState("name", n.c_str()); }

    void loadPreset(int k) {
        k = (k + kNumPresets) % kNumPresets; const Preset& P = kPresets[k]; float v[kNumParams]; defaults(v); parseParams(P.params, [&](int p, float x) { v[p] = x; }); sel = -1; pat.parse(P.pattern); patDirty = true; applyAll(v); setName(P.name); presetIdx = k; }
    void defaults(float* v) const { for (int p = 0; p < kNumParams; ++p) v[p] = kParams[p].def; v[p_tempo] = val[p_tempo]; }
    void applyAll(const float* v) { for (int p = 0; p < kNumParams; ++p) if (v[p] != val[p]) setV(p, v[p]); }
    void mutate() {
        static uint32_t seed = (uint32_t)std::chrono::steady_clock::now().time_since_epoch().count(); Noise r; r.s = (seed = seed * 1664525u + 1013904223u) | 1; r(); r(); const int keep = sel; sel = -1;
        static const int fixed[] = { p_vol,p_out,p_tempo,p_bend,p_seqM,p_seqR,p_seqL,p_seqS,p_padX,p_padY,p_voice,p_squash,p_clip,p_pan,p_fine,p_dSnd,p_rMix,p_atk,p_vSens,p_width,p_pitch,p_bSemi };
        for (int p = 0; p < kNumParams; ++p) { bool f = isDest(p); for (int q : fixed) f |= q == p; if (f) continue; const ParamInfo& i = kParams[p];
            if (i.kind == E) { if ((p == p_aWave || p == p_bWave) ? std::fabs(r()) < 0.35f : (p == p_aMode || p == p_bMode || p == p_body || p == p_l1Wave || p == p_l2Wave || p == p_l3Wave) && std::fabs(r()) < 0.2f) setV(p, std::floor(std::fabs(r()) * ((p == p_aWave || p == p_bWave ? kFactoryTables-1 : i.max) + 0.999f))); }
            else if (std::fabs(r()) < 0.45f) { const float x = r(); setV(p, val[p] + x*x*x*0.34f*(i.max - i.min)); } }
        sel = keep; say("MUTATED"); }

    // ------------------------------------------------------------ files
    void savePreset(const char* path) {
        std::string f = path; if (f.size() < 7 || f.compare(f.size()-7, 7, ".elasto")) f += ".elasto"; std::string nm = f; const size_t sl = nm.find_last_of("/\\"); if (sl != std::string::npos) nm = nm.substr(sl+1); nm = nm.substr(0, nm.size()-7);
        FILE* o = openUtf8(f.c_str(), "wb"); if (!o) { say("COULD NOT SAVE THERE"); return; } std::string s = "ELASTOMER1\nparams="; writeParams(val, s); s += "\npattern="; pat.write(s); s += "\nuser1=" + user[0].encode() + "\nuser2=" + user[1].encode() + "\n"; const bool ok = std::fwrite(s.data(), 1, s.size(), o) == s.size(); std::fclose(o); setName(nm); say(ok ? "SAVED " + nm : "SAVE FAILED"); }
    void openPreset(const char* path) {
        FILE* i = openUtf8(path, "rb"); if (!i) { say("COULD NOT OPEN FILE"); return; } std::string s; char b[4096]; size_t n; while ((n = std::fread(b, 1, sizeof b, i)) > 0 && s.size() < 2000000) s.append(b, n); std::fclose(i);
        if (s.compare(0, 10, "ELASTOMER1")) { say("NOT AN ELASTOMER PRESET"); return; } auto line = [&](const char* k) { const size_t a = s.find(std::string("\n") + k + "="); if (a == std::string::npos) return std::string(); const size_t c = a + std::strlen(k) + 2; return s.substr(c, s.find('\n', c) - c); };
        float v[kNumParams]; defaults(v); parseParams(line("params").c_str(), [&](int p, float x) { v[p] = x; }); sel = -1; pat.parse(line("pattern").c_str()); patDirty = true;
        for (int u = 0; u < 2; ++u) { UserTable t; if (t.decode(line(u ? "user2" : "user1").c_str())) { user[u] = t; userW[u] = t.render(); userDirty[u] = true; } } applyAll(v); std::string nm = path; const size_t sl = nm.find_last_of("/\\"); if (sl != std::string::npos) nm = nm.substr(sl+1); if (nm.size() > 7) nm = nm.substr(0, nm.size()-7); setName(nm); say("LOADED " + nm); }
    void browse(int op, const char* title, bool save, const char* def = nullptr) { fileOp = op; FileBrowserOptions o; o.title = title; o.saving = save; o.defaultName = def; if (!openFileBrowser(o)) say("NO FILE DIALOG AVAILABLE"); }
    void uiFileBrowserSelected(const char* f) override {
        if (!f) return; if (fileOp == 1) savePreset(f); else if (fileOp == 2) openPreset(f);
        else if (fileOp == 3 || fileOp == 4) { const int u = fileOp - 3; std::string e; UserTable t; if (t.loadWav(f, e)) { user[u] = t; touchUser(u); setV(u ? p_bWave : p_aWave, (float)(kFactoryTables + u)); char b[40]; std::snprintf(b, sizeof b, "IMPORTED %d FRAME%s", t.frames, t.frames > 1 ? "S" : ""); say(b); } else say(e); } }
    void touchUser(int u) { userW[u] = user[u].render(); userDirty[u] = true; }
    // Drawing on a factory table first copies it into this oscillator's own user slot.
    void ensureUser(int o) { const int p = o ? p_bWave : p_aWave, t = (int)getV(p); if (t == kFactoryTables + o) return; if (t >= kFactoryTables) user[o] = user[t - kFactoryTables]; else user[o].fromFactory(t); touchUser(o); setV(p, (float)(kFactoryTables + o)); drawFrame[o] = std::min(drawFrame[o], user[o].frames-1); say(o ? "COPIED TO USER 2" : "COPIED TO USER 1"); }

    // ------------------------------------------------------------ layout
    void knob(float x, float y, int p, uint32_t c, float d = 38) { ctl.push_back({KNOB, {x, y, 46, d+18}, p, c, (int)d}); }
    void select(float x, float y, float w, int p, uint32_t c) { ctl.push_back({SELECT, {x, y, w, 20}, p, c, 0}); }
    void button(float x, float y, float w, int id, uint32_t c, int aux = 0) { ctl.push_back({BUTTON, {x, y, w, 20}, id, c, aux}); }
    enum { B_PREV = 1, B_NEXT, B_PRESET, B_MUTATE, B_SAVE, B_LOAD, B_VIEW, B_DRAW, B_HARM, B_WAV, B_SMOOTH, B_MORPH, B_FRAMES, B_SINE, B_CLRLOCK, B_CLRSEQ, B_SLIDE, B_DONE };
    void build() {
        ctl.clear(); button(272, 16, 24, B_PREV, INK); button(300, 16, 250, B_PRESET, INK); button(554, 16, 24, B_NEXT, INK); button(594, 16, 70, B_MUTATE, PINK); button(670, 16, 52, B_SAVE, INK); button(728, 16, 52, B_LOAD, INK); knob(1222, 4, p_out, COAL, 30);
        for (int o = 0; o < 2; ++o) { const float x = o ? 806 : 12; const uint32_t c = o ? BLUE : PINK; const int b = o ? p_bWave : p_aWave;
            select(x+46, 66, 128, b, c); button(x+252, 66, 46, B_VIEW, c, o); button(x+300, 66, 46, B_DRAW, c, o); button(x+348, 66, 46, B_HARM, c, o); button(x+400, 66, 52, B_WAV, c, o);
            ctl.push_back({WAVE, {x+10, 92, 442, 150}, o, c, 0}); select(x+10, 262, 100, b+2, c);
            const int k[5] = { b+1, b+3, b+4, o ? p_bSemi : -1, o ? p_bFine : -1 }; for (int i = 0; i < 5; ++i) if (k[i] >= 0) knob(x+116+i*66, 252, k[i], c, 44); }
        select(350, 256, 114, p_phase, PINK); select(350, 282, 114, p_digi, PINK); // oscillator-wide switches sit in A's spare corner
        const float cx = 482; { const int k[4] = { p_mix,p_sub,p_noise,p_nColor }; for (int i = 0; i < 4; ++i) knob(cx+14+i*58, 82, k[i], COAL, 42); select(cx+246, 94, 60, p_subOct, COAL);
            select(cx+88, 172, 44, p_uni, COAL); knob(cx+14+3*58-29, 160, p_uDet, COAL, 36); knob(cx+14+4*58-29, 160, p_uWid, COAL, 36);
            knob(cx+86, 246, p_wAtk, COAL, 36); knob(cx+140, 246, p_wDec, COAL, 36); knob(cx+194, 246, p_wAmtA, PINK, 36); knob(cx+248, 246, p_wAmtB, BLUE, 36); }
        const int kp[9] = { p_pitch,p_fine,p_pAmt,p_pTime,p_pCurve,p_sAmt,p_sRate,p_sDamp,p_port }, ka[9] = { p_atk,p_hold,p_dec,p_sus,p_rel,p_snap,p_vol,p_pan,p_vSens }, kf[8] = { p_base,p_width,p_hpq,p_lpq,p_fAtk,p_fDec,p_bOfs,p_wOfs };
        for (int i = 0; i < 9; ++i) { knob(18+i*45.5f, 446, kp[i], ORANGE, 34); knob(440+i*45.5f, 446, ka[i], GREEN, 34); } for (int i = 0; i < 8; ++i) knob(866+i*50.5f, 446, kf[i], VIOLET, 34);
        select(330, 362, 86, p_quant, ORANGE); select(330, 388, 86, p_portM, ORANGE); select(330, 414, 86, p_voice, ORANGE); select(752, 362, 86, p_vDest, GREEN); ctl.push_back({MINI, {752, 388, 86, 20}, p_vAmt, GREEN, 0}); ctl.push_back({MINI, {752, 414, 86, 20}, p_bend, GREEN, 0}); select(1176, 362, 86, p_track, VIOLET); select(1176, 388, 86, p_slope, VIOLET);
        { float x = 20; const float y = 552; auto kn = [&](int p) { knob(x, y, p, COAL, 36); x += 51; }; auto gap = [&] { x += 11; };
          kn(p_drive); kn(p_srr); gap(); kn(p_bodyM); kn(p_bodyD); kn(p_bodyT); gap(); kn(p_eqF); kn(p_eqG); gap(); kn(p_flM); kn(p_flR); kn(p_flD); kn(p_flF); gap(); kn(p_dSnd); kn(p_dTim); kn(p_dFb); kn(p_dBas); kn(p_dWid); gap(); kn(p_rMix); kn(p_rSize); kn(p_rDec); gap(); knob(x+52, y-14, p_squash, PINK, 54); knob(x+128, y-14, p_clip, PINK, 54);
          select(60, 526, 58, p_drvT, COAL); select(176, 526, 98, p_body, COAL); }
        for (int l = 0; l < 3; ++l) { const float x = 12 + l*170; const int b = p_l1Dest + l*(p_l2Dest-p_l1Dest); select(x+44, 632, 114, b, COAL); select(x+8, 656, 48, b+1, COAL); select(x+59, 656, 48, b+2, COAL); select(x+110, 656, 48, b+3, COAL); knob(x+8, 716, b+4, COAL, 32); knob(x+59, 716, b+5, COAL, 32); knob(x+110, 716, b+6, COAL, 32); }
        const float sx = 526; select(sx+84, 632, 68, p_seqM, INK); select(sx+156, 632, 50, p_seqR, INK); ctl.push_back({MINI, {sx+210, 632, 62, 20}, p_seqL, INK, 0}); ctl.push_back({MINI, {sx+276, 632, 80, 20}, p_seqS, INK, 0}); ctl.push_back({MINI, {sx+360, 632, 66, 20}, p_tempo, INK, 0}); button(sx+520, 632, 50, B_CLRSEQ, INK);
        for (int i = 0; i < 16; ++i) { const float x = sx + 8 + i*35.2f; ctl.push_back({STEP_NOTE, {x, 658, 33, 46}, i, INK, 0}); ctl.push_back({STEP_TRIG, {x, 706, 33, 24}, i, INK, 0}); ctl.push_back({STEP_SEL, {x, 732, 33, 16}, i, LOCK, 0}); }
        for (int i = 0; i < 4; ++i) ctl.push_back({MINI, {sx+8+i*76.0f, 753, 72, 20}, -10-i, INK, 0}); button(sx+316, 753, 60, B_SLIDE, INK); button(sx+380, 753, 92, B_CLRLOCK, LOCK); button(sx+476, 753, 92, B_DONE, LOCK);
        ctl.push_back({PAD, {1122, 632, 138, 92}, 0, PINK, 0}); select(1122, 730, 88, p_xDest, PINK); ctl.push_back({MINI, {1213, 730, 47, 20}, p_xAmt, PINK, 0}); select(1122, 754, 88, p_yDest, PINK); ctl.push_back({MINI, {1213, 754, 47, 20}, p_yAmt, PINK, 0});
        ctl.push_back({KEYS, {12, 790, 1256, 42}, 0, INK, 0}); }

    // ------------------------------------------------------------ drawing helpers
    void txt(float x, float y, const char* s, FontId f, float sz, Color c, int al = ALIGN_CENTER | ALIGN_MIDDLE, float sp = 0) { if (!s || !*s) return; fontFaceId(f); fontSize(sz); textLetterSpacing(sp); textAlign(al); fillColor(c); text(x, y, s, nullptr); }
    void rr(float x, float y, float w, float h, float r, Color c) { beginPath(); roundedRect(x, y, w, h, r); fillColor(c); fill(); }
    void card(float x, float y, float w, float h, const char* title, uint32_t c) { rr(x, y+1.5f, w, h, 11, hex(0xB9B2C2)); rr(x, y, w, h, 11, hex(CARD)); if (title) { txt(x+12, y+14, title, fDisp, 10.5f, hex(c), ALIGN_LEFT | ALIGN_MIDDLE); } }
    void gloss(float x, float y, float w, float h, float r = 9) {
        rr(x, y, w, h, r, hex(GLOSS)); beginPath(); roundedRect(x+1, y+1, w-2, h*0.42f, r-1); fillPaint(linearGradient(0, y, 0, y+h*0.42f, hex(0xFFFFFF, 0.13f), hex(0xFFFFFF, 0.015f))); fill(); }
    void trace(const float* v, int n, float x, float y, float w, float h, uint32_t c, float width, bool shine) {
        beginPath(); for (int i = 0; i < n; ++i) { const float px = x + w*i/(n-1), py = y + h*(0.5f - 0.5f*clampf(v[i],-1.05f,1.05f)); if (i) lineTo(px, py); else moveTo(px, py); } lineJoin(ROUND); lineCap(ROUND); strokeWidth(width); strokeColor(hex(c)); stroke(); if (shine) { save(); translate(0, -width*0.24f); strokeWidth(width*0.26f); strokeColor(hex(0xFFFFFF, 0.75f)); stroke(); restore(); } }

    void drawKnob(const Ctl& c, bool hv) {
        const int p = c.p; const ParamInfo& i = kParams[p]; const float d = (float)c.aux, r = d*0.5f - 3, cx = c.r.x + 23, cy = c.r.y + d*0.5f; const float v = getV(p), n = toNorm(p, v); const bool lk = locking(p) && pat.s[sel].lock[p] > kNoLock; bool any = false; if (sel < 0 && lockable(p)) for (const Step& s : pat.s) any |= s.lock[p] > kNoLock;
        const float a0 = 2.35619f, a1 = 7.06858f, an = a0 + (a1-a0)*n; const uint32_t col = lk ? LOCK : c.col;
        beginPath(); arc(cx, cy, r+1.5f, a0, a1, CW); strokeWidth(2.6f); lineCap(ROUND); strokeColor(hex(LINE)); stroke();
        const float z = i.kind == B ? 0.5f*(a0+a1) : a0; if (std::fabs(an-z) > 0.02f) { beginPath(); arc(cx, cy, r+1.5f, std::min(z,an), std::max(z,an), CW); strokeColor(hex(col)); stroke(); }
        const float k = r - 2.6f; beginPath(); circle(cx, cy+1.6f, k); fillColor(hex(INK, 0.22f)); fill();
        beginPath(); circle(cx, cy, k); fillColor(hex(col)); fill();
        beginPath(); circle(cx, cy, k); fillPaint(radialGradient(cx-k*0.15f, cy-k*0.35f, k*0.45f, k*1.5f, hex(0x000000, 0.0f), hex(0x000000, 0.55f))); fill();   // shaded underside
        beginPath(); circle(cx, cy, k); fillPaint(radialGradient(cx-k*0.3f, cy-k*0.5f, 0, k*0.95f, hex(0xFFFFFF, col == COAL ? 0.32f : 0.42f), hex(0xFFFFFF, 0.0f))); fill();
        beginPath(); ellipse(cx-k*0.22f, cy-k*0.52f, k*0.42f, k*0.22f); fillPaint(linearGradient(0, cy-k*0.75f, 0, cy-k*0.28f, hex(0xFFFFFF, 0.85f), hex(0xFFFFFF, 0.08f))); fill();
        beginPath(); moveTo(cx+std::cos(an)*k*0.35f, cy+std::sin(an)*k*0.35f); lineTo(cx+std::cos(an)*k*0.88f, cy+std::sin(an)*k*0.88f); strokeWidth(2.4f); strokeColor(hex(col == LOCK ? INK : 0xFFFFFF)); stroke();
        if (eng && i.mod && eng->tele.active) { const float e = eng->tele.eff[p]; if (std::fabs(e-n) > 0.004f) { const float ea = a0 + (a1-a0)*e; beginPath(); circle(cx+std::cos(ea)*(r+1.5f), cy+std::sin(ea)*(r+1.5f), 2.5f); fillColor(hex(INK)); fill(); } }
        if (any) { beginPath(); circle(cx+r, c.r.y+3, 2.6f); fillColor(hex(LOCK)); fill(); strokeWidth(0.8f); strokeColor(hex(INK)); stroke(); }
        char b[48]; if (hv) formatValue(p, v, b, sizeof b); txt(cx, c.r.y + d + 7, hv ? b : i.label, fBold, 11.5f, hex(hv ? INK : SOFT)); }
    void drawSelect(const Ctl& c, bool hv) {
        char b[48]; formatValue(c.p, getV(c.p), b, sizeof b); const bool lk = locking(c.p) && pat.s[sel].lock[c.p] > kNoLock; rr(c.r.x, c.r.y, c.r.w, c.r.h, 6, hex(lk ? LOCK : hv ? 0xFFFFFF : 0xE9E5EE)); beginPath(); roundedRect(c.r.x+.5f, c.r.y+.5f, c.r.w-1, c.r.h-1, 6); strokeWidth(1); strokeColor(hex(hv ? c.col : LINE)); stroke();
        const char* pre = c.p == p_portM ? "GLIDE " : c.p == p_quant ? "QUANT " : c.p == p_aMode || c.p == p_bMode ? "WARP " : c.p == p_seqM ? "SEQ " : c.p == p_digi ? "CORE " : c.p == p_track ? "KEY " : c.p == p_vDest ? "VEL>" : c.p == p_xDest ? "X>" : c.p == p_yDest ? "Y>" : c.p == p_phase ? "PHASE " : ""; const std::string s = std::string(pre) + b; save(); intersectScissor(c.r.x+4, c.r.y, c.r.w-8, c.r.h); Rectangle<float> bd; fontFaceId(fBold); fontSize(11.5f); textLetterSpacing(0); const float tw = textBounds(0, 0, s.c_str(), nullptr, bd); if (tw > c.r.w-10) txt(c.r.x+5, c.r.y+10.5f, s.c_str(), fBold, 11.5f, hex(INK), ALIGN_LEFT | ALIGN_MIDDLE); else txt(c.r.x+c.r.w/2, c.r.y+10.5f, s.c_str(), fBold, 11.5f, hex(INK)); restore(); }
    void drawMini(const Ctl& c, bool hv) {
        char b[48]; float n; bool dim = false;
        if (c.p >= 0) { char v[32]; formatValue(c.p, val[c.p], v, sizeof v); n = toNorm(c.p, val[c.p]); const char* l = c.p == p_seqL ? "LEN" : c.p == p_seqS ? "SWING" : c.p == p_tempo ? "BPM" : c.p == p_bend ? "BEND" : "AMT"; if (c.p == p_tempo && eng && std::fabs(eng->tele.bpm - val[p_tempo]) > 0.6f && eng->tele.bpm > 1) { std::snprintf(b, sizeof b, "HOST %.0f", (float)eng->tele.bpm); } else std::snprintf(b, sizeof b, "%s %s", l, v); }
        else { static const char* L[4] = {"NOTE","VEL","GATE","ROLL"}; const int q = -10 - c.p; if (sel < 0) { std::snprintf(b, sizeof b, "%s", L[q]); n = 0; dim = true; } else { const Step& s = pat.s[sel]; const int v = q == 0 ? s.note : q == 1 ? s.vel : q == 2 ? s.gate : s.ratchet; n = q == 0 ? (v+24)/48.0f : q == 1 ? v/127.0f : q == 2 ? v/100.0f : (v-1)/7.0f; std::snprintf(b, sizeof b, q == 0 ? "%s %+d" : "%s %d", L[q], v); } }
        rr(c.r.x, c.r.y, c.r.w, c.r.h, 6, hex(0xE9E5EE)); save(); intersectScissor(c.r.x, c.r.y, c.r.w*clampf(n,0,1), c.r.h); rr(c.r.x, c.r.y, c.r.w, c.r.h, 6, hex(c.col == INK ? 0xC9C2D2 : c.col, c.col == INK ? 1.0f : 0.35f)); restore(); beginPath(); roundedRect(c.r.x+.5f, c.r.y+.5f, c.r.w-1, c.r.h-1, 6); strokeWidth(1); strokeColor(hex(hv && !dim ? c.col : LINE)); stroke(); txt(c.r.x+c.r.w/2, c.r.y+10.5f, b, fBold, 11.5f, hex(INK, dim ? 0.35f : 1)); }
    void drawButton(const Ctl& c, bool hv) {
        const char* s = ""; bool on = false, dim = false; std::string t; const int u = c.aux;
        switch (c.p) { case B_PREV: s = "\xE2\x80\xB9"; break; case B_NEXT: s = "\xE2\x80\xBA"; break; case B_PRESET: t = presetName; s = t.c_str(); break; case B_MUTATE: s = "MUTATE"; on = true; break; case B_SAVE: s = "SAVE"; break; case B_LOAD: s = "OPEN"; break; case B_VIEW: s = "VIEW"; on = view[u] == 0; break; case B_DRAW: s = "DRAW"; on = view[u] == 1; break; case B_HARM: s = "HARM"; on = view[u] == 2; break; case B_WAV: s = "WAV IN"; break;
            case B_CLRSEQ: s = "CLEAR"; break; case B_SLIDE: s = "SLIDE"; dim = sel < 0; on = sel >= 0 && pat.s[sel].slide; break; case B_CLRLOCK: s = "CLEAR LOCKS"; dim = sel < 0; break; case B_DONE: s = "DONE"; dim = sel < 0; on = sel >= 0; break; default: break; }
        rr(c.r.x, c.r.y, c.r.w, c.r.h, 6, on ? hex(c.col) : hex(hv ? 0xFFFFFF : 0xE9E5EE)); if (on) { beginPath(); roundedRect(c.r.x+2, c.r.y+1.5f, c.r.w-4, 7, 4); fillColor(hex(0xFFFFFF, 0.28f)); fill(); } else { beginPath(); roundedRect(c.r.x+.5f, c.r.y+.5f, c.r.w-1, c.r.h-1, 6); strokeWidth(1); strokeColor(hex(hv && !dim ? c.col : LINE)); stroke(); }
        const bool lightOn = on && c.col != LOCK; const bool arrow = c.p == B_PREV || c.p == B_NEXT; txt(c.r.x+c.r.w/2, c.r.y+(arrow ? 9.5f : 10.5f), s, fBold, arrow ? 18 : c.p == B_PRESET ? 14 : 11.5f, hex(lightOn ? 0xFFFFFF : INK, dim ? 0.35f : 1)); }

    void drawWave(const Ctl& c) {
        const int o = c.p, b = o ? p_bWave : p_aWave; const R& r = c.r; gloss(r.x, r.y, r.w, r.h); const Wavetable& w = tab(shown(b)); const bool live = showLive();
        auto ev = [&](int p) { return live ? eng->tele.eff[p] : toNorm(p, getV(p)); }; float v[220]; const float pos = ev(b+1);
        if (view[o] == 0) {
            const Wavetable& w2 = tab(shown(o ? p_aWave : p_bWave)); const float dx = 5.2f, dy = 3.9f, ww = r.w - 24 - dx*15, hh = 78; const float x0 = r.x+12, y0 = r.y + r.h - hh - 8;
            save(); intersectScissor(r.x, r.y, r.w, r.h); const int cur = (int)(pos*15 + 0.5f);
            for (int f = 15; f >= 0; --f) { const int n = 110; Engine::preview(w, w2, f/15.0f, 0, 0, 0, false, 0, v, n); if (f == cur) continue; Color k = hex(c.col, f > cur ? 0.24f : 0.34f); beginPath(); for (int i = 0; i < n; ++i) { const float px = x0 + f*dx + ww*i/(n-1), py = y0 - f*dy + hh*(0.5f-0.42f*v[i]); if (i) lineTo(px, py); else moveTo(px, py); } strokeWidth(1); strokeColor(k); stroke(); }
            Engine::preview(w, w2, pos, shown(b+2), ev(b+3), ev(b+4), getV(p_digi) > 0.5f, ev(o ? p_aPos : p_bPos), v, 220); trace(v, 220, x0 + pos*15*dx, y0 - pos*15*dy + hh*0.08f, ww, hh*0.84f, c.col, 5.2f, true); restore(); if (toNorm(p_mix, getV(p_mix)) == (o ? 0.0f : 1.0f)) txt(r.x+r.w-10, r.y+13, o ? "SILENT: TURN UP A / B" : "SILENT: TURN DOWN A / B", fBold, 10.5f, hex(0xFFFFFF, 0.6f), ALIGN_RIGHT | ALIGN_MIDDLE);
        } else { ensureShown(o); const UserTable& u = user[o]; const int f = std::min(drawFrame[o], u.frames-1); const R a = area(r);
            if (view[o] == 1) { beginPath(); moveTo(a.x, a.y+a.h/2); lineTo(a.x+a.w, a.y+a.h/2); for (int i = 1; i < 8; ++i) { moveTo(a.x+a.w*i/8, a.y); lineTo(a.x+a.w*i/8, a.y+a.h); } strokeWidth(1); strokeColor(hex(0xFFFFFF, 0.09f)); stroke(); for (int i = 0; i < 220; ++i) v[i] = u.frame(f)[i*511/219]; trace(v, 220, a.x, a.y, a.w, a.h, c.col, 4, true); }
            else { float h[32]; harmonics(u.frame(f), h); for (int i = 0; i < 32; ++i) { const float bw = a.w/32, hh = std::sqrt(h[i])*a.h; rr(a.x+i*bw+1, a.y, bw-2, a.h, 3, hex(0xFFFFFF, 0.05f)); if (hh > 1) { rr(a.x+i*bw+1, a.y+a.h-hh, bw-2, hh, std::min(3.0f, hh/2), hex(c.col)); rr(a.x+i*bw+2.5f, a.y+a.h-hh+1, 2, std::max(0.0f,hh-3), 1, hex(0xFFFFFF, 0.4f)); } } }
            const float y = r.y+r.h-22, fw = 270.0f/u.frames; for (int i = 0; i < u.frames; ++i) rr(r.x+8+i*fw, y, std::max(1.5f, fw-1.5f), 15, 3, hex(i == f ? c.col : 0x4A4352)); static const char* T[4] = {"SINE","SMOOTH","MORPH","FRAMES"}; for (int i = 0; i < 4; ++i) { const R q = tool(r, i); rr(q.x, q.y, q.w, q.h, 4, hex(q.in(mx,my) ? 0x6A6272 : 0x3A3342)); char fb[16]; std::snprintf(fb, sizeof fb, "%dF", u.frames); txt(q.x+q.w/2, q.y+8, i == 3 ? fb : T[i], fBold, 10, hex(0xFFFFFF)); } } }
    void ensureShown(int o) { const int t = (int)getV(o ? p_bWave : p_aWave); if (t != kFactoryTables + o) ensureUser(o); }
    static R area(const R& r) { return { r.x+8, r.y+8, r.w-16, r.h-36 }; }
    static R tool(const R& r, int i) { static const float xs[4] = {284, 318, 362, 404}, ws[4] = {32, 42, 40, 32}; return { r.x+xs[i], r.y+r.h-22, ws[i], 15 }; }
    static void harmonics(const float* f, float* h) { static std::vector<std::complex<float>> a(kUserSize); for (int i = 0; i < kUserSize; ++i) a[i] = f[i]; fft(a.data(), kUserSize, false); float mx = 1e-6f; for (int i = 0; i < 32; ++i) { h[i] = std::abs(a[i+1]); mx = std::max(mx, h[i]); } for (int i = 0; i < 32; ++i) h[i] /= mx; }
    static void setHarmonic(float* f, int k, float amt) { std::vector<std::complex<float>> a(kUserSize); float mx = 1e-6f; for (int i = 0; i < kUserSize; ++i) a[i] = f[i]; fft(a.data(), kUserSize, false); for (int i = 1; i < 33; ++i) mx = std::max(mx, std::abs(a[i])); const float cur = std::abs(a[k+1]); const std::complex<float> ph = cur > mx*1e-4f ? a[k+1]/cur : std::complex<float>(0,-1); a[k+1] = ph * (amt*amt*mx); a[kUserSize-k-1] = std::conj(a[k+1]); fft(a.data(), kUserSize, true); for (int i = 0; i < kUserSize; ++i) f[i] = a[i].real(); }
    void toolAct(int o, int t) {
        UserTable& u = user[o]; const int f = std::min(drawFrame[o], u.frames-1);
        if (t == 0) for (int i = 0; i < kUserSize; ++i) u.frame(f)[i] = std::sin(kTau*i/kUserSize);
        else if (t == 1) { std::vector<float> s(u.frame(f), u.frame(f)+kUserSize); for (int i = 0; i < kUserSize; ++i) { float a = 0; for (int k = -6; k <= 6; ++k) a += s[(i+k+kUserSize) & (kUserSize-1)]; u.frame(f)[i] = a/13; } u.normalise(f); }
        else if (t == 2) { if (u.frames < 3) { say("NEEDS 3+ FRAMES"); return; } for (int k = 1; k < u.frames-1; ++k) for (int i = 0; i < kUserSize; ++i) { const float x = (float)k/(u.frames-1); u.frame(k)[i] = u.frame(0)[i]*(1-x) + u.frame(u.frames-1)[i]*x; } say("MORPHED FIRST TO LAST FRAME"); }
        else { const int o0 = u.frames, n = o0 >= 32 ? 1 : o0*2; if (n > o0) { std::vector<float> s(u.data.begin(), u.data.begin()+o0*kUserSize); for (int k = 0; k < n; ++k) { const float x = o0 > 1 ? (float)k*(o0-1)/(n-1) : 0; const int a = std::min((int)x, o0-1), b = std::min(a+1, o0-1); for (int i = 0; i < kUserSize; ++i) u.frame(k)[i] = s[a*kUserSize+i]*(1-(x-a)) + s[b*kUserSize+i]*(x-a); } } else std::copy(u.frame(f), u.frame(f)+kUserSize, std::vector<float>::iterator(u.data.begin())); u.frames = n; drawFrame[o] = std::min(drawFrame[o], n-1); }
        touchUser(o); }
    void paintWave(int o, const R& r, float x, float y, bool first) {
        const R a = area(r); UserTable& u = user[o]; float* f = u.frame(std::min(drawFrame[o], u.frames-1)); const float nx = clampf((x-a.x)/a.w, 0, 0.9999f), ny = clampf((y-a.y)/a.h, 0, 1);
        if (view[o] == 1) { const float i1 = nx*kUserSize, v1 = 1-2*ny; if (first) { lastDrawI = i1; lastDrawV = v1; } const int s = (int)std::min(lastDrawI,i1), e = (int)std::max(lastDrawI,i1); for (int i = s; i <= e && i < kUserSize; ++i) { const float t = e > s ? (i-lastDrawI)/(i1-lastDrawI) : 1; f[i] = lastDrawV + (v1-lastDrawV)*clampf(t,0,1); } lastDrawI = i1; lastDrawV = v1; }
        else setHarmonic(f, (int)(nx*32), 1-ny); touchUser(o); }

    void drawCurves() {
        const bool live = showLive(); float e[kNumParams]; for (int p = 0; p < kNumParams; ++p) e[p] = live ? eng->tele.eff[p] : toNorm(p, getV(p)); float v[200];
        { const R r = {20, 362, 302, 76}; gloss(r.x, r.y, r.w, r.h); const float span = clampf(std::max(tTime(e[p_pTime])*1.3f, std::fabs(e[p_sAmt]-0.5f) > 0.01f ? 7/tSpringHz(e[p_sRate]) : 0.0f), 0.05f, 4.0f); float mxv = 14; for (int i = 0; i < 200; ++i) { v[i] = Engine::pitchCurve(e, span*i/199); mxv = std::max(mxv, std::fabs(v[i])*1.15f); } for (float& x : v) x /= mxv;
          beginPath(); moveTo(r.x+8, r.y+r.h/2); lineTo(r.x+r.w-8, r.y+r.h/2); strokeWidth(1); strokeColor(hex(0xFFFFFF, 0.16f)); stroke(); trace(v, 200, r.x+10, r.y+5, r.w-20, r.h-10, ORANGE, 4, true); char b[24]; std::snprintf(b, sizeof b, "%.0f ms", span*1000); txt(r.x+r.w-8, r.y+r.h-9, b, fText, 10, hex(0xFFFFFF, 0.55f), ALIGN_RIGHT | ALIGN_MIDDLE); }
        { const R r = {442, 362, 302, 76}; gloss(r.x, r.y, r.w, r.h); const float A = e[p_atk] < .001f ? 0 : tTime(e[p_atk]), H = e[p_hold] > .995f ? .5f : tTime(e[p_hold]), D = tTime(e[p_dec]), S = e[p_sus]*e[p_sus], Rl = tTime(e[p_rel]), k = Engine::curveK_(e[p_snap]); auto wd = [](float t) { return std::sqrt(t); }; const float tot = wd(A)+wd(H)+wd(D)+0.25f+wd(Rl), W = r.w-20; float x = r.x+10; const float y0 = r.y+r.h-7, h = r.h-14; beginPath(); moveTo(x, y0); x += W*wd(A)/tot; lineTo(x, y0-h); x += W*wd(H)/tot; lineTo(x, y0-h); for (int i = 1; i <= 24; ++i) lineTo(x + W*wd(D)/tot*i/24, y0-h*(S+(1-S)*Engine::curve_(i/24.0f, k))); x += W*wd(D)/tot; x += W*0.25f/tot; lineTo(x, y0-h*S); for (int i = 1; i <= 16; ++i) lineTo(x + W*wd(Rl)/tot*i/16, y0-h*S*Engine::curve_(i/16.0f, std::max(k,2.0f)));
          lineJoin(ROUND); lineCap(ROUND); strokeWidth(4); strokeColor(hex(GREEN)); stroke(); save(); translate(0,-1); strokeWidth(1); strokeColor(hex(0xFFFFFF,.75f)); stroke(); restore(); const float am = eng ? (float)eng->tele.amp : 0; rr(r.x+r.w-8, r.y+6+(r.h-12)*(1-am), 3, (r.h-12)*am, 1.5f, hex(GREEN)); }
        { const R r = {868, 362, 300, 76}; gloss(r.x, r.y, r.w, r.h); const float nt = 130.8f*0.25f; const int tr = (int)getV(p_track); const float sum = e[p_base]+e[p_width], hf = tr & 1 ? nt*std::pow(2.0f, e[p_base]*15.875f) : tCut(e[p_base]), lf = tr & 2 ? nt*std::pow(2.0f, sum*15.875f) : tCut(std::min(sum,1.1f)); const float hk = 1.35f*std::pow(1-e[p_hpq],1.6f)+.025f, lk = 1.35f*std::pow(1-e[p_lpq],1.6f)+.025f; const bool s4 = getV(p_slope) > .5f;
          for (int i = 0; i < 200; ++i) { const float f = 20*std::pow(1000.0f, i/199.0f), a = f/hf, b = f/lf; auto den = [](float w, float k) { return std::sqrt((1-w*w)*(1-w*w)+k*k*w*w); }; float m = a*a/den(a,hk) / den(b,lk); if (s4) m *= a*a/den(a,1.3f) / den(b,1.3f); v[i] = clampf((20*std::log10(m+1e-6f)+12)/36, -1, 1); } trace(v, 200, r.x+10, r.y+5, r.w-20, r.h-10, VIOLET, 4, true); } }

    void drawLfo(int l) {
        const float x = 12 + l*170; const int b = p_l1Dest + l*(p_l2Dest-p_l1Dest); char t[8]; std::snprintf(t, sizeof t, "LFO%d", l+1); card(x, 624, 166, 154, nullptr, COAL); txt(x+9, 642, t, fDisp, 9.5f, hex(COAL), ALIGN_LEFT | ALIGN_MIDDLE);
        const R r = {x+8, 680, 150, 32}; gloss(r.x, r.y, r.w, r.h, 6); float v[150]; const float d = 2*toNorm(b+6, getV(b+6))-1, in = toNorm(b+5, getV(b+5)); const int tr = (int)getV(b+1); for (int i = 0; i < 150; ++i) { float ph = i/149.0f*2; if (tr >= 3) ph = std::min(ph, tr == 3 ? .999f : .5f); const float u = ph - (int)ph; float y = Engine::lfoShape_((int)getV(b+2), u, std::sin(std::floor(ph*4+1)*12.9f)); if (in > .002f && std::fmod(i*(2+in*30)/149.0f, 1.0f) > .5f) y = 0; v[i] = y*(0.25f+0.72f*std::fabs(d))*(d < 0 ? -1 : 1); }
        trace(v, 150, r.x+6, r.y+4, r.w-12, r.h-8, std::fabs(d) > .01f && getV(b) > .5f ? PINK : 0x7A7282, 2, false); if (eng && eng->tele.active) { beginPath(); circle(r.x+r.w-5, r.y+r.h*(0.5f-0.36f*eng->tele.lfo[l]), 2.4f); fillColor(hex(0xFFFFFF)); fill(); } }

    void drawStep(const Ctl& c) {
        const int i = c.p; const Step& s = pat.s[i]; const int len = (int)val[p_seqL]; const bool off = i >= len, cur = eng && eng->tele.step == i; const float al = off ? 0.3f : 1; const R& r = c.r;
        if (c.k == STEP_NOTE) { rr(r.x, r.y, r.w, r.h, 5, hex(cur ? 0x4A3A56 : GLOSS, al)); const float m = r.y+r.h/2, y = m - clampf(s.note/24.0f,-1,1)*(r.h/2-5); if (s.trig) { rr(r.x+4, std::min(m,y)-2, r.w-8, std::fabs(m-y)+4, 3, hex(s.slide ? BLUE : PINK, al)); rr(r.x+6, std::min(m,y)-1, r.w-12, 1.6f, 0.8f, hex(0xFFFFFF, 0.55f*al)); } else { beginPath(); moveTo(r.x+6, m); lineTo(r.x+r.w-6, m); strokeWidth(1); strokeColor(hex(0xFFFFFF, 0.2f*al)); stroke(); } if (s.trig && (r.in(mx,my) || (drag >= 0 && ctl[drag].k == STEP_NOTE && ctl[drag].p == i))) { char b[8]; std::snprintf(b, sizeof b, "%+d", s.note); txt(r.x+r.w/2, s.note > 0 ? r.y+r.h-8 : r.y+8, b, fBold, 11, hex(0xFFFFFF)); } }
        else if (c.k == STEP_TRIG) { const uint32_t col = s.trig ? (s.slide ? BLUE : PINK) : (i % 4 == 0 ? 0xCFC8D8 : 0xDDD8E3); rr(r.x, r.y+1, r.w, r.h, 6, hex(INK, 0.2f*al)); rr(r.x, r.y, r.w, r.h-1, 6, hex(col, al)); rr(r.x+3, r.y+2, r.w-6, 7, 4, hex(0xFFFFFF, 0.35f*al)); if (s.trig && s.ratchet > 1) for (int k = 0; k < s.ratchet; ++k) { beginPath(); circle(r.x+r.w/2 + (k-(s.ratchet-1)*.5f)*3.8f, r.y+16, 1.5f); fillColor(hex(0xFFFFFF, al)); fill(); } if (cur) { beginPath(); roundedRect(r.x-1, r.y-1, r.w+2, r.h+1, 7); strokeWidth(2); strokeColor(hex(INK)); stroke(); } }
        else { const bool lk = s.hasLocks(), on = sel == i; int n = 0; for (float q : s.lock) n += q > kNoLock; char b[8]; std::snprintf(b, sizeof b, "%d", n); rr(r.x, r.y, r.w, r.h, 5, on ? hex(INK, al) : lk ? hex(LOCK, al) : hex(0xE9E5EE, al)); txt(r.x+r.w/2, r.y+8.5f, lk ? b : "LOCK", fBold, lk ? 11 : 9, on ? hex(LOCK) : hex(INK, lk ? al : 0.4f*al)); } }

    void onNanoDisplay() override {
        const float s = getWidth()/DW; scale(s, s); beginPath(); rect(0, 0, DW, DH+4); fillColor(hex(BODY)); fill();
        // header
        txt(16, 26, "ELASTOMER", fDisp, 25, hex(INK), ALIGN_LEFT | ALIGN_MIDDLE); { const R r = {796, 6, 412, 40}; gloss(r.x, r.y, r.w, r.h); if (eng) { float v[300]; const int w = eng->tele.scopeW; int st = 0; for (int i = 0; i < 480; ++i) { const float a = eng->tele.scope[(w+i) & 1023], b = eng->tele.scope[(w+i+1) & 1023]; if (a <= 0 && b > 0) { st = i; break; } } for (int i = 0; i < 300; ++i) v[i] = eng->tele.scope[(w+st+i*500/300) & 1023]*1.15f; trace(v, 300, r.x+10, r.y+3, r.w-34, r.h-6, PINK, 2.6f, true);
            const float pk[2] = {eng->tele.peakL, eng->tele.peakR}; for (int c = 0; c < 2; ++c) { const float m = clampf((20*std::log10(pk[c]+1e-5f)+48)/48, 0, 1); rr(r.x+r.w-17+c*6, r.y+5, 4, r.h-10, 2, hex(0xFFFFFF, 0.1f)); rr(r.x+r.w-17+c*6, r.y+5+(r.h-10)*(1-m), 4, (r.h-10)*m, 2, hex(m > 0.97f ? ORANGE : GREEN)); } } }
        for (int o = 0; o < 2; ++o) { const float x = o ? 806 : 12; card(x, 58, 462, 262, nullptr, INK); txt(x+12, 76, o ? "B" : "A", fDisp, 20, hex(o ? BLUE : PINK), ALIGN_LEFT | ALIGN_MIDDLE); txt(x+184, 76, view[o] ? "DRAG TO DRAW" : "", fBold, 11, hex(SOFT), ALIGN_LEFT | ALIGN_MIDDLE); }
        card(482, 58, 316, 262, "BLEND", INK); beginPath(); moveTo(496, 152); lineTo(784, 152); moveTo(496, 230); lineTo(784, 230); strokeWidth(1); strokeColor(hex(LINE)); stroke(); txt(494, 182, "UNISON", fDisp, 9.5f, hex(INK), ALIGN_LEFT | ALIGN_MIDDLE); txt(494, 258, "WAVE", fDisp, 9.5f, hex(INK), ALIGN_LEFT | ALIGN_MIDDLE); txt(494, 272, "ENVELOPE", fDisp, 9.5f, hex(INK), ALIGN_LEFT | ALIGN_MIDDLE); card(12, 328, 416, 178, "PITCH", ORANGE); card(434, 328, 416, 178, "VOLUME", GREEN); card(858, 328, 410, 178, "FILTER", VIOLET);
        fxCards(); drawCurves(); for (int l = 0; l < 3; ++l) drawLfo(l);
        card(526, 624, 584, 154, nullptr, INK); txt(536, 642, sel >= 0 ? "LOCKING" : "LOCKS", fDisp, sel >= 0 ? 9.5f : 10.5f, hex(sel >= 0 ? PINK : INK), ALIGN_LEFT | ALIGN_MIDDLE);
        if (sel >= 0) { char b[40]; std::snprintf(b, sizeof b, "STEP %d: TURN KNOBS", sel+1); txt(958, 642, b, fBold, 11, hex(PINK), ALIGN_LEFT | ALIGN_MIDDLE); } card(1114, 624, 154, 154, nullptr, PINK);
        const int hv = drag >= 0 ? drag : menu.open ? -1 : hot;
        for (int i = 0; i < (int)ctl.size(); ++i) { const Ctl& c = ctl[i]; switch (c.k) { case KNOB: drawKnob(c, i == hv); break; case SELECT: drawSelect(c, i == hv); break; case BUTTON: if (c.p == B_CLRSEQ && sel >= 0) break; drawButton(c, i == hv); break; case MINI: drawMini(c, i == hv); break; case WAVE: drawWave(c); break; case STEP_NOTE: case STEP_TRIG: case STEP_SEL: drawStep(c); break;
            case PAD: { gloss(c.r.x, c.r.y, c.r.w, c.r.h); const float px = c.r.x + c.r.w*toNorm(p_padX, val[p_padX]), py = c.r.y + c.r.h*(1-toNorm(p_padY, val[p_padY])); beginPath(); moveTo(px, c.r.y+4); lineTo(px, c.r.y+c.r.h-4); moveTo(c.r.x+4, py); lineTo(c.r.x+c.r.w-4, py); strokeWidth(1); strokeColor(hex(0xFFFFFF, 0.18f)); stroke(); const float bx = clampf(px, c.r.x+11, c.r.x+c.r.w-11), by = clampf(py, c.r.y+11, c.r.y+c.r.h-11); beginPath(); circle(bx, by, 10); fillPaint(radialGradient(bx-3, by-4, 1, 17, hex(0xFFB3D7), hex(0xC4005F))); fill(); beginPath(); ellipse(bx-2, by-5, 4, 2); fillColor(hex(0xFFFFFF, .8f)); fill(); break; }
            case KEYS: drawKeys(c.r); break; } }
        if (now() - toastT < 2.2) { fontFaceId(fBold); fontSize(13); textLetterSpacing(0); Rectangle<float> bd; const float w = textBounds(0, 0, toast.c_str(), nullptr, bd) + 28; rr(640-w/2, 48, w, 26, 13, hex(INK)); txt(640, 61, toast.c_str(), fBold, 13, hex(0xFFFFFF)); }
        if (menu.open) drawMenu(); }
    void fxCards() { struct F { float x, w; const char* t; }; static const F f[7] = { {12,108,"DIST"},{125,158,"BODY"},{288,107,"EQ"},{400,209,"FLANGER"},{614,260,"DELAY"},{879,158,"REVERB"},{1042,226,"PRESSURE"} }; for (const F& c : f) { card(c.x, 514, c.w, 102, nullptr, COAL); txt(c.x+10, 536, c.t, fDisp, 9, hex(COAL), ALIGN_LEFT | ALIGN_MIDDLE); } }

    // ------------------------------------------------------------ keyboard strip, C1..B6
    static bool black(int n) { n %= 12; return n==1||n==3||n==6||n==8||n==10; }
    static int whiteIdx(int n) { static const int w[12] = {0,0,1,1,2,3,3,4,4,5,5,6}; return (n/12)*7 + w[n%12]; }
    int keyAt(const R& r, float x, float y) const { const float w = r.w/42; int best = -1; for (int n = 24; n < 96; ++n) { const float kx = r.x + (whiteIdx(n)-14)*w; if (black(n)) { const float bx = kx + w*0.68f; if (y < r.y+r.h*0.6f && x >= bx && x < bx + w*0.64f) return n; } else if (x >= kx && x < kx+w) best = n; } return best; }
    void drawKeys(const R& r) { const float w = r.w/42; for (int pass = 0; pass < 2; ++pass) for (int n = 24; n < 96; ++n) { if (black(n) != (pass == 1)) continue; const float kx = r.x + (whiteIdx(n)-14)*w; const bool dn = n == keyDown; if (!pass) { rr(kx+0.5f, r.y, w-1.5f, r.h, 4, dn ? hex(PINK) : hex(0xFDFCFE)); if (n % 12 == 0) { char b[8]; std::snprintf(b, sizeof b, "C%d", n/12-1); txt(kx+w/2, r.y+r.h-8, b, fText, 10, hex(dn ? 0xFFFFFF : SOFT)); } } else { rr(kx+w*0.68f, r.y, w*0.64f, r.h*0.6f, 3, dn ? hex(PINK) : hex(INK)); rr(kx+w*0.76f, r.y+1.5f, w*0.48f, 4, 2, hex(0xFFFFFF, 0.25f)); } } }
    void playKey(int n) { if (n == keyDown) return; if (n >= 0) sendNote(0, (uint8_t)n, 105); if (keyDown >= 0) sendNote(0, (uint8_t)keyDown, 0); keyDown = n; }

    // ------------------------------------------------------------ menus
    void drawMenu() { const R b = menu.box(); rr(b.x-1, b.y+3, b.w+2, b.h+2, 10, hex(INK, 0.3f)); rr(b.x, b.y, b.w, b.h, 9, hex(GLOSS)); for (int i = 0; i < (int)menu.it.size(); ++i) { const Menu::It& t = menu.it[i]; const float x = b.x+6+(i/menu.rows)*menu.colW, y = b.y+6+(i%menu.rows)*18; const bool h = !t.head && t.v != -999 && mx >= x && mx < x+menu.colW && my >= y && my < y+18; if (h || t.on) rr(x, y, menu.colW-2, 17, 5, hex(h ? PINK : 0x4A4352)); txt(x+8, y+9, t.s.c_str(), t.head ? fDisp : fBold, t.head ? 9 : 12, t.head ? hex(PINK) : hex(0xFFFFFF), ALIGN_LEFT | ALIGN_MIDDLE); } }
    void openMenu(float x, float y) { menu.open = true; menu.x = x; menu.y = y; const R b = menu.box(); if (b.x+b.w > DW-6) menu.x = DW-6-b.w; if (b.y+b.h > DH-6) menu.y = std::max(6.0f, DH-6-b.h); if (menu.x < 6) menu.x = 6; }
    void menuFor(const Ctl& c) {
        const int p = c.p; menu.it.clear(); const int cur = (int)(getV(p)+.5f); menu.rows = 24; menu.colW = 112;
        if (isDest(p)) { menu.colW = 128; menu.rows = 26; const DestList& D = dests(); menu.it.push_back({"NONE", 0, false, cur == 0}); struct G { int first; const char* t; }; static const G g[] = { {p_aPos,"WAVE"},{p_pitch,"PITCH"},{p_atk,"VOLUME"},{p_base,"FILTER"},{p_drive,"EFFECTS"},{p_l1Spd,"LFOS"} }; int k = 0; for (int i = 1; i < D.count; ++i) { if (k < 6 && D.id[i] >= g[k].first) { menu.it.push_back({g[k].t, -999, true, false}); ++k; } menu.it.push_back({kParams[D.id[i]].name, i, false, i == cur}); } }
        else { const int n = (int)kParams[p].max; for (int i = 0; i <= n; ++i) menu.it.push_back({kParams[p].names[i], i, false, i == cur}); menu.rows = p == p_aWave || p == p_bWave ? 11 : 24; }
        menu.pick = [this, p](int v) { setV(p, (float)v); }; openMenu(c.r.x, c.r.y + 22); }
    void presetMenu(const Ctl& c) { menu.it.clear(); menu.rows = 24; menu.colW = 168; const char* last = ""; for (int i = 0; i < kNumPresets; ++i) { if (std::strcmp(last, kPresets[i].category)) { last = kPresets[i].category; menu.it.push_back({last, -999, true, false}); } menu.it.push_back({kPresets[i].name, i, false, presetName == kPresets[i].name}); } menu.pick = [this](int v) { loadPreset(v); }; openMenu(c.r.x, c.r.y+22); }

    // ------------------------------------------------------------ input
    int hit(float x, float y) const { for (int i = (int)ctl.size()-1; i >= 0; --i) if (ctl[i].r.in(x, y)) return i; return -1; }
    float stepVal(int q) const { const Step& s = pat.s[sel]; return q == 0 ? (float)s.note : q == 1 ? (float)s.vel : q == 2 ? (float)s.gate : (float)s.ratchet; }
    void setStep(int q, float v) { Step& s = pat.s[sel]; const int k = (int)std::floor(v+.5f); if (q == 0) s.note = std::max(-24, std::min(24,k)); else if (q == 1) s.vel = std::max(1, std::min(127,k)); else if (q == 2) s.gate = std::max(1, std::min(100,k)); else s.ratchet = std::max(1, std::min(8,k)); patDirty = true; }
    void press(const Ctl& c) {
        const int u = c.aux; switch (c.p) { case B_PREV: loadPreset(presetIdx-1); break; case B_NEXT: loadPreset(presetIdx+1); break; case B_PRESET: presetMenu(c); break; case B_MUTATE: mutate(); break; case B_SAVE: browse(1, "Save Elastomer preset", true, (presetName + ".elasto").c_str()); break; case B_LOAD: browse(2, "Open Elastomer preset", false); break;
            case B_VIEW: view[u] = 0; break; case B_DRAW: case B_HARM: ensureUser(u); view[u] = c.p == B_DRAW ? 1 : 2; drawFrame[u] = std::min(user[u].frames-1, (int)std::lround(toNorm(p_aPos, getV(u ? p_bPos : p_aPos))*(user[u].frames-1))); break; case B_WAV: browse(3+u, "Import wavetable or single-cycle WAV", false); break;
            case B_CLRSEQ: if (sel < 0) { for (Step& s : pat.s) s = Step(); patDirty = true; say("PATTERN CLEARED"); } break; case B_SLIDE: if (sel >= 0) { pat.s[sel].slide = !pat.s[sel].slide; patDirty = true; } break; case B_CLRLOCK: if (sel >= 0) { pat.s[sel].clearLocks(); patDirty = true; } break; case B_DONE: sel = -1; break; default: break; } }
    bool onMouse(const MouseEvent& ev) override {
        const float s = getWidth()/DW; const float x = ev.pos.getX()/s, y = ev.pos.getY()/s; mx = x; my = y; shift = ev.mod & kModifierShift;
        if (!ev.press) { if (drag >= 0) { const Ctl& c = ctl[drag]; if (c.k == KNOB || c.k == MINI) { if (c.p >= 0 && !locking(c.p)) editParameter(c.p, false); } else if (c.k == PAD) { setV(p_padX, 0, false); setV(p_padY, 0, false); editParameter(p_padX, false); editParameter(p_padY, false); } else if (c.k == KEYS) playKey(-1); drag = -1; return true; } return false; }
        if (menu.open) { const R b = menu.box(); menu.open = false; if (b.in(x,y)) { const int col = (int)((x-b.x-6)/menu.colW), row = (int)((y-b.y-6)/18), i = col*menu.rows+row; if (row >= 0 && row < menu.rows && i >= 0 && i < (int)menu.it.size() && !menu.it[i].head) { auto f = menu.pick; f(menu.it[i].v); } } return true; }
        const int h = hit(x, y); if (h < 0) return false; const Ctl c = ctl[h]; const double t = now(); const bool dbl = ev.button == 1 && h == lastClickCtl && t - lastClick < 0.3; lastClick = t; lastClickCtl = h; lastX = x; lastY = y;
        if (ev.button != 1) { // secondary button: clear a lock or reset; toggles slide on steps
            if (c.k == KNOB || c.k == SELECT || (c.k == MINI && c.p >= 0)) { if (locking(c.p) && pat.s[sel].lock[c.p] > kNoLock) { pat.s[sel].lock[c.p] = kNoLock; patDirty = true; } else setV(c.p, kParams[c.p].def); } else if (c.k == STEP_TRIG) { pat.s[c.p].slide = !pat.s[c.p].slide; patDirty = true; } else if (c.k == STEP_SEL) { pat.s[c.p].clearLocks(); patDirty = true; } return true; }
        switch (c.k) {
        case KNOB: if (dbl) { setV(c.p, kParams[c.p].def); return true; } drag = h; dragN = toNorm(c.p, getV(c.p)); if (!locking(c.p)) editParameter(c.p, true); break;
        case MINI: if (c.p < 0 && sel < 0) { say("PICK A STEP'S LOCK TAB FIRST"); return true; } drag = h; dragN = c.p >= 0 ? toNorm(c.p, val[c.p]) : stepVal(-10-c.p); if (c.p >= 0) { if (dbl) { drag = -1; setV(c.p, kParams[c.p].def); return true; } editParameter(c.p, true); } break;
        case SELECT: menuFor(c); break; case BUTTON: press(c); break;
        case WAVE: if (view[c.p] == 0) { drag = h; dragN = toNorm(p_aPos, getV(c.p ? p_bPos : p_aPos)); } else { for (int i = 0; i < 4; ++i) if (tool(c.r, i).in(x,y)) { toolAct(c.p, i); return true; } if (y > c.r.y+c.r.h-26) { const int f = (int)((x-c.r.x-8)/270*user[c.p].frames); if (f >= 0 && f < user[c.p].frames) { drawFrame[c.p] = f; setV(c.p ? p_bPos : p_aPos, user[c.p].frames > 1 ? 127.0f*f/(user[c.p].frames-1) : 0); } return true; } drag = h; paintWave(c.p, c.r, x, y, true); } break;
        case STEP_NOTE: drag = h; dragN = (float)pat.s[c.p].note; if (!pat.s[c.p].trig) { pat.s[c.p].trig = true; patDirty = true; } break;
        case STEP_TRIG: pat.s[c.p].trig = !pat.s[c.p].trig; patDirty = true; if (val[p_seqM] < 0.5f) { const int k = sel; sel = -1; setV(p_seqM, 1); sel = k; say("SEQ ON: HOLD A KEY"); } break;
        case STEP_SEL: sel = sel == c.p ? -1 : c.p; break;
        case PAD: drag = h; editParameter(p_padX, true); editParameter(p_padY, true); pad(c.r, x, y); break;
        case KEYS: drag = h; playKey(keyAt(c.r, x, y)); break; }
        return true; }
    void pad(const R& r, float x, float y) { setV(p_padX, fromNorm(p_padX, clampf((x-r.x)/r.w,0,1)), false); setV(p_padY, fromNorm(p_padY, clampf(1-(y-r.y)/r.h,0,1)), false); }
    bool onMotion(const MotionEvent& ev) override {
        const float s = getWidth()/DW; const float x = ev.pos.getX()/s, y = ev.pos.getY()/s; mx = x; my = y; shift = ev.mod & kModifierShift; if (drag < 0) { hot = hit(x, y); return false; } const Ctl c = ctl[drag]; const float dy = lastY - y, dx = x - lastX, f = shift ? 0.12f : 1; lastX = x; lastY = y;
        switch (c.k) {
        case KNOB: dragN = clampf(dragN + (dy + dx*0.3f)*f/170, 0, 1); setV(c.p, fromNorm(c.p, dragN), false); break;
        case MINI: if (c.p >= 0) { dragN = clampf(dragN + (dx + dy)*f/130, 0, 1); setV(c.p, fromNorm(c.p, dragN), false); } else { const int q = -10-c.p; dragN += (dx+dy)*f*(q == 0 ? 0.25f : q == 3 ? 0.08f : 0.8f); setStep(q, dragN); } break;
        case WAVE: if (view[c.p] == 0) { dragN = clampf(dragN + dx*f/330, 0, 1); setV(c.p ? p_bPos : p_aPos, dragN*127); } else paintWave(c.p, c.r, x, y, false); break;
        case STEP_NOTE: dragN += dy*f*0.45f; { const int n = std::max(-24, std::min(24, (int)std::lround(dragN))); if (n != pat.s[c.p].note) { pat.s[c.p].note = n; patDirty = true; } } break;
        case PAD: pad(c.r, x, y); break; case KEYS: playKey(keyAt(c.r, clampf(x, c.r.x, c.r.x+c.r.w-1), clampf(y, c.r.y, c.r.y+c.r.h-1))); break; default: break; }
        return true; }
    bool onScroll(const ScrollEvent& ev) override {
        const float s = getWidth()/DW; const int h = hit(ev.pos.getX()/s, ev.pos.getY()/s); if (h < 0 || menu.open) return false; const Ctl& c = ctl[h]; const float d = (float)ev.delta.getY() * ((ev.mod & kModifierShift) ? 0.2f : 1); if (d == 0) return false;
        if (c.k == KNOB || (c.k == MINI && c.p >= 0)) { const ParamInfo& i = kParams[c.p]; setV(c.p, getV(c.p) + (i.kind == I ? (d > 0 ? 1 : -1) : d*(i.max-i.min)/64)); }
        else if (c.k == SELECT && !isDest(c.p)) setV(c.p, getV(c.p) + (d > 0 ? -1 : 1)); else if (c.k == WAVE) { const int p = c.p ? p_bPos : p_aPos; setV(p, getV(p) + d*4); } else if (c.k == STEP_TRIG) { Step& st = pat.s[c.p]; st.ratchet = std::max(1, std::min(8, st.ratchet + (d > 0 ? 1 : -1))); patDirty = true; } else return false; return true; }
private:
    DISTRHO_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(ElastomerUI)
};
UI* createUI() { return new ElastomerUI(); }
END_NAMESPACE_DISTRHO
