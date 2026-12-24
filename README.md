# Elastomer

A wavetable synth for elastic, plastic, metallic and bubbly sounds, built around the workflow of the Elektron Monomachine and SOPHIE's idea of a "monophonic, elastic, full frequency range morphing composition".

All synthesis code, wavetables and presets are original. The Monomachine manual was used as a reference for its parameter model. No firmware code or waveforms were extracted, because Elektron's licence forbids it. Elastomer is not affiliated with or endorsed by Elektron or SOPHIE's estate.

## Install

| System | What to do |
|---|---|
| Windows 10/11, 64-bit | Copy the `Elastomer.vst3` folder to `C:\Program Files\Common Files\VST3`. CLAP hosts: copy `Elastomer.clap` to `C:\Program Files\Common Files\CLAP`. `Elastomer.exe` runs without a DAW. |
| Linux, x86-64 | Copy `Elastomer.vst3` to `~/.vst3` and `Elastomer.clap` to `~/.clap`. |
| macOS 10.15+ | Open the `Source` folder and double-click `build-mac.command`. It compiles VST3, CLAP and AU versions and installs them. It needs CMake and Apple's command line tools. No Mac? Push `Source` to a GitHub repository and the included workflow builds it. |

The files are unsigned, so Windows SmartScreen may warn about the standalone app the first time.

## Signal path

Two wavetable oscillators + sub + noise > highpass > lowpass > distortion > volume > sample-rate reduction > body > EQ > flanger > squash > delay > reverb > clipper

The sub joins after the filter, so the low end stays solid while the filter moves.

## The panels

**A and B (wavetables).** 20 tables of 32 frames. `POS` moves through the table. `WARP` bends the wave itself: Sync, Formant, Bend, Squeeze, Mirror, Steps, Fold, FM and Ring (the last two use the other oscillator). `DRAW` lets you draw a frame, `HARM` lets you draw its first 32 harmonics, and `WAV IN` imports a wavetable (2048-sample frames) or a single cycle. Drawing on a factory table copies it to your User slot first. `MORPH` fills every frame between the first and last, so you can draw two shapes and sweep between them. `CORE DIGI` switches to a raw 12-bit, 512-step oscillator that aliases on purpose.

**Pitch.** `SWEEP` starts the note away from its pitch and falls back over `TIME`. `SPRING` bounces the pitch like a stretched band; `RATE` is its tension and `DAMP` is how fast it settles. `QUANT` turns any pitch movement into steps.

**Volume.** Attack, hold, decay, sustain, release. `SNAP` goes from a straight line to a hard pluck.

**Filter.** As on the Monomachine, `BASE` is the highpass cutoff and `WIDTH` is the distance up to the lowpass cutoff. `BASE+` and `WIDTH+` are envelope amounts. With `KEY` tracking on, the tracked cutoff starts two octaves below the note and eight units equal one octave.

**Effects.** `BODY` runs the sound through a tuned material: rubber, plastic, glass, metal or skin. Small `REVERB SIZE` values turn metallic. Positive `DELAY SEND` is ping-pong, negative keeps the stereo image, and feedback above 64 grows until it saturates. `SQUASH` is a three-band upward and downward compressor.

**LFOs.** Three per voice, each able to reach any knob, including the other LFOs. `ONE` and `HALF` run once and stop, so an LFO can be an extra envelope. `INTL` chops the wave with silence.

**Pad.** Two assignable directions. The mod wheel also drives Y.

## Locks

This is the part that gets closest to the Monomachine. One voice can be a different instrument on every step.

1. Click step buttons to place notes. This switches the sequencer to `KEY`, where it runs while you hold a key and transposes to it. `HOST` locks to the song position.
2. Drag the bar above a step to change its note.
3. Click `LOCK` under a step, then turn any knob. The value applies to that step only, and the knob turns yellow.
4. `NOTE`, `VEL`, `GATE`, `ROLL` and `SLIDE` below the grid edit the selected step. Click `DONE` to leave.

A step can have locks and no note, which reshapes the sound that is already playing.

## Mouse

Drag to change, Shift-drag for fine control, double-click to reset. Right-click clears a lock, or resets if there is none. Right-click a step for slide, scroll on it for rolls. A black dot around a knob shows where modulation is moving it.

## Starting points

| Sound | Recipe from Init |
|---|---|
| Bubble | `SWEEP` about -20 st, `CURVE` near 0, short decay, sustain 0. The pitch rises as it dies away, as a real bubble's does. |
| Rubber bass | Table LATEX, wave envelope `TO A` +40, `SPRING` +4 st at 12 Hz, `SUB` 60, `LP Q` 60, `WIDTH` 58, `SQUASH` 40. |
| Hard kick | Sine, `SWEEP` +46 st, `CURVE` high, `DIST` +36, `CLIP` 35. |
| Metal hit | Table SHEET METAL, some noise, `BODY` metal at 60 %, reverb size below 15. |
| Balloon squeak | Table SQUEAK, warp Formant, highpass around 600 Hz with high `HP Q`, a small random LFO on pitch, long glide. |
| Doll voice | Table BABBLE, triangle LFO on A Position, glide always on. |

## Building

    cmake -S . -B build && cmake --build build
    cmake -S . -B build-win -DCMAKE_TOOLCHAIN_FILE=cmake/mingw64.cmake && cmake --build build-win

`elastomer_render <folder>` renders every preset to WAV. The engine in `src/Engine.hpp` has no plugin-framework dependency. The plugin wrapper is DPF at the commit in `DPF_COMMIT`, with one fix: restoring a session could fail when a host delivered the saved state in small pieces (`i < read` check in the CLAP and VST3 loaders).
