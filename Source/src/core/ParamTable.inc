/**
 * @file ParamTable.inc
 * @brief The single definition of every parameter. Included several times with different P() macros.
 *
 * P(id, label, hostName, kind, min, max, default, unit, choices, flags, help)
 *
 *  - `id` is the key used in preset files and becomes the enum value p_<id>. Never rename one.
 *  - Never reorder or remove rows and never change `kModulate`: the position is the host's automation index, and the
 *    n-th modulatable row is modulation target n. Both are stored in users' projects. Append new rows at the end.
 *  - `help` is the tooltip and is required (checked by tests/test_core.cpp).
 */
// clang-format off

// ---- Oscillators
P(aWave, "Table", "A Table", Choice, 0, 21, 0, Number, kTableNames, kLock,
  "The set of waves oscillator A plays. Each table holds 32 related waves; Position moves through them.")
P(aPos, "Position", "A Position", Unipolar, 0, 127, 0, Number, nullptr, kModulate | kLock,
  "Which wave of table A you hear. Sweep it with the wave envelope, an LFO or the pad to make the tone morph.")
P(aMode, "Warp", "A Warp Mode", Choice, 0, 9, 0, Number, kWarpNames, kLock,
  "How oscillator A bends its wave. FM and Ring use oscillator B as the source, even when B is silent.")
P(aWarp, "Amount", "A Warp", Unipolar, 0, 127, 0, Number, nullptr, kModulate | kLock,
  "How strongly the chosen warp bends oscillator A. Does nothing while Warp is Off.")
P(aBits, "Bits", "A Bit Reduction", Unipolar, 0, 127, 0, Bits, nullptr, kModulate | kLock,
  "Lowers the bit depth of oscillator A for gritty, stepped digital noise.")
P(bWave, "Table", "B Table", Choice, 0, 21, 0, Number, kTableNames, kLock,
  "The set of waves oscillator B plays. Turn up Mix to hear it.")
P(bPos, "Position", "B Position", Unipolar, 0, 127, 0, Number, nullptr, kModulate | kLock,
  "Which wave of table B you hear.")
P(bMode, "Warp", "B Warp Mode", Choice, 0, 9, 0, Number, kWarpNames, kLock,
  "How oscillator B bends its wave. FM and Ring use oscillator A as the source.")
P(bWarp, "Amount", "B Warp", Unipolar, 0, 127, 0, Number, nullptr, kModulate | kLock,
  "How strongly the chosen warp bends oscillator B. Does nothing while Warp is Off.")
P(bBits, "Bits", "B Bit Reduction", Unipolar, 0, 127, 0, Bits, nullptr, kModulate | kLock,
  "Lowers the bit depth of oscillator B.")
P(bSemi, "Semitones", "B Semitones", Bipolar, -36, 36, 0, Semitones, nullptr, kModulate | kLock,
  "Tunes oscillator B against A in semitones. 12 is one octave up, 7 is a fifth.")
P(bFine, "Fine", "B Fine", Bipolar, -64, 64, 0, Cents, nullptr, kModulate | kLock,
  "Detunes oscillator B by up to a semitone. Small amounts add slow beating.")
P(mix, "Mix", "Oscillator Mix", Unipolar, 0, 127, 0, Percent, nullptr, kModulate | kLock,
  "Crossfades from oscillator A (left) to oscillator B (right).")
P(sub, "Sub", "Sub Level", Unipolar, 0, 127, 0, Percent, nullptr, kModulate | kLock,
  "Adds a sine below the note. It skips the filter, so the low end stays solid while the filter moves.")
P(subOct, "Sub octave", "Sub Octave", Choice, 0, 1, 0, Number, kSubNames, kLock,
  "How far below the note the sub sits.")
P(noise, "Noise", "Noise Level", Unipolar, 0, 127, 0, Percent, nullptr, kModulate | kLock,
  "Adds noise before the filter. Good for claps, breath, fizz and metal hits.")
P(nColor, "Color", "Noise Color", Bipolar, -64, 64, 0, Number, nullptr, kModulate | kLock,
  "Tilts the noise: left is dark and rumbling, right is thin and hissy.")
P(uni, "Unison", "Unison Voices", Choice, 0, 6, 0, Number, kUnisonNames, kLock,
  "Stacks up to 7 detuned copies of both oscillators. More voices sound wider and use more CPU.")
P(uDet, "Detune", "Unison Detune", Unipolar, 0, 127, 30, Number, nullptr, kModulate | kLock,
  "How far apart the unison voices are tuned.")
