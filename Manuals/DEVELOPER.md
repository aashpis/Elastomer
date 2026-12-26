# Elastomer developer manual

For people and AI agents who build, change or debug Elastomer. `AGENTS.md` in the project root is the short version with the rules that must not be broken.

## 1. Build and test

You need CMake 3.15 or newer and **GCC or Clang**. MSVC does not work, because the filter uses GCC/Clang vector extensions. Windows builds are cross-compiled with MinGW, or built with MSYS2.

| Goal | Command |
|---|---|
| Linux build | `cmake -S . -B build -G Ninja && ninja -C build` |
| Windows build from Linux | `cmake -S . -B build-win -G Ninja -DCMAKE_TOOLCHAIN_FILE=cmake/mingw64.cmake && ninja -C build-win` |
| Mac build and install | `./build-mac.command` |
| Mac build without a Mac | Push to GitHub. `.github/workflows/build.yml` builds, tests and offers the plugins as a download |
| All tests | `cd build && ctest --output-on-failure` |
| Engine only, with sanitizers | `cmake -S . -B build-san -DELASTOMER_PLUGIN=OFF -DELASTOMER_SANITIZE=ON && cmake --build build-san` |
| CPU benchmark | `build/elastomer_bench` |
| Render all presets to WAV | `build/elastomer_render <existing folder> [preset name]` |
| Format | `clang-format -i <files>` (style in `.clang-format`) |
| Static analysis | see the first line of `.clang-tidy` |

Linux needs the development packages for X11 (with Xext, Xrandr and Xcursor), OpenGL, D-Bus and, for the standalone app, ALSA or PulseAudio. Plugins end up in `build/bin`.

Options: `ELASTOMER_PLUGIN`, `ELASTOMER_TESTS`, `ELASTOMER_SANITIZE`, `ELASTOMER_WERROR`.

Release builds use `-O3 -fno-math-errno -fno-trapping-math`. Never add `-ffast-math` or `-ffinite-math-only`: the engine relies on `std::isfinite` to stop bad samples.

## 2. Where things are

```
src/core/     Data: parameters, sequences, presets, wavetables, files. No audio, no graphics.
src/dsp/      The synthesizer. Depends on core only.
src/ui/       The interface. Depends on core, on dsp for previews, and on DPF for drawing.
src/plugin/   Adapter between DPF and the engine.
tests/        test_core, test_dsp, test_ui. No framework, see tests/check.hpp.
tools/        Preset renderer and benchmark.
dpf/          DISTRHO Plugin Framework, a patched copy. See section 8.
```

The include root is `src`, so includes read `"core/Params.hpp"`. Dependencies only point downwards: `plugin -> ui -> dsp -> core`. `elastomer_engine` (core and dsp) and `elastomer_ui_model` (layout, theme, settings, session) build and test without DPF.

| To change | Look at |
|---|---|
| A parameter's name, range or tooltip | `core/ParamTable.inc` |
| Displayed values and unit conversions | `core/Params.cpp` |
| Factory presets | `core/FactoryPresets.cpp` |
| Factory wavetables | `core/FactoryTables.cpp` |
| Oscillator warps, unison | `dsp/Oscillator.cpp` |
| Envelopes and pitch gestures | `dsp/Envelope.cpp` |
| Order of processing inside a voice | `dsp/Voice.cpp` |
| Order of the effects | `dsp/effects/EffectsChain.cpp` |
| Names, knobs and help of the effects for slots | `core/Rack.cpp` |
| The sound of an effect for slots | one file each in `dsp/rack/` |
| Loading, fading and exchanging them | `dsp/rack/EffectRack.cpp` |
| Which steps play, in which order | `StepOrder` in `core/Pattern.hpp` |
| Reading typed values, and the messages about them | `core/ValueText.cpp` |
| The computer keyboard as a piano | `ui/NoteKeys.cpp` |
| Notes, voice stealing, latch, recording, sleeping | `dsp/Engine.cpp` |
| Step timing and launches | `dsp/Sequencer.cpp` |
| Which block of the arrangement plays when | `core/Song.hpp` (`placeInSong`), `Engine::followSong` |
| Master EQ, compressor and limiter | `dsp/effects/Master.cpp` |
| What a sequence stores, project and file format | `core/Sequence.cpp` |
| What the interface and the engine share | `dsp/LiveState.hpp` |
| Colors and schemes | `ui/Theme.cpp` |
| Which panels appear at which window size | `ui/Layout.cpp` |
| Contents of a panel | `ui/Panel.cpp`; the sequence slots in `ui/SequencePanels.cpp`, the Song screen in `ui/SongPanels.cpp`, the effect slots in `ui/SlotPanel.cpp` |
| The row of blocks | `ui/BlockLane.cpp` |
| Knobs, selectors, buttons | `ui/Controls.cpp` |
| Mouse, keyboard, redrawing | `ui/ElastomerUI.cpp` |
| What an edit does, locks, loading presets, Mutate | `ui/Session.cpp` |
| Undo | `ui/UndoHistory.cpp` |
| Slots and their menu | `ui/SequenceSlots.cpp` |
| MIDI and project state | `plugin/ElastomerPlugin.cpp` |

