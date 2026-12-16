# M1CR0 · SWTD AUDIO – microtuning for every synth.
# The plugin (VST3, AU on the Mac, LV2 on Linux) and the standalone app, with JUCE 8.
#   cmake -B build -DCMAKE_BUILD_TYPE=Release && cmake --build build --config Release
cmake_minimum_required (VERSION 3.22)

if (APPLE)
    set (CMAKE_OSX_DEPLOYMENT_TARGET "11.0" CACHE STRING "Minimum macOS version")
endif()
if (MSVC)
    set (CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
endif()

project (M1CR0 VERSION 1.1.1 LANGUAGES C CXX)

set (CMAKE_CXX_STANDARD 20)
set (CMAKE_CXX_STANDARD_REQUIRED ON)

# ---------------------------------------------------------------------------
# Core: plain C++, no JUCE. Scales, Scala files, MIDI Tuning SysEx, pitch-bend retuning.
# ---------------------------------------------------------------------------
add_library (m1cr0_core STATIC core/Tuning.cpp core/Retune.cpp)
target_include_directories (m1cr0_core PUBLIC core)
set_target_properties (m1cr0_core PROPERTIES POSITION_INDEPENDENT_CODE ON)

option (M1CR0_BUILD_TESTS "Build core tests" ON)
if (M1CR0_BUILD_TESTS)
    enable_testing()
    add_executable (CoreTests tests/CoreTests.cpp)
    target_link_libraries (CoreTests PRIVATE m1cr0_core)
    add_test (NAME CoreTests COMMAND CoreTests)
endif()

option (M1CR0_BUILD_PLUGIN "Build the JUCE plugin" ON)
if (NOT M1CR0_BUILD_PLUGIN)
    return()
endif()

# ---------------------------------------------------------------------------
# JUCE: ./JUCE, -DSWTD_JUCE_PATH=..., or the pinned version from GitHub.
# ---------------------------------------------------------------------------
if (EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/JUCE/CMakeLists.txt")
    add_subdirectory (JUCE)
elseif (DEFINED SWTD_JUCE_PATH)
    add_subdirectory ("${SWTD_JUCE_PATH}" JUCE)
else()
    include (FetchContent)
    FetchContent_Declare (JUCE
        GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
        GIT_TAG 8.0.10
        GIT_SHALLOW ON)
    FetchContent_MakeAvailable (JUCE)
endif()

set (M1CR0_FORMATS VST3 Standalone)
if (APPLE)
    list (APPEND M1CR0_FORMATS AU)
endif()
if (CMAKE_SYSTEM_NAME STREQUAL "Linux")
    list (APPEND M1CR0_FORMATS LV2)
endif()

juce_add_plugin (M1CR0
    PRODUCT_NAME "M1CR0"
    COMPANY_NAME "SWTD AUDIO"
    BUNDLE_ID "com.swtdaudio.m1cr0"
    LV2URI "https://github.com/swtdr34mz-afk/M1CR0"
    PLUGIN_MANUFACTURER_CODE Swtd
    PLUGIN_CODE M1c0
    FORMATS ${M1CR0_FORMATS}
    VERSION ${PROJECT_VERSION}
    ICON_BIG "${CMAKE_CURRENT_SOURCE_DIR}/resources/icon.png"
    IS_SYNTH TRUE
    NEEDS_MIDI_INPUT TRUE
    NEEDS_MIDI_OUTPUT TRUE
    IS_MIDI_EFFECT FALSE
    EDITOR_WANTS_KEYBOARD_FOCUS FALSE
    COPY_PLUGIN_AFTER_BUILD FALSE
    VST3_CATEGORIES Instrument Tools
    AU_MAIN_TYPE kAudioUnitType_MusicDevice
    MICROPHONE_PERMISSION_ENABLED FALSE
    HARDENED_RUNTIME_ENABLED FALSE)

juce_add_binary_data (M1CR0Data SOURCES
    resources/fonts/FiraSans-Regular.ttf
    resources/fonts/FiraSans-SemiBold.ttf
    resources/fonts/FiraSans-Bold.ttf
    resources/fonts/DejaVuSansMono.ttf)
set_target_properties (M1CR0Data PROPERTIES POSITION_INDEPENDENT_CODE ON)

target_sources (M1CR0 PRIVATE
    app/Processor.cpp
    app/Editor.cpp
    app/Widgets.cpp
    third_party/MTS-ESP/Master/libMTSMaster.cpp)

target_include_directories (M1CR0 PRIVATE app swtd-core third_party/MTS-ESP/Master)

target_compile_definitions (M1CR0 PUBLIC
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_VST3_CAN_REPLACE_VST2=0
    JUCE_DISPLAY_SPLASH_SCREEN=0)

option (M1CR0_SELFTEST "Test builds only: UI scale from the environment" OFF)
if (M1CR0_SELFTEST)
    target_compile_definitions (M1CR0 PUBLIC M1CR0_SELFTEST=1)
endif()

# Local test builds on machines without every Linux dev package.
option (M1CR0_MINIMAL_LINUX "No ALSA/JACK/Xrandr/Xinerama/Xcursor (local tests only)" OFF)
if (M1CR0_MINIMAL_LINUX)
    target_compile_definitions (M1CR0 PUBLIC JUCE_ALSA=0 JUCE_JACK=0 JUCE_USE_XRANDR=0 JUCE_USE_XINERAMA=0 JUCE_USE_XCURSOR=0)
endif()

target_link_libraries (M1CR0
    PRIVATE
        m1cr0_core
        M1CR0Data
        juce::juce_audio_utils
        juce::juce_audio_processors
        juce::juce_audio_devices
        ${CMAKE_DL_LIBS}
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_lto_flags
        juce::juce_recommended_warning_flags)

# Test builds: the processor driven like a DAW would.
if (M1CR0_SELFTEST)
    juce_add_console_app (ProcessorTest PRODUCT_NAME "ProcessorTest")
    target_sources (ProcessorTest PRIVATE tests/ProcessorTest.cpp)
    target_link_libraries (ProcessorTest PRIVATE M1CR0)
    get_target_property (_juce_mods juce::juce_core INTERFACE_INCLUDE_DIRECTORIES)
    target_include_directories (ProcessorTest PRIVATE app core third_party/MTS-ESP/Master ${_juce_mods})
    target_compile_definitions (ProcessorTest PRIVATE JUCE_GLOBAL_MODULE_SETTINGS_INCLUDED=1 JUCE_MODULE_AVAILABLE_juce_audio_basics=1
        JUCE_MODULE_AVAILABLE_juce_audio_devices=1 JUCE_MODULE_AVAILABLE_juce_audio_processors=1 JUCE_MODULE_AVAILABLE_juce_events=1
        JUCE_MODULE_AVAILABLE_juce_gui_basics=1 JUCE_MODULE_AVAILABLE_juce_graphics=1 JUCE_MODULE_AVAILABLE_juce_data_structures=1
        JUCE_MODULE_AVAILABLE_juce_core=1 JUCE_MODULE_AVAILABLE_juce_gui_extra=1 JUCE_MODULE_AVAILABLE_juce_audio_utils=1
        JUCE_MODULE_AVAILABLE_juce_audio_formats=1 JUCE_STANDALONE_APPLICATION=0)
    add_test (NAME ProcessorTest COMMAND ProcessorTest)
    juce_add_console_app (M1CR0Snapshot PRODUCT_NAME "M1CR0Snapshot")
    target_sources (M1CR0Snapshot PRIVATE tests/Snapshot.cpp)
    target_link_libraries (M1CR0Snapshot PRIVATE M1CR0)
    target_include_directories (M1CR0Snapshot PRIVATE app core third_party/MTS-ESP/Master ${_juce_mods})
    get_target_property (_snap_defs ProcessorTest COMPILE_DEFINITIONS)
    target_compile_definitions (M1CR0Snapshot PRIVATE ${_snap_defs})
endif()
