cmake_minimum_required(VERSION 3.22)
project(InsomniaStudio VERSION 1.2.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_POSITION_INDEPENDENT_CODE ON)

# Windows: link the C++ runtime statically so the plugin runs without installing the
# Visual C++ redistributable.
if(MSVC)
    set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
endif()

option(INSOMNIA_BUILD_TESTS "Build the DSP / state test program" OFF)
option(INSOMNIA_MINIMAL_LINUX "Linux only: build without Xrandr/Xinerama/Xcursor (for stripped-down build machines)" OFF)
set(JUCE_DIR "" CACHE PATH "Path to a JUCE 8 checkout. Leave empty to download JUCE automatically.")

# ---- JUCE ---------------------------------------------------------------------
if(JUCE_DIR AND EXISTS "${JUCE_DIR}/CMakeLists.txt")
    add_subdirectory("${JUCE_DIR}" juce_build)
else()
    include(FetchContent)
    FetchContent_Declare(juce
        GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
        GIT_TAG 8.0.8
        GIT_SHALLOW ON)
    FetchContent_MakeAvailable(juce)
endif()

# ---- The plugin -----------------------------------------------------------------
juce_add_plugin(InsomniaStudio
    COMPANY_NAME "Insomnia"
    PRODUCT_NAME "Insomnia Studio"
    BUNDLE_ID com.insomnia.studio
    PLUGIN_MANUFACTURER_CODE Insm
    PLUGIN_CODE Ins1
    FORMATS VST3
    VST3_CATEGORIES Fx
    IS_SYNTH FALSE
    NEEDS_MIDI_INPUT FALSE
    NEEDS_MIDI_OUTPUT FALSE
    COPY_PLUGIN_AFTER_BUILD FALSE)

target_sources(InsomniaStudio PRIVATE
    Source/PluginProcessor.cpp
    Source/PresetManager.cpp
    Source/Converter.cpp
    Source/PluginEditor.cpp)

target_compile_definitions(InsomniaStudio PUBLIC
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_VST3_CAN_REPLACE_VST2=0
    JUCE_DISPLAY_SPLASH_SCREEN=0)

# Hosts (FL Studio included) must not be blocked by modal loops inside a plugin.
target_compile_definitions(InsomniaStudio PRIVATE JUCE_MODAL_LOOPS_PERMITTED=0)

if(UNIX AND NOT APPLE AND INSOMNIA_MINIMAL_LINUX)
    target_compile_definitions(InsomniaStudio PUBLIC JUCE_USE_XRANDR=0 JUCE_USE_XINERAMA=0 JUCE_USE_XCURSOR=0)
endif()

target_include_directories(InsomniaStudio PUBLIC Source)

# Interface font (Barlow Condensed, SIL Open Font Licence - see Resources/Fonts/OFL.txt) is
# embedded in the plug-in, so the look is the same on every computer.
juce_add_binary_data(InsomniaFonts
    NAMESPACE InsFontData
    HEADER_NAME InsFontData.h
    SOURCES
        Resources/Fonts/BarlowCondensed-SemiBold.ttf
        Resources/Fonts/BarlowCondensed-Medium.ttf)
set_target_properties(InsomniaFonts PROPERTIES POSITION_INDEPENDENT_CODE ON)

if(MSVC)
    target_compile_options(InsomniaStudio PRIVATE /utf-8)
endif()

target_link_libraries(InsomniaStudio
    PRIVATE
        juce::juce_audio_processors
        juce::juce_audio_formats
        juce::juce_dsp
        juce::juce_gui_basics
    PUBLIC
        InsomniaFonts
        juce::juce_recommended_config_flags
        juce::juce_recommended_lto_flags)

# ---- Optional tests ---------------------------------------------------------------
if(INSOMNIA_BUILD_TESTS)
    juce_add_console_app(InsomniaTests PRODUCT_NAME "InsomniaTests")
    target_sources(InsomniaTests PRIVATE Tests/Tests.cpp)
    target_compile_definitions(InsomniaTests PRIVATE JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0)
    target_link_libraries(InsomniaTests PRIVATE
        InsomniaStudio
        juce::juce_audio_processors
        juce::juce_audio_formats
        juce::juce_dsp
        juce::juce_events
        juce::juce_gui_basics
        juce::juce_recommended_config_flags)
endif()

if(INSOMNIA_BUILD_TESTS)
    juce_add_console_app(InsomniaSnapshot PRODUCT_NAME "InsomniaSnapshot")
    target_sources(InsomniaSnapshot PRIVATE Tests/Snapshot.cpp)
    target_compile_definitions(InsomniaSnapshot PRIVATE JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_MODAL_LOOPS_PERMITTED=1)
    target_link_libraries(InsomniaSnapshot PRIVATE
        InsomniaStudio
        juce::juce_audio_processors
        juce::juce_audio_formats
        juce::juce_dsp
        juce::juce_events
        juce::juce_gui_basics
        juce::juce_recommended_config_flags)
endif()