## 3. How it works

### Values

Parameters have two scales. **Knob units** (0 to 127, -64 to 64, or an entry number) appear in presets, in `Engine::setParam` and at the host. **Normalised** values (0 to 1) are used by locks, modulation and all audio code. `toNorm` and `fromNorm` convert. `formatValue` and `units::` turn them into dB, Hz or seconds.

`ParamTable.inc` is included several times with different `P()` macros. It produces the enum (`p_aPos`), the metadata, the tooltips and the list of modulation targets.

### Sequences

A `Sequence` is a name, a colour, a complete `ParamSet`, a `Pattern` of 64 steps and two drawn tables. A preset is the same thing, so `.elasto` files hold one `Sequence`. `SequenceBank` holds the 16 slots.

There are three copies, each with a clear job:

| Copy | Owner | Holds the truth about |
|---|---|---|
| `LiveState::sounds` | shared | All current sounds. Nothing else may be trusted for them |
| `ElastomerPlugin::bank_` | control threads, behind a mutex | Steps, names, tables, for saving. Sounds are copied in by `refreshBank()` |
| `Session::bank_` | interface | The same for editing. Sends changes as `editSequence` messages |

`LiveState::current` is the sequence that plays, that knobs edit and that the interface shows. These are never different. `Engine::setParam` writes to it, so automation always lands in the sequence that is heard. Parameters flagged `kGlobal` exist once for all sequences.

Storing `current` switches at once. Storing `queued` lets the audio thread switch when `Sequencer::isDue` says so. The interface notices in `Session::update` and lets go of anything being dragged.

The host doesn't notice an automatic switch, so its parameter values are out of date until playback stops or the user grabs a knob. Then `Session::informHost` makes it read them again. Doing that at every switch would be expensive in some hosts.

### Arrangement

A `Song` is a list of blocks: slot, repeats, transposition. It belongs to the `SequenceBank` and is stored as a `song=` line at the top of its text, which 1.2 ignores.

`placeInSong` maps a position in quarter notes to a block. It depends on nothing else, so playing from the start and jumping give the same result. `Engine::followSong` asks it once per chunk and calls `Sequencer::enter` when the block, or its start, is a different one. Repeats need no work, because the sequencer repeats from the start of the block anyway.

`Engine::playsSong` says who is in charge. While it is true, `LiveState::queued` is discarded. The parameter `seqN` ("Sequence") is not a stored value: writing it calls `LiveState::request`, and reading it returns the sequence that plays or is about to.

### Effect slots

A `Rack` says which `EffectType` each of the four slots holds and whether it is on. It belongs to the `SequenceBank` and is stored as a `rack=` line, which older versions ignore. The knobs are ordinary parameters (`s1k1` to `s4k8`), so locks, sequences, modulation, automation and saving need nothing special.

`EffectInfo` describes the knobs of an effect with the same `ParamInfo` as real parameters. In the interface, always ask `Session::info(param)` instead of `paramInfo(param)`: for a slot's knob it returns the description from the loaded effect.

`EffectRack::load` creates and prepares the effect on the calling thread and passes it through a `Handoff`. The audio thread fades the old one out, takes the new one and fades it in. While it fades out, the old effect keeps the knob values it had, because the parameters already belong to its successor. Send the rack before the knobs for the same reason.

### Sections

`sec2` to `sec4` switch steps 17 to 64 in groups of 16. `StepOrder` is the only place that knows which steps play: the sequencer counts from 0 to `count() - 1` and asks `at()` for the step. Never compare a step with the length directly.

### Feedback while recording

A turned knob is written into the steps, not into the sound, so `sound_` doesn't change. `Session::value` therefore returns the held value (`LiveState::touched`) or the lock that sounds (`Telemetry::lockedStep`) while recording runs.

### Audio

