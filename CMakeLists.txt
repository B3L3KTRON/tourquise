cmake_minimum_required(VERSION 3.22)

# Must be set BEFORE project(): otherwise CMake silently uses the build
# machine's macOS version as the minimum (the app would not open on older Macs).
set(CMAKE_OSX_DEPLOYMENT_TARGET "12.0" CACHE STRING "Minimum macOS version")
# Universal binary (Apple Silicon + Intel) unless the caller overrides it.
if(NOT CMAKE_OSX_ARCHITECTURES)
    set(CMAKE_OSX_ARCHITECTURES "arm64;x86_64" CACHE STRING "macOS architectures")
endif()

project(TORQUISE VERSION 0.3.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# ---------------------------------------------------------------------------
# JUCE: use a local checkout if TORQUISE_JUCE_PATH is given, else fetch it.
# ---------------------------------------------------------------------------
set(TORQUISE_JUCE_PATH "" CACHE PATH "Path to a local JUCE checkout (optional)")
if(TORQUISE_JUCE_PATH)
    add_subdirectory(${TORQUISE_JUCE_PATH} JUCE)
else()
    include(FetchContent)
    FetchContent_Declare(JUCE
        GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
        GIT_TAG 8.0.4
        GIT_SHALLOW ON)
    FetchContent_MakeAvailable(JUCE)
endif()

# AU only exists on macOS.
set(TORQUISE_FORMATS Standalone VST3)
if(APPLE)
    list(APPEND TORQUISE_FORMATS AU)
endif()

juce_add_plugin(Torquise
    PRODUCT_NAME "TORQUISE"
    COMPANY_NAME "B3L3KTRON"
    BUNDLE_ID "com.b3l3ktron.torquise"
    PLUGIN_MANUFACTURER_CODE B3lk
    PLUGIN_CODE Torq
    FORMATS ${TORQUISE_FORMATS}
    ICON_BIG "${CMAKE_CURRENT_SOURCE_DIR}/Resources/logo/torquise_icon_app.svg"
    IS_SYNTH FALSE
    NEEDS_MIDI_INPUT TRUE
    NEEDS_MIDI_OUTPUT TRUE
    IS_MIDI_EFFECT FALSE
    EDITOR_WANTS_KEYBOARD_FOCUS TRUE
    MICROPHONE_PERMISSION_ENABLED TRUE
    MICROPHONE_PERMISSION_TEXT "TORQUISE uses the audio input for the Ext In granular mode and live recording."
    COPY_PLUGIN_AFTER_BUILD FALSE)

juce_generate_juce_header(Torquise)

juce_add_binary_data(TorquiseData SOURCES
    Resources/logo/torquise_wordmark_plain.svg
    Resources/logo/torquise_icon_app.svg)

target_sources(Torquise PRIVATE
    Source/PluginProcessor.cpp
    Source/PluginEditor.cpp
    Source/Core/Parameters.cpp
    Source/Core/Transport.cpp
    Source/Core/PatternStore.cpp
    Source/Engine/LoopTrack.cpp
    Source/Engine/SampleLibrary.cpp
    Source/Engine/SliceDetector.cpp
    Source/Engine/RcySlicer.cpp
    Source/Engine/DrumMachine.cpp
    Source/UI/TorquiseLookAndFeel.cpp
    Source/UI/Widgets.cpp
    Source/UI/MainView.cpp
    Source/UI/Modules/SourceModules.cpp
    Source/UI/Modules/MasterModules.cpp
    Source/UI/Modules/SequencerModules.cpp)


target_include_directories(Torquise PRIVATE Source)

target_compile_definitions(Torquise PUBLIC
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_VST3_CAN_REPLACE_VST2=0
    JUCE_DISPLAY_SPLASH_SCREEN=0
    JUCE_REPORT_APP_USAGE=0
    JUCE_APPLICATION_NAME_STRING="$<TARGET_PROPERTY:Torquise,JUCE_PRODUCT_NAME>"
    JUCE_APPLICATION_VERSION_STRING="$<TARGET_PROPERTY:Torquise,JUCE_VERSION>")

target_link_libraries(Torquise
    PRIVATE
        TorquiseData
        juce::juce_audio_utils
        juce::juce_audio_formats
        juce::juce_dsp
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_lto_flags
        juce::juce_recommended_warning_flags)

# ---------------------------------------------------------------------------
# Offline engine tests: cmake -DTORQUISE_BUILD_TESTS=ON, then run TorquiseTests
# ---------------------------------------------------------------------------
option(TORQUISE_BUILD_TESTS "Build the offline engine tests" OFF)
if(TORQUISE_BUILD_TESTS)
    juce_add_console_app(TorquiseTests PRODUCT_NAME "TorquiseTests")
    get_target_property(TORQUISE_SOURCES Torquise SOURCES)
    list(FILTER TORQUISE_SOURCES INCLUDE REGEX "^Source/")
    target_sources(TorquiseTests PRIVATE Tests/EngineTests.cpp ${TORQUISE_SOURCES})
    target_include_directories(TorquiseTests PRIVATE Source)
    target_compile_definitions(TorquiseTests PRIVATE
        JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0
        JucePlugin_VersionString="${PROJECT_VERSION}")
    target_link_libraries(TorquiseTests PRIVATE
        TorquiseData juce::juce_audio_utils juce::juce_audio_formats juce::juce_dsp
        juce::juce_recommended_config_flags)
    juce_generate_juce_header(TorquiseTests)
endif()