P(uWid, "Width", "Unison Width", Unipolar, 0, 127, 90, Percent, nullptr, kModulate | kLock,
  "Spreads the unison voices and the noise across left and right.")
P(phase, "Phase", "Phase Mode", Choice, 0, 1, 1, Number, kPhaseNames, kLock,
  "Reset starts every note at the same point, for consistent punch. Free lets each note start differently.")
P(digi, "Core", "Oscillator Core", Choice, 0, 1, 0, Number, kCoreNames, kLock,
  "Clean is smooth at any pitch. Digi reads the wave in 512 coarse 12-bit steps and aliases on purpose.")
P(wAtk, "Attack", "Wave Env Attack", Unipolar, 0, 127, 0, Time, nullptr, kModulate | kLock,
  "How long the wave envelope takes to rise.")
P(wDec, "Decay", "Wave Env Decay", Unipolar, 0, 127, 64, Time, nullptr, kModulate | kLock,
  "How long the wave envelope takes to fall back.")
P(wAmtA, "To A", "Wave Env To A", Bipolar, -64, 64, 0, Number, nullptr, kModulate | kLock,
  "How far the wave envelope pushes table A's position, forwards or backwards.")
P(wAmtB, "To B", "Wave Env To B", Bipolar, -64, 64, 0, Number, nullptr, kModulate | kLock,
  "How far the wave envelope pushes table B's position, forwards or backwards.")

// ---- Pitch
P(pitch, "Pitch", "Pitch", Bipolar, -48, 48, 0, Semitones, nullptr, kModulate | kLock,
  "Transposes everything. As an LFO target it covers the full range, up to four octaves each way.")
P(fine, "Fine", "Fine Tune", Bipolar, -64, 64, 0, Cents, nullptr, kModulate | kLock,
  "Fine tuning in cents. Aim an LFO here for vibrato.")
P(pAmt, "Sweep", "Pitch Sweep", Bipolar, -64, 64, 0, SweepSemis, nullptr, kModulate | kLock,
  "Starts each note this far from its pitch, then slides back. Up for kicks and zaps, down for bubbles.")
P(pTime, "Time", "Pitch Time", Unipolar, 0, 127, 56, Time, nullptr, kModulate | kLock,
  "How long the pitch sweep takes.")
P(pCurve, "Curve", "Pitch Curve", Unipolar, 0, 127, 64, Number, nullptr, kModulate | kLock,
  "Shape of the sweep: left is even, right drops fast and then settles.")
P(sAmt, "Spring", "Spring Amount", Bipolar, -64, 64, 0, SpringSemis, nullptr, kModulate | kLock,
  "Bounces the pitch around the note like a stretched rubber band.")
P(sRate, "Tension", "Spring Rate", Unipolar, 0, 127, 50, SpringHz, nullptr, kModulate | kLock,
  "How fast the spring wobbles. High values turn into a buzz or growl.")
P(sDamp, "Damping", "Spring Damping", Unipolar, 0, 127, 64, Number, nullptr, kModulate | kLock,
  "How quickly the spring settles down.")
P(quant, "Quantize", "Pitch Quantize", Choice, 0, 8, 0, Number, kQuantizeNames, kLock,
  "Snaps sweeps, springs and LFO pitch movement to steps or a scale, turning slides into runs.")
P(port, "Glide time", "Portamento", Unipolar, 0, 127, 40, Time, nullptr, kModulate | kLock,
  "How long it takes to slide from one note to the next. Needs Glide switched on.")
P(portM, "Glide", "Portamento Mode", Choice, 0, 2, 0, Number, kGlideNames, kLock,
  "Off, only between overlapping notes (Legato), or on every note (Always).")
P(voice, "Voices", "Voice Mode", Choice, 0, 2, 0, Number, kVoiceNames, kFixed,
  "Mono restarts on each note. Legato keeps going while notes overlap. Poly plays up to 8 notes.")
P(bend, "Bend range", "Bend Range", Integer, 0, 48, 12, Number, nullptr, kFixed,
  "How many semitones the pitch wheel covers.")

// ---- Volume
P(atk, "Attack", "Amp Attack", Unipolar, 0, 127, 0, Time, nullptr, kModulate | kLock,
  "How long the sound takes to reach full level. Zero gives a click-tight start.")
P(hold, "Hold", "Amp Hold", Unipolar, 0, 127, 20, Time, nullptr, kModulate | kLock,
  "How long the sound stays at full level before it decays. All the way right holds until you let go.")