`Engine::process` works in chunks of at most 16 samples (`kChunk`). Settings are read once per chunk, and `Ramp` interpolates levels and frequencies inside it. Voices run at twice the sample rate, and `HalfBand` brings them back down. The shared effects run at the normal rate.

Per chunk: smooth the knobs, switch sequences if one is due, advance the sequencer, render the active voices, decimate, run the effects, run the master chain.

Each voice builds its own list of values for every chunk: knobs, then step locks (first voice only), then a knob being recorded, then velocity, pad and mod wheel, then the LFOs in order. That is why LFO 1 can modulate LFOs 2 and 3.

The shared effects use the values of the **lead voice**, the one started last.

The master chain uses the knobs directly, because it belongs to the instrument. Each part returns its input unchanged, bit by bit, while it is off. The limiter deliberately has no lookahead: enabling `DISTRHO_PLUGIN_WANT_LATENCY` would insert a parameter before all others in the VST3, and every automation lane in existing projects would point to the wrong control.

### Threads

| Thread | May call |
|---|---|
| Audio | `noteOn`, `noteOff`, `process` and the other functions listed under "audio thread" in `Engine.hpp` |
| Any | `setParam`, `getParam`, `setPattern`, `setUserTable`, `live` |

- Parameters are relaxed atomics.
- Patterns and tables are built on the calling thread and passed with `Handoff<T>`, which swaps pointers. The old object goes back and is deleted by a control thread.
- Recorded notes go from the audio thread to the interface through `RecordQueue`, which has one writer and one reader.
- The interface reads `Telemetry`, which is all relaxed atomics. It is for display only and may be a block old.

### Saving CPU

- After about 4.6 seconds of silence the engine sleeps. Only free-running LFOs keep counting.
- `Memo` caches results of `exp`, `pow` and `tan` until their input changes.
- Effects at zero return early. They must still clear or fade their buffers, or old sound comes back later.
- The interface redraws only when something visible changed, at most 30 times per second, or 10 with "Fewer screen updates".

### Interface

There are three screens: Sound, Effects and Song. For each, `Layout.cpp` holds a list of plans, from everything on one page to one panel per page. `arrange()` takes the first plan whose minimum sizes fit. Coordinates are logical. Drawing is scaled by `Arrangement::scale`, which includes the display's own scaling and never drops below 0.9 times the chosen text size. Everything is vector graphics, and `Canvas` snaps edges to whole pixels.

Widgets never talk to the host. They call `Session`, which decides whether an edit is a knob change or a step lock and passes it on through `HostLink`. Menus, messages and file windows go through `Shell`. When another sequence takes over, the window ends the current drag unless the widget's `isShared()` says that it has nothing to do with the sequence. The tests replace `HostLink` with a fake.

`Theme` derives every shade from the 11 colors in a `Palette`. Use the tokens (`theme.softText`, `theme.role(Role::Filter)`), never literal colors.

## 4. Rules that protect users' projects

These are stored in saved projects, so breaking them damages existing work:

1. Never reorder, remove or rename a row in `ParamTable.inc`. Append new rows at the end.
2. Never change `kModulate` on an existing row. A new modulatable row may only be added at the end. Modulation target *n* means the *n*-th modulatable row.
3. Never reorder choices. Append new ones, and raise the row's maximum.
4. Never rename state keys (`core/StateKeys.hpp`) or change the IDs in `DistrhoPluginInfo.h`.
5. Keep writing the states `pattern`, `user1`, `user2` and `name`. They describe the current sequence and let older versions open newer projects. Hosts deliver states in alphabetical order, and `SequenceBank::applyState` depends on `pattern` arriving before `sequences`.
6. Readers must accept damaged and older data: unknown keys are ignored, values are clamped.

`test_core` checks rules 1 and 2 against fixed numbers. If that test fails, fix the code, not the test.

**One exception so far:** the range of `seqL` grew from 16 to 64 in 1.2. Projects store plain values and are fine, but automation of Length from before 1.2 now reaches further.

**Known weak spot:** the user tables have the numbers directly after the factory tables (20 and 21). A new factory table would shift them and change the sound of projects that use drawn waves. Give new tables numbers above 21 and map them, or convert old values when loading.

## 5. Rules for the audio thread

- No allocation, freeing, locking, file access, logging or exceptions in `process()` or anything it calls.
- `prepare()` may allocate. It never runs at the same time as `process()`.
- Any value can arrive: extreme settings, 8 kHz or 384 kHz, blocks of 0 to thousands of samples, no tempo.
- Feedback loops need a limit. Filters need their frequency clamped below half the sample rate.
- One NaN must not survive. `Engine::renderChunk` resets the effects if one appears, but don't rely on that.

