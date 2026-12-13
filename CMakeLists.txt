cmake_minimum_required(VERSION 3.22)

set(CMAKE_POLICY_DEFAULT_CMP0091 NEW)
cmake_policy(SET CMP0091 NEW)

project(Combwarp VERSION 1.0.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

if(MSVC)
    set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
endif()

if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
    set(CMAKE_BUILD_TYPE Release CACHE STRING "" FORCE)
endif()

# ---------------------------------------------------------------------------
# JUCE
# ---------------------------------------------------------------------------
set(COMBWARP_JUCE_PATH "" CACHE PATH "Path to an existing JUCE checkout (optional)")

if(COMBWARP_JUCE_PATH)
    message(STATUS "${PROJECT_NAME}: using local JUCE at ${COMBWARP_JUCE_PATH}")
    add_subdirectory(${COMBWARP_JUCE_PATH} ${CMAKE_BINARY_DIR}/JUCE EXCLUDE_FROM_ALL)
else()
    include(FetchContent)
    FetchContent_Declare(JUCE
        GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
        GIT_TAG        8.0.15
        GIT_SHALLOW    TRUE)
    FetchContent_MakeAvailable(JUCE)
endif()

# ---------------------------------------------------------------------------
# Plugin
# ---------------------------------------------------------------------------
# On macOS / Linux the plugin folder is in your home directory, so copying the
# finished plugin there after each build is harmless. On Windows it lives in
# Program Files: copying there needs Administrator rights and would make the
# whole build fail without them, so build_windows.bat installs it instead.
if(WIN32)
    set(COMBWARP_COPY_DEFAULT OFF)
else()
    set(COMBWARP_COPY_DEFAULT ON)
endif()
option(COMBWARP_COPY_AFTER_BUILD "Copy the built plugin into the system plugin folder" ${COMBWARP_COPY_DEFAULT})

juce_add_plugin(Combwarp
    COMPANY_NAME                "Iwolski Audio"
    COMPANY_WEBSITE             "https://github.com/iwolski99/VST3-Plugin-Template"
    BUNDLE_ID                   "com.iwolskiaudio.combwarp"
    PLUGIN_MANUFACTURER_CODE    Iwol
    PLUGIN_CODE                 Cwrp
    FORMATS                     VST3 Standalone
    PRODUCT_NAME                "Combwarp"
    DESCRIPTION                 "Comb / phaser / frequency-shift filter with FX and LFOs"
    IS_SYNTH                    FALSE
    NEEDS_MIDI_INPUT            TRUE
    NEEDS_MIDI_OUTPUT           FALSE
    IS_MIDI_EFFECT              FALSE
    EDITOR_WANTS_KEYBOARD_FOCUS FALSE
    COPY_PLUGIN_AFTER_BUILD     ${COMBWARP_COPY_AFTER_BUILD}
    NEEDS_CURL                  FALSE
    NEEDS_WEB_BROWSER           FALSE
    VST3_CATEGORIES             Fx Filter Modulation
    VST3_AUTO_MANIFEST          TRUE)

set(COMBWARP_SOURCES
    Source/PluginProcessor.cpp
    Source/PluginEditor.cpp
    Source/Params/Params.cpp
    Source/DSP/CombEngine.cpp
    Source/DSP/FxModules.cpp
    Source/DSP/Modulation.cpp
    Source/Presets/PresetManager.cpp
    Source/GUI/CwLookAndFeel.cpp
    Source/GUI/Controls.cpp
    Source/GUI/Spectrogram.cpp
    Source/GUI/Header.cpp
    Source/GUI/MainPage.cpp
    Source/GUI/FxPage.cpp
    Source/GUI/LfoSection.cpp)

target_sources(Combwarp PRIVATE ${COMBWARP_SOURCES})
target_include_directories(Combwarp PRIVATE Source)

target_compile_definitions(Combwarp PUBLIC
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_VST3_CAN_REPLACE_VST2=0
    JUCE_DISPLAY_SPLASH_SCREEN=0
    JUCE_REPORT_APP_USAGE=0
    JUCE_STRICT_REFCOUNTEDPOINTER=1
    JUCE_MODAL_LOOPS_PERMITTED=0)

target_link_libraries(Combwarp PRIVATE
    juce::juce_audio_utils
    juce::juce_dsp
    juce::juce_audio_formats
    juce::juce_audio_processors
    juce::juce_gui_basics
    juce::juce_gui_extra
    PUBLIC
    juce::juce_recommended_config_flags
    juce::juce_recommended_lto_flags
    juce::juce_recommended_warning_flags)

if(MSVC)
    target_compile_options(Combwarp PRIVATE $<$<CONFIG:Release>:/O2 /Oi /Ot>)
else()
    target_compile_options(Combwarp PRIVATE $<$<CONFIG:Release>:-O3>)
endif()

# ---------------------------------------------------------------------------
# Tests
# ---------------------------------------------------------------------------
option(COMBWARP_BUILD_TESTS "Build engine and lifecycle tests" OFF)
option(TEMPLATE_BUILD_TESTS "Alias for COMBWARP_BUILD_TESTS" OFF)
option(COMBWARP_SANITIZE "Build tests with AddressSanitizer + UBSan" OFF)
option(TEMPLATE_SANITIZE "Alias for COMBWARP_SANITIZE" OFF)

if(TEMPLATE_BUILD_TESTS)
    set(COMBWARP_BUILD_TESTS ON)
endif()
if(TEMPLATE_SANITIZE)
    set(COMBWARP_SANITIZE ON)
endif()

if(COMBWARP_BUILD_TESTS)
    set(COMBWARP_TEST_DEFS
        JUCE_WEB_BROWSER=0
        JUCE_USE_CURL=0
        JUCE_STANDALONE_APPLICATION=1
        JUCE_DISPLAY_SPLASH_SCREEN=0
        JUCE_REPORT_APP_USAGE=0
        JUCE_MODAL_LOOPS_PERMITTED=1)

    foreach(t EngineTest LifecycleTest Screenshot)
        juce_add_console_app(Combwarp${t} PRODUCT_NAME "Combwarp${t}")
        target_sources(Combwarp${t} PRIVATE Tests/${t}.cpp ${COMBWARP_SOURCES})
        target_include_directories(Combwarp${t} PRIVATE Source)
        target_compile_definitions(Combwarp${t} PUBLIC ${COMBWARP_TEST_DEFS})
        target_link_libraries(Combwarp${t} PRIVATE
            juce::juce_audio_utils
            juce::juce_dsp
            juce::juce_audio_processors
            juce::juce_gui_basics
            juce::juce_gui_extra
            PUBLIC
            juce::juce_recommended_config_flags)
        if(COMBWARP_SANITIZE AND NOT MSVC)
            target_compile_options(Combwarp${t} PRIVATE -fsanitize=address,undefined -fno-omit-frame-pointer -g)
            target_link_options(Combwarp${t} PRIVATE -fsanitize=address,undefined)
        endif()
    endforeach()
endif()
