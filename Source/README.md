# Elastomer

A wavetable synth for elastic, plastic, metallic and bubbly sounds, built around the workflow of the Elektron Monomachine and SOPHIE's idea of a "monophonic, elastic, full frequency range morphing composition".

- **Using it:** `docs/USER_MANUAL.md`
- **Changing it:** `docs/DEVELOPER.md`, and `AGENTS.md` for AI agents

All synthesis code, wavetables and presets are original. The Monomachine manual was a reference for its parameter model. No firmware code or waveforms were extracted, because Elektron's licence forbids it. Elastomer is not affiliated with or endorsed by Elektron or SOPHIE's estate.

## Install

| System | What to do |
|---|---|
| Windows 10/11, 64-bit | Close your DAW, delete any older `Elastomer.vst3`, and copy the new folder to `C:\Program Files\Common Files\VST3`. CLAP hosts: copy `Elastomer.clap` to `C:\Program Files\Common Files\CLAP`. `Elastomer.exe` runs without a DAW. |
| Linux, x86-64 | Copy `Elastomer.vst3` to `~/.vst3` and `Elastomer.clap` to `~/.clap`. |
| macOS 10.15+ | On GitHub, open **Actions**, pick the newest "Mac build" and download `Elastomer-macOS`. Unzip the plugins into `~/Library/Audio/Plug-Ins`: `.vst3` in `VST3`, `.clap` in `CLAP`, `.component` in `Components`. macOS blocks downloaded unsigned plugins until you run `xattr -dr com.apple.quarantine <plugin>` in Terminal. To build it yourself, run `build-mac.command` in the `Source` folder. It needs CMake and Apple's command line tools. |

The files are unsigned, so Windows SmartScreen may warn about the standalone app the first time.

## Changes

**1.4.0**
- Effects screen with four slots for ten effects: vowel filter, frequency shifter, comb, stutter, chorus, phaser, transient shaper, stereo widener, and a second delay and reverb. The built-in effects stay.
- Knobs move while you record, and show what was recorded afterwards.
- Double-click a control to type a value. Values out of range are refused with a message that names the range. Right-click resets.
- The standalone app plays notes from the computer keyboard.
- Steps 17 to 32, 33 to 48 and 49 to 64 can be switched off without losing them.
- The Song screen shows and changes the length and rate of each sequence.
- Fixed: the piano at the bottom named its octaves one too high.
- Projects from earlier versions sound the same.

**1.3.0**
- Song screen with 16 pads that show their steps, and an arranger: put sequences in order, repeat and transpose them, and loop or end.
- Master chain with a three-band EQ, a compressor and a limiter that adds no delay. All off by default.
- Choose sequences from your DAW with the new Sequence control, or with the 16 lowest keys.
- Fixed: after loading an older project in a VST3 host, the host could be told values the plugin didn't have.
- Projects from earlier versions sound the same.

**1.2.0**
- 16 sequences of up to 64 steps, each with its own complete sound and drawn waves. Launch them like clips: at once, on the next step, beat or bar, or when the current one ends.
- Record notes and knob moves, latch, undo and redo, and whole presets on single steps.
- Loading a preset no longer overwrites steps without asking.
- Fixed: changing Rate while playing could fire a burst of steps.
- Projects from 1.0 and 1.1 open as a single sequence.

**1.1.0**
- New interface: light and dark mode, six color schemes, your own colors, adjustable text size, tooltips on every control, and a freely resizable window that rearranges itself and stays sharp.
- Uses less CPU, and almost none while silent.
- The sustain pedal works.
- Fixed: notes that kept sounding after switching voice or sequencer mode, a possible crash when steps were edited while playing, harmonics that faded to silence while drawing the strongest bar, and noise from smoothing an empty wave. WAV files with unusual bit depths are refused instead of loading as noise.
- Projects and presets from 1.0 still load.

**1.0.1** Presets, menus and double-click reset now take effect in Ableton Live. Fixed pitch bend in VST3 hosts. Saved numbers no longer depend on the system's decimal separator.
