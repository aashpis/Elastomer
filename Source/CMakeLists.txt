# Elastomer build. See docs/DEVELOPER.md for the targets and options.
cmake_minimum_required(VERSION 3.15)
if(APPLE)
  set(CMAKE_OSX_DEPLOYMENT_TARGET "10.15" CACHE STRING "Oldest supported macOS")
endif()
project(Elastomer VERSION 1.4.0 LANGUAGES C CXX)
if(APPLE)
  enable_language(OBJC OBJCXX)
endif()
if(NOT CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
  message(FATAL_ERROR "Elastomer needs GCC or Clang (it uses their vector extensions). For Windows see cmake/mingw64.cmake.")
endif()

option(ELASTOMER_PLUGIN "Build the plugins and the standalone app" ON)
option(ELASTOMER_TESTS "Build the tests" ON)
option(ELASTOMER_SANITIZE "Build the tests with address and undefined-behaviour sanitizers" OFF)
option(ELASTOMER_WERROR "Treat compiler warnings as errors" OFF)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
if(NOT CMAKE_BUILD_TYPE)
  set(CMAKE_BUILD_TYPE Release CACHE STRING "" FORCE)
endif()
set(CMAKE_CXX_FLAGS_RELEASE "-O3 -DNDEBUG")

# ---- synthesizer: no dependency on any plugin framework -------------------------------------------------------------
add_library(elastomer_engine STATIC
  src/core/FactoryPresets.cpp src/core/FactoryTables.cpp src/core/Fft.cpp src/core/Files.cpp src/core/Params.cpp
  src/core/Pattern.cpp src/core/Presets.cpp src/core/Rack.cpp src/core/Sequence.cpp src/core/Song.cpp src/core/UserTable.cpp
  src/core/ValueText.cpp src/core/WavFile.cpp src/core/Wavetable.cpp
  src/dsp/Engine.cpp src/dsp/Envelope.cpp src/dsp/HalfBand.cpp src/dsp/Lfo.cpp src/dsp/Oscillator.cpp
  src/dsp/Sequencer.cpp src/dsp/Voice.cpp src/dsp/VoiceFilter.cpp
  src/dsp/effects/BellEq.cpp src/dsp/effects/Body.cpp src/dsp/effects/EffectsChain.cpp src/dsp/effects/Flanger.cpp
  src/dsp/effects/OutputStage.cpp src/dsp/effects/Reverb.cpp src/dsp/effects/SampleRateReducer.cpp
  src/dsp/effects/Master.cpp src/dsp/effects/Squash.cpp
  src/dsp/effects/TempoDelay.cpp
  src/dsp/rack/Chorus.cpp src/dsp/rack/CombFilter.cpp src/dsp/rack/EffectRack.cpp src/dsp/rack/FrequencyShifter.cpp
  src/dsp/rack/Phaser.cpp src/dsp/rack/SlotSpace.cpp src/dsp/rack/Stutter.cpp src/dsp/rack/TransientShaper.cpp
  src/dsp/rack/VowelFilter.cpp src/dsp/rack/Widener.cpp)

# ---- the parts of the interface that need no graphics; also used by the tests ----------------------------------------
add_library(elastomer_ui_model STATIC
  src/ui/Color.cpp src/ui/Layout.cpp src/ui/NoteKeys.cpp src/ui/Session.cpp src/ui/Settings.cpp src/ui/Theme.cpp
  src/ui/UndoHistory.cpp)
target_link_libraries(elastomer_ui_model PUBLIC elastomer_engine)

foreach(library elastomer_engine elastomer_ui_model)
  set_target_properties(${library} PROPERTIES POSITION_INDEPENDENT_CODE ON CXX_EXTENSIONS OFF CXX_VISIBILITY_PRESET hidden)
  target_include_directories(${library} PUBLIC src)
  # Neither flag changes results; both let the compiler vectorise loops that call sqrt() or compare floats.
  target_compile_options(${library} PRIVATE -Wall -Wextra -Wshadow -fno-math-errno -fno-trapping-math)
  if(ELASTOMER_WERROR)
    target_compile_options(${library} PRIVATE -Werror)
  endif()
  if(ELASTOMER_SANITIZE)
    target_compile_options(${library} PUBLIC -fsanitize=address,undefined -fno-omit-frame-pointer -g)
    target_link_options(${library} PUBLIC -fsanitize=address,undefined)
  endif()
endforeach()

# ---- plugins ---------------------------------------------------------------------------------------------------------
if(ELASTOMER_PLUGIN)
  add_subdirectory(dpf)
  set(formats vst3 clap jack) # "jack" is the standalone app
  if(APPLE)
    list(APPEND formats au)
  endif()
  dpf_add_plugin(Elastomer
    TARGETS ${formats}
    UI_TYPE opengl
    USE_FILE_BROWSER
    FORCE_NATIVE_AUDIO_FALLBACK
    FILES_DSP src/plugin/ElastomerPlugin.cpp
    FILES_UI
      src/ui/BlockLane.cpp src/ui/Canvas.cpp src/ui/Controls.cpp src/ui/Dialog.cpp src/ui/DisplayScaling.cpp src/ui/Displays.cpp src/ui/ElastomerUI.cpp
      src/ui/Header.cpp src/ui/MasterDisplays.cpp src/ui/Overlays.cpp src/ui/Panel.cpp src/ui/Performance.cpp src/ui/SequencePanels.cpp
      src/ui/SequenceSlots.cpp src/ui/SettingsPanel.cpp src/ui/SlotPanel.cpp src/ui/SongPanels.cpp
      src/ui/StepGrid.cpp src/ui/WaveView.cpp)
  target_include_directories(Elastomer PUBLIC src src/plugin)
  target_link_libraries(Elastomer PUBLIC elastomer_ui_model elastomer_engine)
endif()

if(MINGW)
  link_libraries(-static) # the tools and tests below run without extra DLLs
endif()

# ---- tools and tests ------------------------------------------------------------------------------------------------
add_executable(elastomer_render tools/render.cpp)
target_link_libraries(elastomer_render PRIVATE elastomer_engine)
add_executable(elastomer_bench tools/bench.cpp)
target_link_libraries(elastomer_bench PRIVATE elastomer_engine)

if(ELASTOMER_TESTS)
  enable_testing()
  foreach(suite core dsp ui)
    add_executable(test_${suite} tests/test_${suite}.cpp)
    target_link_libraries(test_${suite} PRIVATE elastomer_ui_model)
    add_test(NAME ${suite} COMMAND test_${suite})
  endforeach()
endif()