P(dec, "Decay", "Amp Decay", Unipolar, 0, 127, 80, Time, nullptr, kModulate | kLock,
  "How long the sound takes to fall to the sustain level.")
P(sus, "Sustain", "Amp Sustain", Unipolar, 0, 127, 90, Percent, nullptr, kModulate | kLock,
  "The level that remains while you hold a key. Zero makes a one-shot hit.")
P(rel, "Release", "Amp Release", Unipolar, 0, 127, 45, Time, nullptr, kModulate | kLock,
  "How long the sound rings after you let go.")
P(snap, "Snap", "Amp Curve", Unipolar, 0, 127, 60, Number, nullptr, kModulate | kLock,
  "Shape of decay and release: left is a straight fade, right is a sharp pluck.")
P(vol, "Volume", "Volume", Unipolar, 0, 127, 100, VolumeDb, nullptr, kModulate | kLock,
  "Level of the voice, before the effects. More level also drives Squash and Clip harder.")
P(pan, "Pan", "Pan", Bipolar, -64, 64, 0, Number, nullptr, kModulate | kLock,
  "Places the voice left or right.")

// ---- Filter
P(base, "Base", "Filter Base", Unipolar, 0, 127, 0, Cutoff, nullptr, kModulate | kLock,
  "Removes everything below this frequency (high-pass).")
P(width, "Width", "Filter Width", Unipolar, 0, 127, 127, Number, nullptr, kModulate | kLock,
  "Distance from Base up to the point where highs are cut (low-pass). All the way right is fully open.")
P(hpq, "Base peak", "Highpass Q", Unipolar, 0, 127, 0, Number, nullptr, kModulate | kLock,
  "Resonance at the Base cutoff. High values whistle at that frequency.")
P(lpq, "Width peak", "Lowpass Q", Unipolar, 0, 127, 0, Number, nullptr, kModulate | kLock,
  "Resonance at the upper cutoff. High values squelch and sing.")
P(fAtk, "Attack", "Filter Attack", Unipolar, 0, 127, 0, Time, nullptr, kModulate | kLock,
  "How long the filter envelope takes to rise.")
P(fDec, "Decay", "Filter Decay", Unipolar, 0, 127, 60, Time, nullptr, kModulate | kLock,
  "How long the filter envelope takes to fall back.")
P(bOfs, "Base env", "Filter Base Env", Bipolar, -64, 64, 0, Number, nullptr, kModulate | kLock,
  "How far the filter envelope moves Base, up or down.")
P(wOfs, "Width env", "Filter Width Env", Bipolar, -64, 64, 0, Number, nullptr, kModulate | kLock,
  "How far the filter envelope opens or closes Width.")
P(track, "Key track", "Filter Tracking", Choice, 0, 3, 0, Number, kTrackNames, kLock,
  "Makes the high-pass, the low-pass or both follow the note, so every key keeps the same tone.")
P(slope, "Slope", "Filter Slope", Choice, 0, 1, 1, Number, kSlopeNames, kLock,
  "How steeply the filters cut. 24 dB is stronger and darker.")

// ---- Effects
P(drive, "Drive", "Distortion", Bipolar, -64, 64, 0, DriveDb, nullptr, kModulate | kLock,
  "Right of centre overdrives the voice. Left of centre gives cleaner headroom.")
P(drvT, "Drive type", "Distortion Type", Choice, 0, 3, 0, Number, kDriveNames, kLock,
  "Soft is warm, Hard is buzzy, Fold wraps peaks back for metallic tones, Rect adds an uneven octave edge.")
P(srr, "Downsample", "Sample Rate Red.", Unipolar, 0, 127, 0, SampleRate, nullptr, kModulate | kLock,
  "Lowers the sample rate for crunchy, ringing digital tones.")
P(body, "Material", "Body Material", Choice, 0, 4, 0, Number, kMaterialNames, kLock,
  "The object the sound rings through. Each one has its own set of tuned resonances.")
P(bodyM, "Mix", "Body Mix", Unipolar, 0, 127, 0, Percent, nullptr, kModulate | kLock,
  "Blend between the dry sound and the ringing material.")
P(bodyD, "Ring", "Body Ring", Unipolar, 0, 127, 60, Number, nullptr, kModulate | kLock,
  "How long the material keeps ringing.")
P(bodyT, "Tune", "Body Tune", Bipolar, -36, 36, 0, Semitones, nullptr, kModulate | kLock,
  "Tunes the material against the note you play.")
