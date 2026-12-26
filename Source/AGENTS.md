# Notes for AI agents

Elastomer is a C++17 wavetable synthesizer plugin (VST3, CLAP, standalone) built on DPF. Read `docs/DEVELOPER.md` for the architecture, step-by-step guides and a symptom table.

## Commands

```
cmake -S . -B build -G Ninja && ninja -C build     # build
cd build && ctest --output-on-failure              # test, about 15 seconds
build/elastomer_bench                              # CPU use per preset
clang-format -i <changed files>
```

Work on sound or data only? Add `-DELASTOMER_PLUGIN=OFF` and skip the framework.

## Never

- Reorder, remove or rename rows in `src/core/ParamTable.inc`, or change `kModulate` on an existing row. Users' projects depend on it. Append only.
- Rename state keys or plugin IDs.
- Define `DISTRHO_PLUGIN_WANT_LATENCY` or `DISTRHO_PLUGIN_WANT_PROGRAMS`. Both shift every VST3 parameter ID.
- Allocate, free, lock, log or touch files in anything called from `Engine::process`.
- Add `-ffast-math`. The NaN checks would stop working.
- Change a "frozen" test in `tests/test_core.cpp` to make it pass.
- Edit `dpf/` without recording the change in section 8 of `docs/DEVELOPER.md`.
- Add content from Elektron firmware, or brand and artist names.

## Always

- Keep dependencies pointing down: `plugin -> ui -> dsp -> core`.
- Use normalised values (0..1) in audio code and knob units in presets and at the host.
- Send edits through `Session`, never from a widget to the host.
- Ask `Session::info(param)` for names and units in the interface. Knobs of effect slots are named by the loaded effect.
- Ask `StepOrder` which steps play. The length alone is not enough.
- Read current sounds from `LiveState::sounds` only. The copies in both banks may be old.
- Wrap a new kind of user action in `Session::beginGesture`, or Undo joins it to the one before.
- Use theme tokens instead of literal colors, and logical coordinates instead of pixels.
- Write a test that fails before fixing a bug.
- Give every new parameter a tooltip and a default that leaves old projects unchanged.
- For interface changes, look at the result in light and dark mode at 560x430, 900x700, 1180x800 and with `DPF_SCALE_FACTOR=1.5`.
- State what you couldn't check. Real DAWs and Mac builds usually can't be tested in a container.
