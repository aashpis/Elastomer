/**
 * @file DistrhoPluginInfo.h
 * @brief Compile-time description of the plugin for the DPF framework.
 *
 * Never change the IDs, the URI or the names after a release: hosts use them to find the plugin in saved projects.
 */
#ifndef DISTRHO_PLUGIN_INFO_H_INCLUDED
#define DISTRHO_PLUGIN_INFO_H_INCLUDED

#define DISTRHO_PLUGIN_BRAND "Elastomer Audio"
#define DISTRHO_PLUGIN_NAME "Elastomer"
#define DISTRHO_PLUGIN_URI "urn:elastomer:synth"
#define DISTRHO_PLUGIN_CLAP_ID "audio.elastomer.synth"
#define DISTRHO_PLUGIN_BRAND_ID ElsA
#define DISTRHO_PLUGIN_UNIQUE_ID Elst

#define DISTRHO_PLUGIN_HAS_UI 1
#define DISTRHO_PLUGIN_IS_RT_SAFE 1
#define DISTRHO_PLUGIN_IS_SYNTH 1
#define DISTRHO_PLUGIN_NUM_INPUTS 0
#define DISTRHO_PLUGIN_NUM_OUTPUTS 2
#define DISTRHO_PLUGIN_WANT_MIDI_INPUT 1
#define DISTRHO_PLUGIN_WANT_TIMEPOS 1
#define DISTRHO_PLUGIN_WANT_STATE 1
#define DISTRHO_PLUGIN_WANT_FULL_STATE 1 // the engine knows the current sounds, so the host asks for them when saving
#define DISTRHO_PLUGIN_WANT_DIRECT_ACCESS 1 // the interface shares Engine::live()

#define DISTRHO_UI_USE_NANOVG 1
#define DISTRHO_UI_FILE_BROWSER 1
#define DISTRHO_UI_USER_RESIZABLE 1
#define DISTRHO_UI_DEFAULT_WIDTH 1180
#define DISTRHO_UI_DEFAULT_HEIGHT 800

#define DISTRHO_PLUGIN_LV2_CATEGORY "lv2:InstrumentPlugin"
#define DISTRHO_PLUGIN_VST3_CATEGORIES "Instrument|Synth"
#define DISTRHO_PLUGIN_CLAP_FEATURES "instrument", "synthesizer", "stereo"

#endif