P(eqF, "Frequency", "EQ Frequency", Unipolar, 0, 127, 64, Cutoff, nullptr, kModulate | kLock,
  "The centre frequency the EQ boosts or cuts.")
P(eqG, "Gain", "EQ Gain", Bipolar, -64, 64, 0, EqGain, nullptr, kModulate | kLock,
  "How much the EQ boosts or cuts.")
P(flM, "Mix", "Flanger Mix", Unipolar, 0, 127, 0, Percent, nullptr, kModulate | kLock,
  "Level of the flanger.")
P(flR, "Rate", "Flanger Rate", Unipolar, 0, 127, 40, FlangerHz, nullptr, kModulate | kLock,
  "How fast the flanger sweeps.")
P(flD, "Depth", "Flanger Depth", Unipolar, 0, 127, 64, Number, nullptr, kModulate | kLock,
  "How wide the flanger sweeps.")
P(flF, "Feedback", "Flanger Feedback", Bipolar, -64, 64, 20, Number, nullptr, kModulate | kLock,
  "Sharpens the flanger. Negative values sound hollow.")
P(dSnd, "Send", "Delay Send", Bipolar, -64, 64, 0, Number, nullptr, kModulate | kLock,
  "Left sends a stereo echo, right a ping-pong echo. Centre is off.")
P(dTim, "Time", "Delay Time", Unipolar, 0, 127, 48, Beats, nullptr, kModulate | kLock,
  "Echo time in 64ths of a beat. 48 is a dotted eighth. Very short times ring like a tube.")
P(dFb, "Feedback", "Delay Feedback", Unipolar, 0, 127, 30, Number, nullptr, kModulate | kLock,
  "How many echoes you get. Above 64 they build up into saturation.")
P(dBas, "Base", "Delay Base", Unipolar, 0, 127, 20, Cutoff, nullptr, kModulate | kLock,
  "Removes lows from the echoes.")
P(dWid, "Width", "Delay Width", Unipolar, 0, 127, 110, Number, nullptr, kModulate | kLock,
  "Distance from the echo's Base up to where its highs are cut.")
P(rMix, "Mix", "Reverb Mix", Unipolar, 0, 127, 0, Percent, nullptr, kModulate | kLock,
  "Level of the reverb.")
P(rSize, "Size", "Reverb Size", Unipolar, 0, 127, 60, Number, nullptr, kModulate | kLock,
  "Size of the space. Small values turn into a metallic ring.")
P(rDec, "Decay", "Reverb Decay", Unipolar, 0, 127, 60, Number, nullptr, kModulate | kLock,
  "How long the reverb takes to fade.")
P(squash, "Squash", "Squash", Unipolar, 0, 127, 0, Percent, nullptr, kModulate | kLock,
  "Three-band compressor. Lifts quiet detail and holds down peaks for a dense, glued sound.")
P(clip, "Clip", "Clipper Drive", Unipolar, 0, 127, 0, ClipDb, nullptr, kModulate | kLock,
  "Pushes the final output into a clipper for loudness and edge.")
P(out, "Output", "Output Level", Unipolar, 0, 127, 100, VolumeDb, nullptr, kFixed,
  "Final level. 100 is unity. It isn't changed by presets' step locks or Mutate.")

// ---- LFOs
P(l1Dest, "Target", "LFO1 Dest", Integer, 0, 96, 0, Number, nullptr, kLock,
  "The control this LFO moves. LFO 1 can also move the settings of LFOs 2 and 3.")
P(l1Trig, "Trigger", "LFO1 Trig", Choice, 0, 4, 1, Number, kLfoTriggerNames, kLock,
  "Free keeps running. Trig restarts per note. Hold freezes a value per note. One and Half stop after a cycle or half.")
P(l1Wave, "Shape", "LFO1 Wave", Choice, 0, 11, 1, Number, kLfoShapeNames, kLock,
  "Shape of the movement. Exp and Ramp only go one way, so with One they work as an extra envelope.")
P(l1Mult, "Multiplier", "LFO1 Mult", Choice, 0, 8, 3, Number, kLfoMultNames, kLock,
  "Multiplies the LFO speed. The highest settings reach audio rate.")
P(l1Spd, "Speed", "LFO1 Speed", Unipolar, 0, 127, 32, Number, nullptr, kModulate | kLock,
  "LFO speed, synced to the tempo. At 1x, 128 would be one cycle per bar.")
P(l1Intl, "Interlace", "LFO1 Interlace", Unipolar, 0, 127, 0, Number, nullptr, kModulate | kLock,
  "Chops the LFO on and off, for stutters and arpeggio-like jumps.")
