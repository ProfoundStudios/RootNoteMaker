cmake_minimum_required(VERSION 3.22)

# Windows: link the C++ runtime statically, so the plugin loads on machines
# without the Visual C++ Redistributable installed (a DAW silently skips a
# plugin whose DLL dependencies are missing).
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")

project(RootNoteMaker VERSION 0.2.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
if(APPLE)
    set(CMAKE_OSX_DEPLOYMENT_TARGET "10.13" CACHE STRING "")
    set(CMAKE_OSX_ARCHITECTURES "arm64;x86_64" CACHE STRING "")
endif()

# JUCE: pass -DJUCE_DIR=/path/to/JUCE, or let CMake download it.
set(JUCE_DIR "" CACHE PATH "Path to a JUCE checkout")
if(JUCE_DIR)
    add_subdirectory(${JUCE_DIR} JUCE)
else()
    include(FetchContent)
    FetchContent_Declare(JUCE
        GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
        GIT_TAG 8.0.4
        GIT_SHALLOW TRUE)
    FetchContent_MakeAvailable(JUCE)
endif()

# ---- Theory, generator, sequencer and piano (no JUCE) ------------------------
add_library(RootNoteMakerCore STATIC
    Source/core/Theory.cpp
    Source/core/Generator.cpp
    Source/core/PianoSynth.cpp
    Source/core/Harmonizer.cpp
    Source/core/Song.cpp)
target_include_directories(RootNoteMakerCore PUBLIC Source/core)
set_target_properties(RootNoteMakerCore PROPERTIES POSITION_INDEPENDENT_CODE ON)

# ---- Plugin ------------------------------------------------------------------
juce_add_plugin(RootNoteMaker
    COMPANY_NAME "FL Tools"
    BUNDLE_ID "com.fltools.rootnotemaker"
    PLUGIN_MANUFACTURER_CODE Fltl
    PLUGIN_CODE RtNm
    FORMATS VST3 Standalone
    PRODUCT_NAME "RootNoteMaker"
    IS_SYNTH TRUE
    NEEDS_MIDI_INPUT TRUE
    NEEDS_MIDI_OUTPUT TRUE
    IS_MIDI_EFFECT FALSE
    EDITOR_WANTS_KEYBOARD_FOCUS TRUE
    COPY_PLUGIN_AFTER_BUILD FALSE
    VST3_CATEGORIES Instrument Generator)

target_sources(RootNoteMaker PRIVATE
    Source/PluginProcessor.cpp
    Source/PluginEditor.cpp)

target_compile_definitions(RootNoteMaker PUBLIC
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_VST3_CAN_REPLACE_VST2=0
    JUCE_MODAL_LOOPS_PERMITTED=1
    JUCE_DISPLAY_SPLASH_SCREEN=0
    JUCE_VST3_EMULATE_MIDI_CC_WITH_PARAMETERS=0)

target_link_libraries(RootNoteMaker
    PRIVATE
        RootNoteMakerCore
        juce::juce_audio_utils
        juce::juce_dsp
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_lto_flags
        juce::juce_recommended_warning_flags)

# ---- Tests -------------------------------------------------------------------
enable_testing()
add_executable(RootNoteMakerCoreTests tests/core_tests.cpp)
target_link_libraries(RootNoteMakerCoreTests PRIVATE RootNoteMakerCore)
add_test(NAME core COMMAND RootNoteMakerCoreTests)

option(RNM_HOST_TEST "Build the VST3 host test and the in-process workflow test" ON)
if(RNM_HOST_TEST)
    # Loads the built VST3 like a DAW: scan, parameters, editor, playback, state.
    juce_add_console_app(RootNoteMakerHostTest PRODUCT_NAME "RootNoteMakerHostTest")
    target_sources(RootNoteMakerHostTest PRIVATE tests/host_test.cpp)
    target_compile_definitions(RootNoteMakerHostTest PRIVATE
        JUCE_PLUGINHOST_VST3=1 JUCE_MODAL_LOOPS_PERMITTED=1 JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0)
    target_link_libraries(RootNoteMakerHostTest PRIVATE
        juce::juce_audio_processors juce::juce_gui_basics
        juce::juce_recommended_config_flags)
    add_dependencies(RootNoteMakerHostTest RootNoteMaker_VST3)

    # Drives the processor and editor in-process: enter roots with the mouse,
    # generate, edit, play in sync, export MIDI, save and reload.
    juce_add_console_app(RootNoteMakerWorkflowTest PRODUCT_NAME "RootNoteMakerWorkflowTest")
    target_sources(RootNoteMakerWorkflowTest PRIVATE tests/workflow_test.cpp)
    target_include_directories(RootNoteMakerWorkflowTest PRIVATE $<TARGET_PROPERTY:RootNoteMaker,INCLUDE_DIRECTORIES>)
    target_compile_definitions(RootNoteMakerWorkflowTest PRIVATE $<TARGET_PROPERTY:RootNoteMaker,COMPILE_DEFINITIONS>)
    target_link_libraries(RootNoteMakerWorkflowTest PRIVATE RootNoteMaker)
endif()
