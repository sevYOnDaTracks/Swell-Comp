cmake_minimum_required(VERSION 3.22)

# Runtime MSVC statique : le plugin ne dépend pas de VCRUNTIME140.dll / MSVCP140.dll chez le client.
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")

project(SwellComp VERSION 0.2.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_OSX_DEPLOYMENT_TARGET "11.0" CACHE STRING "")
if(NOT CMAKE_OSX_ARCHITECTURES)
    set(CMAKE_OSX_ARCHITECTURES "arm64" CACHE STRING "" FORCE)
endif()

# JUCE 8.0.10: third_party/JUCE when present (on this machine, a link to the copy used by Swell Balance),
# otherwise fetched from GitHub (CI).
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

option(SWELL_BUILD_TESTS "Build offline / host tests and the UI snapshot tool" ON)

set(SWELL_DSP_SOURCES
    Source/dsp/CompEngine.cpp
    Source/analysis/Analyzer.cpp)

set(SWELL_APP_SOURCES
    Source/PluginProcessor.cpp
    Source/PluginEditor.cpp
    Source/ui/HistoryGraph.cpp
    Source/ui/Panels.cpp
    Source/ui/UiPrefs.cpp
    Source/presets/FactoryPresets.cpp Source/Licence/SwellLicence.cpp)

juce_add_binary_data(SwellCompAssets SOURCES Resources/swell_mark.png)

juce_add_plugin(SwellComp
    COMPANY_NAME "Swell Audio"
    COMPANY_WEBSITE "https://swell-audio.fr"
    BUNDLE_ID "fr.swell-audio.comp"
    PLUGIN_MANUFACTURER_CODE Swel
    PLUGIN_CODE Scmp
    PRODUCT_NAME "Swell Comp"
    DESCRIPTION "All-in-one compressor"
    FORMATS ${SWELL_FORMATS}
    IS_SYNTH FALSE
    NEEDS_MIDI_INPUT FALSE
    NEEDS_MIDI_OUTPUT FALSE
    IS_MIDI_EFFECT FALSE
    EDITOR_WANTS_KEYBOARD_FOCUS TRUE
    VST3_CATEGORIES Fx Dynamics
    AU_MAIN_TYPE kAudioUnitType_Effect
    COPY_PLUGIN_AFTER_BUILD ${SWELL_COPY_AFTER_BUILD})

target_sources(SwellComp PRIVATE ${SWELL_DSP_SOURCES} ${SWELL_APP_SOURCES})
target_include_directories(SwellComp PRIVATE Source)
target_compile_definitions(SwellComp PUBLIC
    JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_VST3_CAN_REPLACE_VST2=0 JUCE_DISPLAY_SPLASH_SCREEN=0)
target_link_libraries(SwellComp
    PRIVATE SwellCompAssets monocypher juce::juce_cryptography juce::juce_audio_utils juce::juce_dsp
    PUBLIC juce::juce_recommended_config_flags juce::juce_recommended_lto_flags juce::juce_recommended_warning_flags)
# Textes de l'interface en UTF-8 (anglais, français, espagnol : Source/SwellLang.h)
if(MSVC)
    target_compile_options(SwellComp PRIVATE /utf-8)
endif()

if(SWELL_BUILD_TESTS)
    set(SWELL_TEST_DEFS JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_MODAL_LOOPS_PERMITTED=1
        JucePlugin_Name="Swell Comp" JucePlugin_VersionString="${PROJECT_VERSION}")

    # DSP, analysis, processor, presets (drives the real processor)
    juce_add_console_app(SwellCompTests PRODUCT_NAME "SwellCompTests")
    target_sources(SwellCompTests PRIVATE tests/OfflineTests.cpp ${SWELL_DSP_SOURCES} ${SWELL_APP_SOURCES})
    target_include_directories(SwellCompTests PRIVATE Source)
    target_compile_definitions(SwellCompTests PRIVATE ${SWELL_TEST_DEFS})
    target_link_libraries(SwellCompTests PRIVATE SwellCompAssets monocypher juce::juce_cryptography juce::juce_audio_utils juce::juce_audio_formats juce::juce_dsp
        PUBLIC juce::juce_recommended_config_flags)

    # UI captures
    juce_add_console_app(SwellCompUISnapshot PRODUCT_NAME "SwellCompUISnapshot")
    target_sources(SwellCompUISnapshot PRIVATE tests/UISnapshot.cpp ${SWELL_DSP_SOURCES} ${SWELL_APP_SOURCES})
    target_include_directories(SwellCompUISnapshot PRIVATE Source)
    target_compile_definitions(SwellCompUISnapshot PRIVATE ${SWELL_TEST_DEFS})
    target_link_libraries(SwellCompUISnapshot PRIVATE SwellCompAssets monocypher juce::juce_cryptography juce::juce_audio_utils juce::juce_audio_formats juce::juce_dsp
        PUBLIC juce::juce_recommended_config_flags)

    if(MSVC)
        target_compile_options(SwellCompTests PRIVATE /utf-8)
        target_compile_options(SwellCompUISnapshot PRIVATE /utf-8)
    endif()

    if(APPLE)
        # Built VST3 + AU binaries in a host
        juce_add_console_app(SwellCompHostTest PRODUCT_NAME "SwellCompHostTest")
        target_sources(SwellCompHostTest PRIVATE tests/HostTest.cpp)
        target_compile_definitions(SwellCompHostTest PRIVATE JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_PLUGINHOST_VST3=1 JUCE_PLUGINHOST_AU=1 JUCE_MODAL_LOOPS_PERMITTED=1)
        target_link_libraries(SwellCompHostTest PRIVATE juce::juce_audio_processors juce::juce_audio_formats "-framework CoreAudioKit"
            PUBLIC juce::juce_recommended_config_flags)
    endif()
endif()