P(l1Dpth, "Depth", "LFO1 Depth", Bipolar, -64, 64, 0, Number, nullptr, kModulate | kLock,
  "How far the LFO moves its target, and in which direction.")
P(l2Dest, "Target", "LFO2 Dest", Integer, 0, 96, 0, Number, nullptr, kLock,
  "The control this LFO moves. LFO 1 can also move the settings of LFOs 2 and 3.")
P(l2Trig, "Trigger", "LFO2 Trig", Choice, 0, 4, 1, Number, kLfoTriggerNames, kLock,
  "Free keeps running. Trig restarts per note. Hold freezes a value per note. One and Half stop after a cycle or half.")
P(l2Wave, "Shape", "LFO2 Wave", Choice, 0, 11, 1, Number, kLfoShapeNames, kLock,
  "Shape of the movement. Exp and Ramp only go one way, so with One they work as an extra envelope.")
P(l2Mult, "Multiplier", "LFO2 Mult", Choice, 0, 8, 3, Number, kLfoMultNames, kLock,
  "Multiplies the LFO speed. The highest settings reach audio rate.")
P(l2Spd, "Speed", "LFO2 Speed", Unipolar, 0, 127, 32, Number, nullptr, kModulate | kLock,
  "LFO speed, synced to the tempo. At 1x, 128 would be one cycle per bar.")
P(l2Intl, "Interlace", "LFO2 Interlace", Unipolar, 0, 127, 0, Number, nullptr, kModulate | kLock,
  "Chops the LFO on and off, for stutters and arpeggio-like jumps.")
P(l2Dpth, "Depth", "LFO2 Depth", Bipolar, -64, 64, 0, Number, nullptr, kModulate | kLock,
  "How far the LFO moves its target, and in which direction.")
P(l3Dest, "Target", "LFO3 Dest", Integer, 0, 96, 0, Number, nullptr, kLock,
  "The control this LFO moves. LFO 1 can also move the settings of LFOs 2 and 3.")
P(l3Trig, "Trigger", "LFO3 Trig", Choice, 0, 4, 1, Number, kLfoTriggerNames, kLock,
  "Free keeps running. Trig restarts per note. Hold freezes a value per note. One and Half stop after a cycle or half.")
P(l3Wave, "Shape", "LFO3 Wave", Choice, 0, 11, 1, Number, kLfoShapeNames, kLock,
  "Shape of the movement. Exp and Ramp only go one way, so with One they work as an extra envelope.")
P(l3Mult, "Multiplier", "LFO3 Mult", Choice, 0, 8, 3, Number, kLfoMultNames, kLock,
  "Multiplies the LFO speed. The highest settings reach audio rate.")
P(l3Spd, "Speed", "LFO3 Speed", Unipolar, 0, 127, 32, Number, nullptr, kModulate | kLock,
  "LFO speed, synced to the tempo. At 1x, 128 would be one cycle per bar.")
P(l3Intl, "Interlace", "LFO3 Interlace", Unipolar, 0, 127, 0, Number, nullptr, kModulate | kLock,
  "Chops the LFO on and off, for stutters and arpeggio-like jumps.")
P(l3Dpth, "Depth", "LFO3 Depth", Bipolar, -64, 64, 0, Number, nullptr, kModulate | kLock,
  "How far the LFO moves its target, and in which direction.")

// ---- Performance
P(vDest, "Velocity to", "Velocity Dest", Integer, 0, 96, 0, Number, nullptr, kFixed,
  "A control that follows how hard you play.")
P(vAmt, "Amount", "Velocity Amount", Bipolar, -64, 64, 0, Number, nullptr, kFixed,
  "How far playing harder moves the velocity target.")
P(vSens, "Velocity", "Velocity To Volume", Unipolar, 0, 127, 50, Percent, nullptr, kFixed,
  "How much playing softly lowers the volume. Zero plays every note at full level.")
P(xDest, "X target", "Pad X Dest", Integer, 0, 96, 0, Number, nullptr, kFixed,
  "A control moved by dragging the pad left and right.")
P(xAmt, "X amount", "Pad X Amount", Bipolar, -64, 64, 32, Number, nullptr, kFixed,
  "How far the pad moves the X target.")
P(yDest, "Y target", "Pad Y Dest", Integer, 0, 96, 0, Number, nullptr, kFixed,
  "A control moved by dragging the pad up and down, and by the mod wheel.")
