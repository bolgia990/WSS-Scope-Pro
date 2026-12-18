cmake_minimum_required(VERSION 3.22)

project(WSSProScope VERSION 1.0.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# Link the MSVC runtime statically so the plugin runs without installing the VC++ redistributable.
if(MSVC)
    set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
endif()

include(FetchContent)
FetchContent_Declare(JUCE
    GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
    GIT_TAG        8.0.6
    GIT_SHALLOW    TRUE)
FetchContent_MakeAvailable(JUCE)

juce_add_binary_data(ProScopeAssets SOURCES
    Resources/logo.png
    Resources/logofont_20.png
    Resources/logofont_28.png
    Resources/logofont_40.png
    Resources/logofont_56.png
    Resources/logofont_80.png
    Resources/logofont_112.png
    Resources/logofont_160.png)
set_target_properties(ProScopeAssets PROPERTIES POSITION_INDEPENDENT_CODE TRUE)

juce_add_plugin(WSSProScope
    COMPANY_NAME            "White Space Studio"
    BUNDLE_ID               com.whitespacestudio.wssproscope
    PLUGIN_MANUFACTURER_CODE Wsps
    PLUGIN_CODE             Wspr
    FORMATS                 VST3
    PRODUCT_NAME            "WSS ProScope"
    VST3_CATEGORIES         Fx Analyzer
    IS_SYNTH                FALSE
    NEEDS_MIDI_INPUT        FALSE
    NEEDS_MIDI_OUTPUT       FALSE
    IS_MIDI_EFFECT          FALSE
    EDITOR_WANTS_KEYBOARD_FOCUS FALSE
    COPY_PLUGIN_AFTER_BUILD FALSE)

target_sources(WSSProScope PRIVATE
    Source/PluginProcessor.cpp
    Source/PluginEditor.cpp)

target_compile_definitions(WSSProScope PUBLIC
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_VST3_CAN_REPLACE_VST2=0
    JUCE_DISPLAY_SPLASH_SCREEN=0
    JUCE_REPORT_APP_USAGE=0)

target_link_libraries(WSSProScope
    PRIVATE
        ProScopeAssets
        juce::juce_audio_utils
        juce::juce_dsp
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_warning_flags)
