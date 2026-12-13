cmake_minimum_required(VERSION 3.22)

project(SwellVocalCheck VERSION 0.2.0 LANGUAGES C CXX)

# Windows: MSVC runtime linked statically (no VCRUNTIME140 / MSVCP140 DLL needed on the user's PC).
# Set before JUCE and Monocypher are added, so every target inherits it (policy CMP0091 is NEW with CMake >= 3.15).
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_OSX_DEPLOYMENT_TARGET "11.0" CACHE STRING "")
if(NOT CMAKE_OSX_ARCHITECTURES)
    set(CMAKE_OSX_ARCHITECTURES "arm64" CACHE STRING "" FORCE)
endif()

# JUCE 8.0.10: third_party/JUCE when present (on this machine, a link to the copy used by Swell Balance),
# otherwise fetched from GitHub.
set(SWELL_JUCE_DIR "${CMAKE_CURRENT_SOURCE_DIR}/third_party/JUCE" CACHE PATH "JUCE source folder")
if(EXISTS "${SWELL_JUCE_DIR}/CMakeLists.txt")
    add_subdirectory(${SWELL_JUCE_DIR} ${CMAKE_BINARY_DIR}/JUCE)
else()
    include(FetchContent)
    FetchContent_Declare(JUCE GIT_REPOSITORY https://github.com/juce-framework/JUCE.git GIT_TAG 8.0.10 GIT_SHALLOW TRUE)
    FetchContent_MakeAvailable(JUCE)
endif()

# Monocypher: Ed25519 check of Swell licence files (shared module Source/Licence).
include(FetchContent)
set(SWELL_LOCAL_MONOCYPHER "${CMAKE_CURRENT_SOURCE_DIR}/../Swell-Stereo-Spatial/build/_deps/monocypher-src")
if(NOT DEFINED FETCHCONTENT_SOURCE_DIR_MONOCYPHER AND EXISTS "${SWELL_LOCAL_MONOCYPHER}/src/monocypher.c")
    set(FETCHCONTENT_SOURCE_DIR_MONOCYPHER "${SWELL_LOCAL_MONOCYPHER}")
endif()
FetchContent_Declare(monocypher GIT_REPOSITORY https://github.com/LoupVaillant/Monocypher.git GIT_TAG 4.0.3 GIT_SHALLOW TRUE SOURCE_SUBDIR none)
FetchContent_MakeAvailable(monocypher)
add_library(monocypher STATIC "${monocypher_SOURCE_DIR}/src/monocypher.c" "${monocypher_SOURCE_DIR}/src/optional/monocypher-ed25519.c")
target_include_directories(monocypher PUBLIC "${monocypher_SOURCE_DIR}/src" "${monocypher_SOURCE_DIR}/src/optional")
set_target_properties(monocypher PROPERTIES POSITION_INDEPENDENT_CODE ON)

if(APPLE)
    set(SWELL_FORMATS VST3 AU)
else()
    set(SWELL_FORMATS VST3)
endif()
option(SWELL_COPY_AFTER_BUILD "Copy the plugin to the system plug-in folders after building" ON)
option(SWELL_BUILD_TESTS "Build engine / host tests and the UI snapshot tool" ON)

set(SWELL_ENGINE_SOURCES
    Source/engine/VocalEngine.cpp
    Source/engine/Reference.cpp
    Source/engine/Judge.cpp)

set(SWELL_APP_SOURCES
    Source/PluginProcessor.cpp
    Source/PluginEditor.cpp
    Source/ui/Rows.cpp
    Source/ui/History.cpp
    Source/ui/Overlays.cpp
    Source/ui/UiPrefs.cpp
    Source/Licence/SwellLicence.cpp)

juce_add_binary_data(SwellVocalCheckAssets SOURCES Resources/swell_mark.png)

juce_add_plugin(SwellVocalCheck
    COMPANY_NAME "Swell Audio"
    COMPANY_WEBSITE "https://swell-audio.fr"
    BUNDLE_ID "fr.swell-audio.vocalcheck"
    PLUGIN_MANUFACTURER_CODE Swel
    PLUGIN_CODE Svck
    PRODUCT_NAME "Swell Vocal Check"
    DESCRIPTION "Real-time lead vocal check against reference vocals"
    FORMATS ${SWELL_FORMATS}
    IS_SYNTH FALSE
    NEEDS_MIDI_INPUT FALSE
    NEEDS_MIDI_OUTPUT FALSE
    IS_MIDI_EFFECT FALSE
    EDITOR_WANTS_KEYBOARD_FOCUS TRUE
    VST3_CATEGORIES Fx Analyzer
    AU_MAIN_TYPE kAudioUnitType_Effect
    COPY_PLUGIN_AFTER_BUILD ${SWELL_COPY_AFTER_BUILD})

target_sources(SwellVocalCheck PRIVATE ${SWELL_ENGINE_SOURCES} ${SWELL_APP_SOURCES})
target_include_directories(SwellVocalCheck PRIVATE Source)
target_compile_definitions(SwellVocalCheck PUBLIC
    JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_VST3_CAN_REPLACE_VST2=0 JUCE_DISPLAY_SPLASH_SCREEN=0)
if(MSVC)
    target_compile_options(SwellVocalCheck PRIVATE /utf-8)   # UTF-8 interface texts (SwellLang.h)
endif()
target_link_libraries(SwellVocalCheck
    PRIVATE SwellVocalCheckAssets monocypher juce::juce_cryptography juce::juce_audio_utils juce::juce_audio_formats juce::juce_dsp
    PUBLIC juce::juce_recommended_config_flags juce::juce_recommended_lto_flags juce::juce_recommended_warning_flags)

if(SWELL_BUILD_TESTS)
    set(SWELL_TEST_DEFS JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_MODAL_LOOPS_PERMITTED=1
        JucePlugin_Name="Swell Vocal Check" JucePlugin_VersionString="${PROJECT_VERSION}")

    # measurement engine on a real take and controlled variants, processor pass-through, state recall
    juce_add_console_app(SwellVocalCheckTests PRODUCT_NAME "SwellVocalCheckTests")
    target_sources(SwellVocalCheckTests PRIVATE tests/EngineTests.cpp ${SWELL_ENGINE_SOURCES} ${SWELL_APP_SOURCES})
    target_include_directories(SwellVocalCheckTests PRIVATE Source)
    target_compile_definitions(SwellVocalCheckTests PRIVATE ${SWELL_TEST_DEFS})
    target_link_libraries(SwellVocalCheckTests PRIVATE SwellVocalCheckAssets monocypher juce::juce_cryptography juce::juce_audio_utils juce::juce_audio_formats juce::juce_dsp
        PUBLIC juce::juce_recommended_config_flags)

    # UI captures with audio playing
    juce_add_console_app(SwellVocalCheckUISnapshot PRODUCT_NAME "SwellVocalCheckUISnapshot")
    target_sources(SwellVocalCheckUISnapshot PRIVATE tests/UISnapshot.cpp ${SWELL_ENGINE_SOURCES} ${SWELL_APP_SOURCES})
    target_include_directories(SwellVocalCheckUISnapshot PRIVATE Source)
    target_compile_definitions(SwellVocalCheckUISnapshot PRIVATE ${SWELL_TEST_DEFS})
    target_link_libraries(SwellVocalCheckUISnapshot PRIVATE SwellVocalCheckAssets monocypher juce::juce_cryptography juce::juce_audio_utils juce::juce_audio_formats juce::juce_dsp
        PUBLIC juce::juce_recommended_config_flags)

    # builds reference panels (measures only) from a manifest of audio files
    juce_add_console_app(SwellVocalCheckRefTool PRODUCT_NAME "SwellVocalCheckRefTool")
    target_sources(SwellVocalCheckRefTool PRIVATE tests/RefTool.cpp ${SWELL_ENGINE_SOURCES})
    target_include_directories(SwellVocalCheckRefTool PRIVATE Source)
    target_compile_definitions(SwellVocalCheckRefTool PRIVATE ${SWELL_TEST_DEFS})
    target_link_libraries(SwellVocalCheckRefTool PRIVATE juce::juce_audio_formats juce::juce_dsp juce::juce_data_structures
        PUBLIC juce::juce_recommended_config_flags)

    if(MSVC)
        foreach(t SwellVocalCheckTests SwellVocalCheckUISnapshot SwellVocalCheckRefTool)
            target_compile_options(${t} PRIVATE /utf-8)
        endforeach()
    endif()

    if(APPLE)
        # built VST3 + AU binaries in a host: bit-exact pass-through, state recall
        juce_add_console_app(SwellVocalCheckHostTest PRODUCT_NAME "SwellVocalCheckHostTest")
        target_sources(SwellVocalCheckHostTest PRIVATE tests/HostTest.cpp)
        target_compile_definitions(SwellVocalCheckHostTest PRIVATE JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_PLUGINHOST_VST3=1 JUCE_PLUGINHOST_AU=1 JUCE_MODAL_LOOPS_PERMITTED=1)
        target_link_libraries(SwellVocalCheckHostTest PRIVATE juce::juce_audio_processors juce::juce_audio_formats "-framework CoreAudioKit"
            PUBLIC juce::juce_recommended_config_flags)
    endif()
endif()