P(yAmt, "Y amount", "Pad Y Amount", Bipolar, -64, 64, 32, Number, nullptr, kFixed,
  "How far the pad and mod wheel move the Y target.")
P(padX, "Pad X", "Pad X", Bipolar, -64, 64, 0, Number, nullptr, kGlobal,
  "Horizontal pad position. It springs back to the centre.")
P(padY, "Pad Y", "Pad Y", Bipolar, -64, 64, 0, Number, nullptr, kGlobal,
  "Vertical pad position. It springs back to the centre.")

// ---- Sequencer
P(seqM, "Sequencer", "Sequencer Mode", Choice, 0, 2, 0, Number, kSequencerNames, kGlobal,
  "Off plays normally. Key runs the steps while you hold a key. Host follows the song position. Without steps, keys always play normally.")
P(seqR, "Rate", "Sequencer Rate", Choice, 0, 5, 3, Number, kRateNames, kFixed,
  "Length of one step, relative to the tempo. Each sequence has its own rate.")
P(seqL, "Length", "Sequencer Length", Integer, 1, 64, 16, Number, nullptr, kFixed,
  "The last step that plays, up to 64. Each sequence has its own length.")
P(seqS, "Swing", "Sequencer Swing", Unipolar, 0, 127, 0, Percent, nullptr, kFixed,
  "Delays every second step for a shuffled feel.")
P(tempo, "Tempo", "Fallback Tempo", Integer, 60, 200, 130, Number, nullptr, kGlobal,
  "Speed used when there is no host tempo, for example in the standalone app.")

// ---- Sequences (1.2)
P(latch, "Latch", "Sequencer Latch", Choice, 0, 1, 0, Number, kOffOnNames, kGlobal,
  "Keeps the sequence running after you let go of the key. In Host mode it also starts by itself with the song.")
P(root, "Root", "Sequencer Root", Integer, 0, 127, 48, Note, nullptr, kGlobal,
  "The key a latched sequence plays from when you have not pressed one.")
P(launch, "Launch", "Sequence Launch", Choice, 0, 4, 4, Number, kLaunchNames, kGlobal,
  "When a sequence you click takes over from the one that is playing.")

// ---- Song (1.3)
P(song, "Arrangement", "Play Arrangement", Choice, 0, 1, 0, Number, kOffOnNames, kGlobal,
  "Plays the blocks of the arranger one after the other. Turn it off to play sequences by hand.")
P(seqN, "Sequence", "Sequence", Integer, 1, 16, 1, Number, nullptr, kGlobal,
  "The sequence that plays. Automate it to choose sequences from your song. The arrangement has priority over it.")
P(keys, "Launch keys", "Launch Keys", Choice, 0, 1, 0, Number, kOffOnNames, kGlobal,
  "Lets the 16 lowest keys, C-2 to D#-1, play sequences 1 to 16 instead of notes.")

// ---- Master
P(eqOn, "EQ", "Master EQ", Choice, 0, 1, 0, Number, kOffOnNames, kGlobal,
  "Turns the three-band equalizer of the master chain on or off.")
P(mLowG, "Low", "Master Low Gain", Bipolar, -64, 64, 0, MasterEqDb, nullptr, kGlobal,
  "Raises or lowers everything below the low frequency.")
P(mLowF, "Low freq", "Master Low Freq", Unipolar, 0, 127, 29.6f, Cutoff, nullptr, kGlobal,
  "Where the low band ends.")
P(mMidG, "Mid", "Master Mid Gain", Bipolar, -64, 64, 0, MasterEqDb, nullptr, kGlobal,
  "Raises or lowers the area around the mid frequency.")
P(mMidF, "Mid freq", "Master Mid Freq", Unipolar, 0, 127, 71.9f, Cutoff, nullptr, kGlobal,
  "The center of the mid band.")
P(mHighG, "High", "Master High Gain", Bipolar, -64, 64, 0, MasterEqDb, nullptr, kGlobal,
  "Raises or lowers everything above the high frequency.")
P(mHighF, "High freq", "Master High Freq", Unipolar, 0, 127, 110.1f, Cutoff, nullptr, kGlobal,
  "Where the high band begins.")
P(cmpOn, "Compressor", "Master Compressor", Choice, 0, 1, 0, Number, kOffOnNames, kGlobal,
  "Turns the compressor of the master chain on or off.")
P(mThr, "Threshold", "Master Comp Threshold", Unipolar, 0, 127, 89, ThresholdDb, nullptr, kGlobal,
  "The level above which the compressor turns the sound down.")