## 6. How to

### Add a parameter

1. Append a `P(...)` row to `ParamTable.inc`, including a tooltip of 20 to 170 characters. Use `kGlobal` if it belongs to the instrument rather than to a sound. Its default must sound like the parameter didn't exist, or old projects change.
2. If it needs a new unit, add it to `ParamUnit` and `formatValue`.
3. Use it: `values[p_yourId]` inside a voice or `EffectsChain`, normalised.
4. Show it: `addKnob(p_yourId)` in a panel in `Panel.cpp`. Tooltip, modulation dot, locks and reset work by themselves.
5. Raise the count in `test_core` and run all tests.

### Add a preset

Set up the sound in the app, click **Save**, and copy the `params` and `pattern` lines from the `.elasto` file into `FactoryPresets.cpp`. Values equal to the default can be left out. Keep presets of one category together, because the menu makes a heading whenever the category changes. Update the preset count in `test_core`.

Step text: steps are separated by `|`. A step is `trigger,note,velocity,gate,slide,rolls`, followed by `;key=value` for each lock.

### Add an effect

1. For a fixed effect. Declare the class in `Effects.hpp` and write it in its own `.cpp`. Copy the shape of `BellEq`: `reset()`, `process(audio, ..., sampleRate)`, an early return when it is off, and `Ramp` for anything that would click.
2. Add it to `EffectsChain` in `prepare`, `reset` and `process`.
3. Add the file to `CMakeLists.txt`.
4. Add its parameters, then a group in `EffectsPanel`.
5. If it can ring longer than the reverb, raise `kLongestTail` in `Engine.cpp`. Otherwise the engine may sleep too early.

### Add an effect for the slots

1. Append it to `EffectType` in `core/Rack.hpp`, never in the middle, and describe it in `Rack.cpp`. Its key is stored in projects and must not change. Order the knobs so that the five most useful to modulate come first. `Mix` is always the last.
2. Write a `SlotEffect` in `src/dsp/rack/` and return it from `makeEffect`. `process` replaces the sound with the pure effect. Mix, fading and switching happen outside.
3. Don't delay the dry sound, because nobody compensates for it.
4. Add the file to `CMakeLists.txt`. The tests in `test_dsp` try every effect with random knobs, silence and all sample rates.

### Add a color scheme

Add an entry to `colorSchemes()` in `Theme.cpp` with a light and a dark palette. `test_ui` checks that text and accents have enough contrast.

### Add a panel

Add it to `PanelId`, write a `Panel` subclass, return it from `makePanel`, and place it in **every** plan of one screen in `Layout.cpp` (the built-in effects are the only panel on two screens). `test_ui` fails if a plan forgets it or panels overlap.

### Add a setting

Add a member to `Settings`, write and read it in `toText` and `parse` with a sensible range, and add a control in `SettingsPanel.cpp`.

## 7. Finding and fixing bugs

Start by reproducing the problem in a test. `tests/test_dsp.cpp` has a `Rig` that plays notes into an engine, and `tests/test_ui.cpp` has a `FakeHost`.

| Symptom | Likely place | How to check |
|---|---|---|
| Presets or menus don't take effect in one DAW | How that host echoes values. See patches 2, 3, 6 and 7 in section 8 | `Session::sendSequence` |
| Hanging note | `Engine::followPlayStyle`, `Sequencer::relaunch`, `HeldNotes` | "Switching modes" and "Nothing hangs" tests |
| A setting ends up in the wrong sequence | Something stores a value without going through `Engine::setParam` | "Automation always reaches" test |
| A sequence starts at the wrong moment | `Sequencer::isDue`, `relaunch` | "A queued sequence takes over" test |
| The arrangement plays the wrong block, or starts it twice | `placeInSong`, and the comparison in `Engine::followSong` | "Every moment of an arrangement" and "In Host mode the arrangement" tests |
| Loading a project is slow | Tables rendered without need | `ElastomerPlugin::sendToEngine` |
| An effect in a slot clicks when it changes | `EffectRack::process` | "does not click" test |
| Steps are skipped or repeated | `StepOrder` | "Sections" tests |
| A knob stands still while recording | `Session::recorded` | "While recording" test |
| A typed value is refused | `parseValue` in `ValueText.cpp` | "Typed values" tests |
| A key hangs in the standalone app | `NoteKeys`, `ElastomerUI::uiFocus` | "The computer keyboard" test |
| Clicks | A value that jumps between chunks | Look for a missing `Ramp` or `Memo` reset |
| Sound cut off or late | Sleeping too early | `kLongestTail`, `quietSamples_` |
| Silence or full-scale noise | NaN or unstable filter | The random-settings test, with sanitizers on |
| Wrong step timing | `Sequencer::follow` | Song position test |
| Old sound returns when an effect is turned up | An early return that keeps its buffer | `EffectsChain`, the effect's `reset` |
| Blurred window | The host scales it as a bitmap, or the drawing size differs from the window size | `DisplayScaling.cpp`, `followWindowSize` |
| Text cut off | Panel minimum in `Layout.cpp` is too small | Try the smallest window at 160 % text |
| High graphics load | Something marks the window dirty all the time | `ElastomerUI::shouldRedraw` |

