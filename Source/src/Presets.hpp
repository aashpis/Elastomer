// Elastomer - factory presets. Values are in knob units; anything not mentioned is at its default.
#pragma once
#include "Params.hpp"
#include <string>

namespace elasto {
struct Preset { const char* category; const char* name; const char* params; const char* pattern; int note; };

// Apply "key=value;key=value". Destinations are written by parameter key (l1Dest=pitch). set(id, value) receives knob units.
template <class F> void parseParams(const char* t, F set) {
    while (*t) {
        while (*t == ';' || *t == '\n' || *t == ' ' || *t == '\r') ++t;
        const char* q = t; while (*q && *q != '=' && *q != ';') ++q; if (*q != '=') { while (*t && *t != ';') ++t; continue; }
        const int p = findParam(t, (size_t)(q - t)); ++q; const char* e = q; while (*e && *e != ';' && *e != '\n' && *e != '\r') ++e;
        if (p >= 0) { if (isDest(p)) { const int d = findParam(q, (size_t)(e - q)); set(p, d >= 0 ? (float)dests().indexOf[d] : 0.0f); }
            else { float v = (float)std::atof(q); const ParamInfo& i = kParams[p]; set(p, v < i.min ? i.min : v > i.max ? i.max : v); } }
        t = e;
    }
}
template <class Str> void writeParams(const float* v, Str& o) {
    char b[96]; for (int p = 0; p < kNumParams; ++p) { if (isDest(p)) { const int k = (int)(v[p] + .5f); std::snprintf(b, sizeof b, "%s=%s;", kParams[p].key, k > 0 && k < dests().count ? kParams[dests().id[k]].key : "none"); }
        else std::snprintf(b, sizeof b, "%s=%.3f;", kParams[p].key, v[p]); o += b; }
}

static const Preset kPresets[] = {
{ "INIT","Init", "", "", 48 },

// ---------------------------------------------------------------- BASS
{ "BASS","Latex Bass", "aWave=1;aPos=22;wAmtA=38;wDec=74;pAmt=19;pTime=46;pCurve=80;sAmt=7;sRate=78;sDamp=70;sub=62;width=58;wOfs=44;fDec=72;lpq=66;drive=22;dec=92;sus=70;rel=52;squash=38;clip=17;portM=1;port=52;voice=1;vDest=wOfs;vAmt=16;xDest=aPos;xAmt=50;yDest=sAmt;yAmt=40;out=91", "", 36 },
{ "BASS","Elastic Band", "aWave=3;aPos=58;aMode=3;aWarp=30;sAmt=26;sRate=66;sDamp=30;pAmt=-10;pTime=40;wAmtA=44;wDec=88;dec=94;sus=0;snap=50;rel=70;sub=40;body=0;bodyM=46;bodyD=88;width=84;wOfs=26;fDec=84;lpq=40;drive=16;squash=43;clip=15;xDest=sAmt;xAmt=40;yDest=sRate;yAmt=40;out=74", "", 36 },
{ "BASS","Hard Rubber", "aWave=13;aPos=34;wAmtA=60;wDec=70;aMode=7;aWarp=26;pAmt=24;pTime=42;pCurve=90;sub=70;subOct=0;drive=44;drvT=1;width=80;lpq=52;wOfs=30;fDec=66;dec=90;sus=78;rel=46;eqF=72;eqG=18;squash=52;clip=31;portM=1;port=46;voice=1;l1Dest=aWarp;l1Wave=1;l1Trig=1;l1Mult=4;l1Spd=64;l1Dpth=14;xDest=aPos;xAmt=60;yDest=drive;yAmt=30;out=87", "", 31 },
{ "BASS","Undertow", "aWave=0;aPos=0;aMode=7;aWarp=18;sub=50;subOct=0;l1Dest=pitch;l1Wave=0;l1Trig=0;l1Mult=2;l1Spd=48;l1Dpth=2;l2Dest=aWarp;l2Wave=0;l2Trig=0;l2Mult=1;l2Spd=64;l2Dpth=16;drive=14;width=62;lpq=10;atk=30;dec=110;sus=112;rel=74;portM=2;port=76;squash=27;clip=11;xDest=aWarp;xAmt=50;yDest=pitch;yAmt=16;out=84", "", 28 },
{ "BASS","PVC Reese", "aWave=0;aPos=64;bWave=8;bPos=40;mix=58;bSemi=-12;uni=4;uDet=52;uWid=80;phase=0;sub=54;width=56;lpq=56;l1Dest=width;l1Wave=1;l1Trig=0;l1Mult=2;l1Spd=64;l1Dpth=12;flM=70;flR=32;flD=60;flF=34;drive=26;dec=127;sus=127;rel=50;squash=45;clip=17;portM=1;port=58;voice=1;xDest=width;xAmt=34;yDest=flF;yAmt=30;out=85", "", 31 },
{ "BASS","Pressure Hose", "aWave=14;aPos=14;aMode=2;aWarp=20;l1Dest=aWarp;l1Wave=1;l1Trig=1;l1Mult=4;l1Spd=48;l1Dpth=34;sub=72;pAmt=12;pTime=38;drive=36;drvT=0;width=92;lpq=30;dec=110;sus=120;rel=44;eqF=84;eqG=20;squash=56;clip=24;portM=1;port=60;voice=1;xDest=l1Spd;xAmt=50;yDest=aPos;yAmt=60;out=66", "", 33 },

// ---------------------------------------------------------------- KICKS + HITS
{ "HITS","Pressure Kick", "aWave=0;aPos=4;aMode=7;aWarp=20;pAmt=46;pTime=66;pCurve=86;hold=50;dec=86;sus=0;snap=34;rel=66;drive=36;drvT=0;noise=0;eqF=44;eqG=12;squash=41;clip=35;vSens=20;xDest=pTime;xAmt=30;yDest=drive;yAmt=34;out=76", "", 31 },
{ "HITS","Trampoline Kick", "aWave=3;aPos=10;wAmtA=34;wDec=66;pAmt=36;pTime=58;pCurve=74;sAmt=20;sRate=62;sDamp=42;hold=58;dec=94;sus=0;snap=30;rel=86;sub=40;drive=30;squash=50;clip=32;vSens=20;xDest=sAmt;xAmt=40;yDest=sRate;yAmt=40;out=76", "", 31 },
{ "HITS","Whip Iron", "aWave=6;aPos=70;wAmtA=-50;wDec=70;bWave=15;bPos=60;mix=50;pAmt=36;pTime=58;pCurve=70;sAmt=12;sRate=100;sDamp=20;noise=70;nColor=20;dec=84;sus=0;snap=80;rel=70;body=3;bodyM=62;bodyD=58;base=30;drive=32;drvT=1;eqF=94;eqG=16;rMix=46;rSize=14;rDec=56;squash=47;clip=22;xDest=bodyT;xAmt=50;yDest=pAmt;yAmt=40;out=89", "", 48 },
{ "HITS","Vinyl Glove Slap", "aWave=8;aPos=80;mix=0;aBits=30;noise=127;vol=122;nColor=-4;pAmt=20;pTime=36;hold=30;dec=76;sus=0;snap=78;rel=60;l1Dest=vol;l1Wave=5;l1Trig=3;l1Mult=7;l1Spd=40;l1Dpth=-30;body=1;bodyM=44;bodyD=48;bodyT=19;base=48;hpq=60;drive=42;drvT=1;rMix=34;rSize=30;rDec=36;squash=74;clip=23;xDest=bodyT;xAmt=50;yDest=dec;yAmt=30;out=119", "", 55 },
{ "HITS","Corrugated Sheet", "aWave=6;aPos=100;bWave=6;bPos=40;bSemi=7;bFine=20;mix=64;aMode=9;aWarp=90;dec=98;sus=0;snap=80;rel=90;pAmt=-6;pTime=70;sAmt=10;sRate=92;sDamp=24;body=3;bodyM=44;bodyD=74;flM=74;flR=50;flD=30;flF=52;drive=24;base=44;rMix=36;rSize=10;rDec=70;squash=37;clip=15;xDest=bSemi;xAmt=40;yDest=flD;yAmt=40;out=96", "", 45 },
{ "HITS","Glass Drop", "aWave=7;aPos=30;wAmtA=50;wDec=60;bWave=12;bPos=30;bSemi=19;mix=44;pAmt=-24;pTime=30;dec=80;sus=0;snap=90;rel=96;body=2;bodyM=54;bodyD=76;base=44;dSnd=30;dTim=24;dFb=36;rMix=40;rSize=70;rDec=66;squash=22;xDest=aPos;xAmt=60;yDest=bSemi;yAmt=50;voice=2;out=127", "", 72 },

// ---------------------------------------------------------------- TOYS
{ "TOYS","Bubble Pop", "aWave=0;aPos=2;pAmt=-20;pTime=74;pCurve=6;hold=30;dec=74;sus=0;snap=52;rel=72;drive=10;squash=19;vSens=30;vDest=pAmt;vAmt=-10;rMix=16;rSize=30;rDec=30;xDest=pTime;xAmt=30;yDest=pAmt;yAmt=30;pitch=12;sAmt=-2;sRate=96;vol=112;out=126", "", 72 },
{ "TOYS","Bubble Bath", "aWave=2;aPos=10;pAmt=-20;pTime=66;pCurve=8;hold=22;dec=66;sus=0;snap=50;l1Dest=pitch;l1Wave=11;l1Trig=1;l1Mult=0;l1Spd=1;l1Dpth=20;l2Dest=pTime;l2Wave=11;l2Trig=1;l2Mult=0;l2Spd=1;l2Dpth=12;l3Dest=pan;l3Wave=11;l3Trig=1;l3Mult=0;l3Spd=1;l3Dpth=26;quant=0;dSnd=24;dTim=24;dFb=50;rMix=30;rSize=60;rDec=50;squash=25;seqM=1;seqR=3;xDest=pitch;xAmt=24;yDest=dFb;yAmt=40;pitch=12;vol=112;out=123",
  "1,0,110,60,0,1|1,0,70,50,0,2|0,0,100,50,0,1|1,7,100,60,0,1|1,0,90,50,0,3|0,0,100,50,0,1|1,12,110,60,0,1|1,0,60,50,0,1|1,-5,100,60,0,4|0,0,100,50,0,1|1,3,100,50,0,1|1,0,80,50,0,2|0,0,100,50,0,1|1,12,120,60,0,1|1,0,80,50,0,6|1,7,90,50,0,1", 67 },
{ "TOYS","Balloon Squeak", "aWave=5;aPos=40;aMode=2;aWarp=30;l1Dest=pitch;l1Wave=11;l1Trig=0;l1Mult=6;l1Spd=80;l1Dpth=4;l2Dest=aPos;l2Wave=1;l2Trig=1;l2Mult=3;l2Spd=70;l2Dpth=30;l3Dest=pitch;l3Wave=0;l3Trig=1;l3Mult=3;l3Spd=40;l3Dpth=6;noise=24;nColor=30;base=62;hpq=74;width=50;lpq=70;atk=30;dec=110;sus=110;rel=40;portM=2;port=72;drive=22;squash=37;clip=12;xDest=pitch;xAmt=30;yDest=aPos;yAmt=60;out=72", "", 72 },
{ "TOYS","Coil Toy", "aWave=8;aPos=30;sAmt=64;sRate=92;sDamp=26;quant=2;dec=86;sus=0;snap=40;rel=80;aMode=4;aWarp=30;wAmtA=40;body=0;bodyM=30;bodyD=70;width=100;drive=18;dSnd=-24;dTim=12;dFb=44;squash=37;clip=10;xDest=sRate;xAmt=40;yDest=sAmt;yAmt=-50;out=87", "", 60 },
{ "TOYS","Zip Up", "aWave=19;aPos=40;aMode=6;aWarp=60;l1Dest=pitch;l1Wave=4;l1Trig=3;l1Mult=2;l1Spd=100;l1Dpth=26;l2Dest=aWarp;l2Wave=4;l2Trig=3;l2Mult=2;l2Spd=100;l2Dpth=-40;l3Dest=vol;l3Wave=5;l3Trig=1;l3Mult=7;l3Spd=64;l3Dpth=40;hold=40;dec=112;sus=0;rel=40;srr=30;base=40;hpq=30;drive=20;flM=50;flF=40;squash=43;clip=12;xDest=l3Spd;xAmt=50;yDest=pitch;yAmt=30;out=89", "", 55 },
{ "TOYS","Rain Arcade", "aWave=11;aPos=20;l1Dest=pitch;l1Wave=3;l1Trig=1;l1Mult=6;l1Spd=60;l1Intl=74;l1Dpth=30;quant=4;dec=104;sus=60;rel=80;digi=1;srr=24;dSnd=40;dTim=36;dFb=60;rMix=24;rSize=80;rDec=70;squash=31;xDest=l1Spd;xAmt=60;yDest=l1Intl;yAmt=60;out=82", "", 72 },
{ "TOYS","Fizz Pour", "aWave=9;aPos=40;wAmtA=60;wAtk=96;wDec=96;noise=90;nColor=40;l1Dest=vol;l1Wave=11;l1Trig=1;l1Mult=7;l1Spd=90;l1Dpth=44;l2Dest=base;l2Wave=11;l2Trig=1;l2Mult=6;l2Spd=100;l2Dpth=18;base=84;hpq=80;atk=70;dec=110;sus=70;rel=90;flM=60;flR=44;flF=48;rMix=30;rSize=50;squash=37;xDest=base;xAmt=30;yDest=l1Spd;yAmt=60;out=119", "", 60 },

// ---------------------------------------------------------------- VOICES
{ "VOICES","Doll Vowel", "aWave=17;aPos=20;l1Dest=aPos;l1Wave=1;l1Trig=1;l1Mult=2;l1Spd=80;l1Dpth=36;l2Dest=fine;l2Wave=0;l2Trig=1;l2Mult=4;l2Spd=88;l2Dpth=18;pAmt=-5;pTime=62;pCurve=30;atk=34;dec=110;sus=112;rel=60;portM=2;port=66;uni=1;uDet=16;uWid=60;eqF=100;eqG=14;drive=12;squash=41;clip=8;rMix=20;rSize=56;rDec=50;xDest=aPos;xAmt=64;yDest=pitch;yAmt=16;out=73", "", 64 },
{ "VOICES","Chew", "aWave=4;aPos=10;aMode=2;aWarp=16;l1Dest=aPos;l1Wave=11;l1Trig=1;l1Mult=4;l1Spd=64;l1Dpth=50;pAmt=8;pTime=50;sAmt=5;sRate=60;drive=30;drvT=0;sub=40;dec=96;sus=70;rel=50;width=106;lpq=30;squash=52;clip=18;portM=2;port=50;xDest=aPos;xAmt=64;yDest=aWarp;yAmt=50;out=79", "", 43 },
{ "VOICES","Foam Choir", "aWave=4;aPos=30;bWave=17;bPos=70;bSemi=12;mix=54;uni=5;uDet=44;uWid=120;phase=0;l1Dest=aPos;l1Wave=0;l1Trig=0;l1Mult=0;l1Spd=60;l1Dpth=30;atk=86;dec=127;sus=127;rel=96;voice=2;base=26;eqF=104;eqG=8;rMix=70;rSize=106;rDec=88;squash=25;xDest=aPos;xAmt=64;yDest=bPos;yAmt=64;out=69", "", 60 },
{ "VOICES","Squeal", "aWave=17;aPos=100;aMode=1;aWarp=20;l1Dest=aWarp;l1Wave=9;l1Trig=3;l1Mult=1;l1Spd=127;l1Dpth=40;l2Dest=pitch;l2Wave=1;l2Trig=1;l2Mult=5;l2Spd=60;l2Dpth=3;pAmt=-20;pTime=72;pCurve=20;dec=110;sus=100;rel=66;drive=34;base=50;hpq=40;flM=46;flF=-40;squash=50;clip=20;dSnd=22;dTim=48;dFb=40;xDest=aWarp;xAmt=50;yDest=pitch;yAmt=30;out=71", "", 67 },

// ---------------------------------------------------------------- LEADS + PLUCKS
{ "LEADS","Sugar Lead", "aWave=10;aPos=24;bWave=0;bPos=64;bSemi=12;mix=48;uni=6;uDet=50;uWid=110;pAmt=12;pTime=36;dec=110;sus=112;rel=62;portM=2;port=50;eqF=108;eqG=12;base=12;hpq=20;track=1;squash=47;clip=15;dSnd=18;dTim=48;dFb=30;rMix=26;rSize=80;rDec=60;xDest=aPos;xAmt=60;yDest=pitch;yAmt=16;out=72", "", 72 },
{ "LEADS","Candy Pluck", "aWave=12;aPos=50;wAmtA=40;wDec=62;bWave=10;bPos=30;bSemi=12;mix=50;pAmt=12;pTime=24;dec=84;sus=0;snap=80;rel=76;voice=2;width=90;wOfs=30;fDec=64;eqF=106;eqG=10;squash=40;clip=8;dSnd=30;dTim=48;dFb=44;dBas=60;rMix=26;rSize=70;rDec=54;xDest=aPos;xAmt=60;yDest=dec;yAmt=30;out=124", "", 72 },
{ "LEADS","Slide Whistle", "aWave=0;aPos=10;noise=14;nColor=30;sAmt=8;sRate=50;sDamp=30;portM=2;port=88;l1Dest=fine;l1Wave=0;l1Trig=1;l1Mult=5;l1Spd=52;l1Dpth=30;atk=36;dec=110;sus=118;rel=64;drive=24;drvT=2;squash=31;dSnd=26;dTim=32;dFb=40;rMix=30;rSize=60;xDest=pitch;xAmt=32;yDest=l1Dpth;yAmt=30;out=88", "", 72 },
{ "LEADS","Plastic Organ", "aWave=8;aPos=16;bWave=18;bPos=40;bSemi=19;mix=44;voice=2;atk=10;dec=127;sus=127;rel=50;pAmt=7;pTime=26;body=1;bodyM=34;bodyD=60;flM=40;flR=60;flD=40;flF=10;eqF=98;eqG=8;squash=35;clip=7;rMix=22;rSize=44;rDec=44;xDest=aPos;xAmt=50;yDest=bPos;yAmt=50;out=67", "", 60 },
{ "LEADS","Crystal Bell", "aWave=12;aPos=70;wAmtA=30;wDec=90;aMode=8;aWarp=30;bWave=7;bPos=20;bSemi=12;mix=40;dec=106;sus=0;snap=90;rel=104;voice=2;body=2;bodyM=36;bodyD=90;base=34;eqF=110;eqG=8;dSnd=30;dTim=48;dFb=40;rMix=40;rSize=96;rDec=80;squash=19;xDest=aWarp;xAmt=50;yDest=bPos;yAmt=60;out=103", "", 72 },
{ "LEADS","Overbite", "aWave=16;aPos=12;wAmtA=34;wDec=80;aMode=1;aWarp=10;bWave=14;bPos=60;mix=44;uni=3;uDet=40;pAmt=24;pTime=46;pCurve=60;quant=7;drive=20;drvT=0;dec=110;sus=110;rel=50;portM=2;port=56;eqF=88;eqG=16;squash=56;clip=30;srr=0;xDest=aWarp;xAmt=60;yDest=drive;yAmt=40;lpq=30;width=100;out=51", "", 60 },

// ---------------------------------------------------------------- CHORDS
{ "CHORDS","Cold Pool", "aWave=0;aPos=62;bWave=10;bPos=40;bSemi=12;mix=40;uni=6;uDet=46;uWid=127;phase=0;voice=2;atk=60;dec=127;sus=127;rel=100;width=70;lpq=26;wOfs=40;fAtk=106;fDec=112;base=24;flM=36;flR=20;flD=50;flF=20;rMix=72;rSize=112;rDec=92;dSnd=26;dTim=48;dFb=54;squash=31;clip=5;xDest=width;xAmt=40;yDest=bPos;yAmt=60;out=64", "", 60 },
{ "CHORDS","Two Thousand Violins", "aWave=0;aPos=70;aMode=3;aWarp=30;bWave=18;bPos=70;bSemi=12;bFine=5;mix=44;uni=6;uDet=60;uWid=127;phase=0;voice=2;l1Dest=fine;l1Wave=0;l1Trig=0;l1Mult=5;l1Spd=48;l1Dpth=8;atk=80;dec=127;sus=127;rel=92;base=30;eqF=104;eqG=10;rMix=64;rSize=104;rDec=84;squash=43;clip=7;xDest=uDet;xAmt=40;yDest=aWarp;yAmt=50;out=65", "", 62 },
{ "CHORDS","Gloss Stab", "aWave=10;aPos=50;bWave=0;bPos=70;mix=60;uni=6;uDet=48;uWid=127;voice=2;pAmt=12;pTime=30;dec=84;sus=0;snap=60;rel=84;hold=60;width=80;wOfs=40;fDec=74;lpq=30;base=34;drive=14;eqF=108;eqG=12;squash=56;clip=17;dSnd=30;dTim=48;dFb=36;dBas=50;rMix=40;rSize=80;rDec=60;xDest=aPos;xAmt=60;yDest=dec;yAmt=30;out=76", "", 60 },

// ---------------------------------------------------------------- SEQUENCES (hold one key)
{ "SEQUENCES","One Voice Kit", "aWave=0;aPos=6;aMode=7;aWarp=10;hold=44;dec=84;sus=0;snap=40;rel=70;drive=26;squash=52;clip=25;track=0;seqM=1;seqR=3;port=50;xDest=pitch;xAmt=24;yDest=drive;yAmt=40;vSens=20;out=74",
  "1,0,120,100,0,1;pAmt=44;pTime=66;pCurve=86;dec=90"
  "|0,0,100,50,0,1"
  "|1,36,100,60,0,1;pAmt=-28;pTime=62;pCurve=12;dec=60;aWarp=0;drive=6"
  "|1,31,100,60,0,2;pAmt=-24;pTime=58;pCurve=12;dec=56;aWarp=0;drive=6"
  "|1,12,120,80,0,1;aWave=8;aPos=80;noise=112;pAmt=20;pTime=36;dec=72;base=44;body=1;bodyM=60;bodyT=12;rMix=36;rSize=24;rDec=40;drive=34"
  "|0,0,100,50,0,1"
  "|1,0,110,90,0,1;aWave=1;aPos=20;wAmtA=44;wDec=74;aMode=0;sAmt=14;sRate=74;sub=50;dec=86"
  "|1,12,100,90,1,1;aWave=1;aPos=60;aMode=0;sAmt=14;sRate=74;sub=50;dec=86"
  "|1,0,120,100,0,1;pAmt=44;pTime=66;pCurve=86;dec=90"
  "|1,34,90,50,0,4;aWave=5;aPos=50;aMode=2;aWarp=40;base=60;hpq=70;dec=60;pAmt=-8;pTime=56"
  "|1,0,110,90,0,1;aWave=13;aPos=30;wAmtA=60;wDec=70;sub=60;pAmt=12;pTime=44;dec=84;drive=36"
  "|0,0,100,50,0,1"
  "|1,12,120,80,0,1;aWave=6;aPos=80;wAmtA=-50;noise=60;pAmt=24;pTime=56;body=3;bodyM=76;bodyD=60;base=36;dec=78;rMix=40;rSize=14;rDec=56"
  "|1,29,100,60,0,1;pAmt=-30;pTime=64;pCurve=12;dec=60;aWarp=0;drive=6"
  "|1,24,110,80,0,1;aWave=17;aPos=20;wAmtA=60;wDec=76;aMode=0;pAmt=-6;pTime=60;dec=82;base=30"
  "|1,0,110,60,0,6;aWave=15;aPos=60;pAmt=24;pTime=40;dec=50;srr=40", 31 },
{ "SEQUENCES","Squish Walk", "aWave=1;aPos=24;wAmtA=40;wDec=70;pAmt=14;pTime=44;sAmt=10;sRate=78;sDamp=56;sub=64;width=60;wOfs=44;fDec=70;lpq=64;dec=88;sus=50;rel=46;drive=24;squash=46;clip=20;portM=1;port=56;seqM=1;seqR=3;seqS=30;xDest=aPos;xAmt=50;yDest=sAmt;yAmt=40;out=101",
  "1,0,120,70,0,1|0,0,100,50,0,1|1,0,90,40,0,1;aPos=70|1,12,110,60,0,1;sAmt=30|0,0,100,50,0,1|1,0,110,90,0,1|1,3,100,90,1,1;aPos=90|1,7,100,60,1,1;aPos=110|1,0,120,70,0,1|0,0,100,50,0,1|1,10,100,40,0,2;wOfs=60|1,12,100,40,0,1|0,0,100,50,0,1|1,-5,120,90,0,1;pAmt=30;pTime=60|1,-2,100,90,1,1;aPos=60|1,12,110,50,1,3;aPos=100;sAmt=-20", 33 },
{ "SEQUENCES","Shatter Drill", "aWave=6;aPos=60;wAmtA=-40;wDec=70;bWave=15;bPos=40;mix=40;noise=40;nColor=20;pAmt=20;pTime=50;dec=70;sus=0;snap=80;body=3;bodyM=70;bodyD=56;base=34;drive=30;drvT=1;rMix=38;rSize=12;rDec=50;squash=52;clip=25;seqM=1;seqR=3;xDest=bodyT;xAmt=50;yDest=rSize;yAmt=50;out=79",
  "1,-12,127,90,0,1;aWave=0;aPos=4;noise=0;mix=0;pAmt=46;pTime=66;pCurve=86;bodyM=0;base=0;dec=90;rMix=0|0,0,100,50,0,1|1,0,100,50,0,4|1,7,90,50,0,2;bodyT=12|1,0,120,60,0,1;body=2;bodyD=90;aWave=7;aPos=50|0,0,100,50,0,1|1,12,100,50,0,8;bodyT=-12;dec=50|1,5,100,60,0,1|1,-12,127,90,0,1;aWave=0;aPos=4;noise=0;mix=0;pAmt=46;pTime=66;pCurve=86;bodyM=0;base=0;dec=90;rMix=0|1,0,90,50,0,3;bodyT=24|1,0,100,50,0,1;flM=90;flF=56|0,0,100,50,0,1|1,3,120,80,0,1;body=1;noise=100;bodyD=70|1,19,90,50,0,6;dec=48;bodyT=7|1,0,100,50,0,1;srr=80|1,12,110,50,0,8;pAmt=-30;dec=52", 43 },
{ "SEQUENCES","Bubblegum Riff", "aWave=10;aPos=40;bWave=12;bPos=40;bSemi=12;mix=40;uni=4;uDet=40;uWid=100;pAmt=12;pTime=34;dec=78;sus=20;rel=60;base=36;eqF=106;eqG=12;squash=50;clip=13;dSnd=26;dTim=48;dFb=34;dBas=56;rMix=22;rSize=60;rDec=50;portM=1;port=46;seqM=1;seqR=3;xDest=aPos;xAmt=60;yDest=pitch;yAmt=16;out=101",
  "1,0,120,60,0,1|1,12,90,40,0,1;aPos=80|0,0,100,50,0,1|1,7,110,50,0,1|1,10,100,90,0,1|1,12,100,60,1,1;aPos=90|0,0,100,50,0,1|1,3,110,50,0,2|1,5,120,60,0,1|0,0,100,50,0,1|1,7,100,40,0,1;aWave=17;aPos=60;uni=0;aMode=2;aWarp=20|1,15,110,90,0,1;pAmt=-24;pTime=60|1,12,100,80,1,1|0,0,100,50,0,1|1,24,100,40,0,4;dec=56;aPos=110|1,19,110,60,0,1;sAmt=40;sRate=88", 60 },
{ "SEQUENCES","Stretch Composition", "aWave=3;aPos=30;aMode=3;aWarp=20;sub=30;dec=100;sus=90;rel=60;drive=26;width=100;squash=50;clip=20;portM=2;port=66;seqM=1;seqR=1;voice=1;l1Dest=aPos;l1Wave=1;l1Trig=1;l1Mult=3;l1Spd=48;l1Dpth=20;xDest=aPos;xAmt=60;yDest=aWarp;yAmt=60;out=79",
  "1,0,120,100,0,1;sAmt=30;sRate=60|1,24,110,100,1,1;aPos=90;port=80|1,-5,120,100,1,1;aWave=13;aPos=50;port=74|1,36,100,60,0,1;aWave=5;aPos=70;sub=0;l1Dpth=50;l1Mult=5|1,0,120,100,0,1;pAmt=44;pTime=70;aWave=0;aPos=6;aMode=7|1,12,110,100,1,1;aWave=4;aPos=80;aMode=2;aWarp=20|1,7,110,100,1,1;aWave=4;aPos=10;port=80|1,31,110,100,1,1;aWave=17;aPos=40;port=90;sub=0;l1Dpth=40", 33 },
};
static const int kNumPresets = (int)(sizeof kPresets / sizeof kPresets[0]);
} // namespace elasto