P(mRat, "Ratio", "Master Comp Ratio", Unipolar, 0, 127, 89, Ratio, nullptr, kGlobal,
  "How firmly the compressor holds down what is above the threshold.")
P(mAtk, "Attack", "Master Comp Attack", Unipolar, 0, 127, 78, AttackTime, nullptr, kGlobal,
  "How fast the compressor reacts. Slower settings let the start of each hit through.")
P(mRel, "Release", "Master Comp Release", Unipolar, 0, 127, 69, ReleaseTime, nullptr, kGlobal,
  "How fast the compressor lets go. Short settings pump.")
P(mMake, "Gain", "Master Comp Gain", Unipolar, 0, 127, 0, GainDb, nullptr, kGlobal,
  "Makes up for the volume the compressor takes away.")
P(mMix, "Mix", "Master Comp Mix", Unipolar, 0, 127, 127, Percent, nullptr, kGlobal,
  "Blends the untouched sound back in, for parallel compression.")
P(limOn, "Limiter", "Master Limiter", Choice, 0, 1, 0, Number, kOffOnNames, kGlobal,
  "Turns the limiter at the end of the master chain on or off. It adds no delay.")
P(mGain, "Gain", "Master Limiter Gain", Unipolar, 0, 127, 0, GainDb, nullptr, kGlobal,
  "Pushes the sound against the ceiling. The higher, the louder and denser it gets.")
P(mCeil, "Ceiling", "Master Limiter Ceiling", Unipolar, 0, 127, 123.8f, CeilingDb, nullptr, kGlobal,
  "The highest level that leaves the limiter.")
P(mLRel, "Release", "Master Limiter Release", Unipolar, 0, 127, 63.5f, ReleaseTime, nullptr, kGlobal,
  "How fast the limiter lets go after a peak. Short settings are louder but can distort.")

// ---- Step sections (1.4)
P(sec2, "Section 2", "Section 2", Choice, 0, 1, 1, Number, kOffOnNames, kFixed,
  "Plays steps 17 to 32, as far as Length reaches. Turned off, they are skipped but kept.")
P(sec3, "Section 3", "Section 3", Choice, 0, 1, 1, Number, kOffOnNames, kFixed,
  "Plays steps 33 to 48, as far as Length reaches. Turned off, they are skipped but kept.")
P(sec4, "Section 4", "Section 4", Choice, 0, 1, 1, Number, kOffOnNames, kFixed,
  "Plays steps 49 to 64, as far as Length reaches. Turned off, they are skipped but kept.")

// ---- Effect slots (1.4). What a knob does depends on the loaded effect, see Rack.cpp.
// Only the first five of each slot can be modulated: target numbers end at 96, and changing that would move the
// automation of every "Dest" parameter in existing projects.
P(s1k1, "Knob 1", "Slot 1 Knob 1", Unipolar, 0, 127, 0, Number, nullptr, kModulate | kLock,
  "Knob 1 of the effect in slot 1.")
P(s1k2, "Knob 2", "Slot 1 Knob 2", Unipolar, 0, 127, 0, Number, nullptr, kModulate | kLock,
  "Knob 2 of the effect in slot 1.")
P(s1k3, "Knob 3", "Slot 1 Knob 3", Unipolar, 0, 127, 0, Number, nullptr, kModulate | kLock,
  "Knob 3 of the effect in slot 1.")
P(s1k4, "Knob 4", "Slot 1 Knob 4", Unipolar, 0, 127, 0, Number, nullptr, kModulate | kLock,
  "Knob 4 of the effect in slot 1.")
P(s1k5, "Knob 5", "Slot 1 Knob 5", Unipolar, 0, 127, 0, Number, nullptr, kModulate | kLock,
  "Knob 5 of the effect in slot 1.")
P(s1k6, "Knob 6", "Slot 1 Knob 6", Unipolar, 0, 127, 0, Number, nullptr, kLock,
  "Knob 6 of the effect in slot 1.")
P(s1k7, "Knob 7", "Slot 1 Knob 7", Unipolar, 0, 127, 0, Number, nullptr, kLock,
  "Knob 7 of the effect in slot 1.")
P(s1k8, "Knob 8", "Slot 1 Knob 8", Unipolar, 0, 127, 0, Number, nullptr, kLock,
  "Knob 8 of the effect in slot 1.")
P(s2k1, "Knob 1", "Slot 2 Knob 1", Unipolar, 0, 127, 0, Number, nullptr, kModulate | kLock,
  "Knob 1 of the effect in slot 2.")
