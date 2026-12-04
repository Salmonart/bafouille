#pragma once
#define JUCE_GLOBAL_MODULE_SETTINGS_INCLUDED 1
#define JUCE_MODULE_AVAILABLE_juce_core 1
#define JUCE_MODULE_AVAILABLE_juce_events 1
#define JUCE_MODULE_AVAILABLE_juce_data_structures 1
#define JUCE_MODULE_AVAILABLE_juce_graphics 1
#define JUCE_MODULE_AVAILABLE_juce_gui_basics 1
#define JUCE_MODULE_AVAILABLE_juce_gui_extra 1
#define JUCE_MODULE_AVAILABLE_juce_audio_basics 1
#define JUCE_MODULE_AVAILABLE_juce_audio_formats 1
#define JUCE_MODULE_AVAILABLE_juce_audio_processors 1
#define JUCE_MODULE_AVAILABLE_juce_audio_plugin_client 1

#define JUCE_STANDALONE_APPLICATION 0
#define JUCE_USE_CURL 0
#define JUCE_WEB_BROWSER 0
#define JUCE_USE_WIN_WEBVIEW2 0
#define JUCE_DISPLAY_SPLASH_SCREEN 0
#define JUCE_REPORT_APP_USAGE 0
#define JUCE_VST3_CAN_REPLACE_VST2 0
#define JUCE_PLUGINHOST_VST3 0
#define JUCE_PLUGINHOST_VST 0
#define JUCE_PLUGINHOST_AU 0
#define JUCE_PLUGINHOST_LADSPA 0
#define JUCE_PLUGINHOST_LV2 0
#define JUCE_USE_MP3AUDIOFORMAT 1
#define JUCE_USE_FLAC 1
#define JUCE_USE_OGGVORBIS 1
#define JUCE_USE_XRANDR 0
#define JUCE_USE_XINERAMA 0
#define JUCE_USE_XCURSOR 0
#define JUCE_USE_XRENDER 0
#define JUCE_USE_XSHM 0

#ifndef BAFOUILLE_SNAPSHOT
 #define JucePlugin_Build_VST3 1
#endif
#define JucePlugin_Name                   "Bafouille"
#define JucePlugin_Desc                   "Begaiement vocal sur le temps"
#define JucePlugin_Manufacturer           "Atelier Ressac"
#define JucePlugin_ManufacturerWebsite    ""
#define JucePlugin_ManufacturerEmail      ""
#define JucePlugin_ManufacturerCode       0x41525363
#define JucePlugin_PluginCode             0x42666F75
#define JucePlugin_IsSynth                0
#define JucePlugin_WantsMidiInput         0
#define JucePlugin_ProducesMidiOutput     0
#define JucePlugin_IsMidiEffect           0
#define JucePlugin_EditorRequiresKeyboardFocus 0
#define JucePlugin_Version                1.0.0
#define JucePlugin_VersionCode            0x10000
#define JucePlugin_VersionString          "1.0.0"
#define JucePlugin_VSTUniqueID            JucePlugin_PluginCode
#define JucePlugin_VSTCategory            kPlugCategEffect
#define JucePlugin_Vst3Category           "Fx"
#define JucePlugin_CFBundleIdentifier     com.atelierressac.ressac
#define JucePlugin_VSTNumMidiInputs       16
#define JucePlugin_VSTNumMidiOutputs      16

#ifdef __cplusplus
 #include <type_traits>
 #include <cstddef>
 #include <utility>
 #include <memory>
 #include <functional>
 #include <algorithm>
 #include <cmath>
 #include <cstring>
#endif