Before a release, run:

1. `ctest` on Linux and the test programs of the Windows build.
2. The sanitizer build. For data races, compile `tests/test_dsp.cpp` with all of `src/core` and `src/dsp` using `-fsanitize=thread`.
3. [pluginval](https://github.com/Tracktion/pluginval) at strictness 10 and [clap-validator](https://github.com/free-audio/clap-validator).
4. `elastomer_bench`, compared with the last release.
5. A real DAW. For Ableton Live: load presets, save and reopen a set, resize, and test a display at 125 or 150 %.

To test display scaling on Linux, start the app with `DPF_SCALE_FACTOR=1.5`.

### Verified for 1.4.0, and not

Verified: all tests on Linux and in Wine, address, undefined-behaviour and thread sanitizers, pluginval 10 and clap-validator on Linux, clap-validator in Wine, and presets, saving and reloading in a small test host that copies how Live echoes values. A project from 1.3.0 was opened in 1.4.0, and all factory presets render bit for bit as in 1.3.0. On Mac (macOS 15, built by GitHub, on Apple Silicon and on Intel): all tests, pluginval 8 and Apple's auval.

Not verified by automated tests: a real Windows PC and any real DAW. pluginval in Wine stops responding at its state restoration test. Earlier versions do the same.

## 8. Changes to DPF

`dpf/` is a copy of upstream at the commit in `DPF_COMMIT`, with these changes. Apply them again after an update, and drop any that upstream has fixed.

1. **State in small pieces** (`DistrhoPluginVST3.cpp`, `DistrhoPluginCLAP.cpp`): the state reader looked one byte past its data.
2. **Several values in one block** (`DistrhoPluginVST3.cpp`): the last value for a moment wins, not the first. Live sends its old value first when an edit begins.
3. **Whole presets** (`DistrhoPluginVST3.cpp`): after a state message, changed parameters are noticed and the host is asked to read all values again. The interface uses this through the `editSequence` message.
4. **Pitch bend** (`DistrhoPluginVST3.cpp`): rests at the center, and fully up no longer wraps to fully down. Controllers 120 to 127 arriving as parameters are ignored, because they would silence notes.
5. **Display scaling** (`DistrhoUI.cpp`, `win.c`): on Windows, the DPI of the actual window is used instead of a value for the whole process.
6. **Values the plugin changed itself** (`DistrhoPluginVST3.cpp`): incoming values are compared with what the plugin has now, not with the last value the host sent. Otherwise a value that matches the previous sequence would be skipped.
7. **Values after loading** (`DistrhoPluginVST3.cpp`): once a project is loaded, the framework's copy of all values is read from the plugin again. Older projects do not mention newer parameters, and the host would be told values the plugin does not have.

One DPF habit is handled in our code: a new interface starts with the unscaled default size. `ElastomerUI::followWindowSize` corrects that. Without it, scaled displays look blurred.

## 9. Conventions

- C++17, 4 spaces, 120 columns, `clang-format` decides the rest.
- Classes own their data. Prefer `std::unique_ptr` and values over raw `new`. The one exception is parameter labels, which DPF deletes itself.
- Members end with `_`, constants start with `k`, parameter ids start with `p_`.
- Name every number that isn't obvious.
- Comments explain why, in Doxygen style: `@file` and `@brief` at the top of each file, `///` for declarations. Don't restate the code.
- Functions that can fail return `std::optional` or `bool` with an `error` text written for users. No exceptions across modules.
- Interface text uses sentence case and plain words. Say what went wrong and what to do.

## 10. Legal

All code, wavetables and presets are original. Don't add material extracted from Elektron firmware or from recordings, and don't use brand or artist names in the product. Licenses: Elastomer is MIT, DPF is ISC, and the fonts are under the SIL Open Font License (`assets/`).