P(s2k2, "Knob 2", "Slot 2 Knob 2", Unipolar, 0, 127, 0, Number, nullptr, kModulate | kLock,
  "Knob 2 of the effect in slot 2.")
P(s2k3, "Knob 3", "Slot 2 Knob 3", Unipolar, 0, 127, 0, Number, nullptr, kModulate | kLock,
  "Knob 3 of the effect in slot 2.")
P(s2k4, "Knob 4", "Slot 2 Knob 4", Unipolar, 0, 127, 0, Number, nullptr, kModulate | kLock,
  "Knob 4 of the effect in slot 2.")
P(s2k5, "Knob 5", "Slot 2 Knob 5", Unipolar, 0, 127, 0, Number, nullptr, kModulate | kLock,
  "Knob 5 of the effect in slot 2.")
P(s2k6, "Knob 6", "Slot 2 Knob 6", Unipolar, 0, 127, 0, Number, nullptr, kLock,
  "Knob 6 of the effect in slot 2.")
P(s2k7, "Knob 7", "Slot 2 Knob 7", Unipolar, 0, 127, 0, Number, nullptr, kLock,
  "Knob 7 of the effect in slot 2.")
P(s2k8, "Knob 8", "Slot 2 Knob 8", Unipolar, 0, 127, 0, Number, nullptr, kLock,
  "Knob 8 of the effect in slot 2.")
P(s3k1, "Knob 1", "Slot 3 Knob 1", Unipolar, 0, 127, 0, Number, nullptr, kModulate | kLock,
  "Knob 1 of the effect in slot 3.")
P(s3k2, "Knob 2", "Slot 3 Knob 2", Unipolar, 0, 127, 0, Number, nullptr, kModulate | kLock,
  "Knob 2 of the effect in slot 3.")
P(s3k3, "Knob 3", "Slot 3 Knob 3", Unipolar, 0, 127, 0, Number, nullptr, kModulate | kLock,
  "Knob 3 of the effect in slot 3.")
P(s3k4, "Knob 4", "Slot 3 Knob 4", Unipolar, 0, 127, 0, Number, nullptr, kModulate | kLock,
  "Knob 4 of the effect in slot 3.")
P(s3k5, "Knob 5", "Slot 3 Knob 5", Unipolar, 0, 127, 0, Number, nullptr, kModulate | kLock,
  "Knob 5 of the effect in slot 3.")
P(s3k6, "Knob 6", "Slot 3 Knob 6", Unipolar, 0, 127, 0, Number, nullptr, kLock,
  "Knob 6 of the effect in slot 3.")
P(s3k7, "Knob 7", "Slot 3 Knob 7", Unipolar, 0, 127, 0, Number, nullptr, kLock,
  "Knob 7 of the effect in slot 3.")
P(s3k8, "Knob 8", "Slot 3 Knob 8", Unipolar, 0, 127, 0, Number, nullptr, kLock,
  "Knob 8 of the effect in slot 3.")
P(s4k1, "Knob 1", "Slot 4 Knob 1", Unipolar, 0, 127, 0, Number, nullptr, kModulate | kLock,
  "Knob 1 of the effect in slot 4.")
P(s4k2, "Knob 2", "Slot 4 Knob 2", Unipolar, 0, 127, 0, Number, nullptr, kModulate | kLock,
  "Knob 2 of the effect in slot 4.")
P(s4k3, "Knob 3", "Slot 4 Knob 3", Unipolar, 0, 127, 0, Number, nullptr, kModulate | kLock,
  "Knob 3 of the effect in slot 4.")
P(s4k4, "Knob 4", "Slot 4 Knob 4", Unipolar, 0, 127, 0, Number, nullptr, kModulate | kLock,
  "Knob 4 of the effect in slot 4.")
P(s4k5, "Knob 5", "Slot 4 Knob 5", Unipolar, 0, 127, 0, Number, nullptr, kModulate | kLock,
  "Knob 5 of the effect in slot 4.")
P(s4k6, "Knob 6", "Slot 4 Knob 6", Unipolar, 0, 127, 0, Number, nullptr, kLock,
  "Knob 6 of the effect in slot 4.")
P(s4k7, "Knob 7", "Slot 4 Knob 7", Unipolar, 0, 127, 0, Number, nullptr, kLock,
  "Knob 7 of the effect in slot 4.")
P(s4k8, "Knob 8", "Slot 4 Knob 8", Unipolar, 0, 127, 0, Number, nullptr, kLock,
  "Knob 8 of the effect in slot 4.")
// clang-format on
