cmake_minimum_required(VERSION 3.22)

project(RackFlow VERSION 1.0.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

# Locate JUCE: explicit override -> local external/JUCE -> sibling lulz-chorus JUCE
if(DEFINED RACKFLOW_JUCE_DIR AND EXISTS "${RACKFLOW_JUCE_DIR}/CMakeLists.txt")
    set(JUCE_PATH "${RACKFLOW_JUCE_DIR}")
elseif(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/external/JUCE/CMakeLists.txt")
    set(JUCE_PATH "${CMAKE_CURRENT_SOURCE_DIR}/external/JUCE")
elseif(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/../lulz-chorus/external/JUCE/CMakeLists.txt")
    set(JUCE_PATH "${CMAKE_CURRENT_SOURCE_DIR}/../lulz-chorus/external/JUCE")
else()
    message(FATAL_ERROR "JUCE not found. Set -DRACKFLOW_JUCE_DIR=<path to JUCE>.")
endif()

message(STATUS "Using JUCE from: ${JUCE_PATH}")
add_subdirectory("${JUCE_PATH}" "${CMAKE_CURRENT_BINARY_DIR}/external/JUCE")

set(RACKFLOW_COMMON_SOURCES
    Source/model/RackTypes.h
    Source/engine/DryDelayLine.h
    Source/engine/RackSlot.h
    Source/engine/RackSlot.cpp
    Source/engine/PluginCatalog.h
    Source/engine/PluginCatalog.cpp
    Source/engine/HostedWindowManager.h
    Source/engine/HostedWindowManager.cpp
    Source/ui/RackLookAndFeel.h
    Source/ui/LevelMeterComponent.h
    Source/ui/HeaderBarComponent.h
    Source/ui/HeaderBarComponent.cpp
    Source/ui/PluginBrowserComponent.h
    Source/ui/PluginBrowserComponent.cpp
    Source/ui/SlotCardComponent.h
    Source/ui/SlotCardComponent.cpp
    Source/ui/RackListComponent.h
    Source/ui/RackListComponent.cpp
    Source/PluginProcessor.h
    Source/PluginProcessor.cpp
    Source/PluginEditor.h
    Source/PluginEditor.cpp
)

juce_add_plugin(RackFlow
    COMPANY_NAME "RackFlow Audio"
    BUNDLE_ID "com.rackflowaudio.rackflow"
    PLUGIN_MANUFACTURER_CODE RkFl
    PLUGIN_CODE Rkf1
    FORMATS VST3 Standalone
    PRODUCT_NAME "RackFlow"
    IS_SYNTH FALSE
    NEEDS_MIDI_INPUT TRUE
    NEEDS_MIDI_OUTPUT FALSE
    IS_MIDI_EFFECT FALSE
    EDITOR_WANTS_KEYBOARD_FOCUS TRUE
    COPY_PLUGIN_AFTER_BUILD FALSE
)

juce_generate_juce_header(RackFlow)

target_sources(RackFlow
    PRIVATE
        ${RACKFLOW_COMMON_SOURCES}
)

target_include_directories(RackFlow
    PRIVATE
        Source
)

target_compile_definitions(RackFlow
    PUBLIC
        JUCE_PLUGINHOST_VST3=1
        JUCE_PLUGINHOST_VST=0
        JUCE_WEB_BROWSER=0
        JUCE_USE_CURL=0
        JUCE_VST3_CAN_REPLACE_VST2=0
        JUCE_DISPLAY_SPLASH_SCREEN=0
)

target_link_libraries(RackFlow
    PRIVATE
        juce::juce_audio_utils
        juce::juce_audio_processors
        juce::juce_dsp
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_lto_flags
        juce::juce_recommended_warning_flags
)

# Console self-test verifying DSP, latency compensation, solo/mute/bypass, and real VST3 hosting
juce_add_console_app(RackFlowSelfTest
    PRODUCT_NAME "RackFlowSelfTest"
)

juce_generate_juce_header(RackFlowSelfTest)

target_sources(RackFlowSelfTest
    PRIVATE
        Tests/RackFlowSelfTest.cpp
        ${RACKFLOW_COMMON_SOURCES}
)

target_include_directories(RackFlowSelfTest
    PRIVATE
        Source
)

target_compile_definitions(RackFlowSelfTest
    PRIVATE
        JUCE_PLUGINHOST_VST3=1
        JUCE_PLUGINHOST_VST=0
        JUCE_WEB_BROWSER=0
        JUCE_USE_CURL=0
        JUCE_VST3_CAN_REPLACE_VST2=0
        JUCE_DISPLAY_SPLASH_SCREEN=0
)

target_link_libraries(RackFlowSelfTest
    PRIVATE
        juce::juce_audio_processors
        juce::juce_audio_utils
        juce::juce_dsp
        juce::juce_gui_basics
        juce::juce_core
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_warning_flags
)

# Optional single-file Windows GUI installer (embeds built dist/RackFlow.vst3 + dist/RackFlow.exe)
if(WIN32
   AND EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/dist/RackFlow.vst3/Contents/x86_64-win/RackFlow.vst3"
   AND EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/dist/RackFlow.vst3/Contents/Resources/moduleinfo.json"
   AND EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/dist/RackFlow.exe")
    add_executable(RackFlowInstaller WIN32 EXCLUDE_FROM_ALL
        Installer/RackFlowInstaller.cpp
        Installer/RackFlowInstaller.rc
        Installer/resource.h
    )
    target_include_directories(RackFlowInstaller PRIVATE Installer)
    target_compile_definitions(RackFlowInstaller PRIVATE UNICODE _UNICODE)
    target_link_libraries(RackFlowInstaller PRIVATE comctl32 shell32 ole32 uuid gdi32 user32)
    set_target_properties(RackFlowInstaller PROPERTIES OUTPUT_NAME "RackFlow-Setup-v1.0.0")
endif()
