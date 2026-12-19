cmake_minimum_required(VERSION 3.22)

project(FretPainter VERSION 0.1.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_OSX_DEPLOYMENT_TARGET "11.0" CACHE STRING "Minimum macOS version")
# Build one universal binary that runs on both Intel and Apple Silicon Macs
set(CMAKE_OSX_ARCHITECTURES "arm64;x86_64" CACHE STRING "macOS architectures")

# ---------------------------------------------------------------------------
# JUCE: the audio-plugin framework. CMake downloads it automatically the first
# time you configure. To use a copy you already have, configure with
#   -DFETCHCONTENT_SOURCE_DIR_JUCE=/path/to/JUCE
# ---------------------------------------------------------------------------
include(FetchContent)
FetchContent_Declare(JUCE
    GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
    GIT_TAG        8.0.4
    GIT_SHALLOW    ON)
FetchContent_MakeAvailable(JUCE)

# Which plugin formats to build. AU only exists on macOS.
set(FP_FORMATS VST3 Standalone)
if(APPLE)
    list(APPEND FP_FORMATS AU)
endif()

juce_add_plugin(FretPainter
    COMPANY_NAME               "FretPainter"
    BUNDLE_ID                  "com.fretpainter.fretpainter"
    PLUGIN_MANUFACTURER_CODE   Frpt
    PLUGIN_CODE                Frp1
    FORMATS                    ${FP_FORMATS}
    PRODUCT_NAME               "FretPainter"
    IS_SYNTH                   TRUE
    NEEDS_MIDI_INPUT           TRUE
    NEEDS_MIDI_OUTPUT          FALSE
    IS_MIDI_EFFECT             FALSE
    EDITOR_WANTS_KEYBOARD_FOCUS TRUE
    COPY_PLUGIN_AFTER_BUILD    FALSE
    VST3_CATEGORIES            Instrument Synth
    AU_MAIN_TYPE               kAudioUnitType_MusicDevice)

target_sources(FretPainter PRIVATE
    Source/PluginProcessor.cpp
    Source/PluginEditor.cpp
    Source/model/Song.cpp
    Source/model/Theory.cpp
    Source/dsp/GuitarEngine.cpp
    Source/dsp/SampleLibrary.cpp
    Source/dsp/AmpSim.cpp
    Source/ui/EditorContext.cpp
    Source/ui/TabView.cpp
    Source/ui/FretboardView.cpp
    Source/ui/ToolPanel.cpp
    Source/ui/HeaderBar.cpp
    Source/ui/AmpPanel.cpp)

target_include_directories(FretPainter PRIVATE Source)

# The recorded guitar notes (FreePats "Electric Guitar FSBS", CC0 public domain), compiled
# into the plugin so there is nothing extra to install. Made by tools/prepare_samples.py.
file(GLOB FP_SAMPLE_FILES CONFIGURE_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/Resources/samples/*.ogg)
juce_add_binary_data(FretPainterSamples
    HEADER_NAME FretPainterSamples.h
    NAMESPACE   FretPainterSamples
    SOURCES     ${FP_SAMPLE_FILES})
set_target_properties(FretPainterSamples PROPERTIES POSITION_INDEPENDENT_CODE ON)

target_compile_definitions(FretPainter PUBLIC
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_VST3_CAN_REPLACE_VST2=0)

target_link_libraries(FretPainter
    PRIVATE
        juce::juce_audio_utils
        juce::juce_dsp
        FretPainterSamples
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_lto_flags
        juce::juce_recommended_warning_flags)

# ---------------------------------------------------------------------------
# Optional developer tool: renders audio / screenshots without a DAW.
#   cmake -B build -DFRETPAINTER_BUILD_TOOLS=ON
# ---------------------------------------------------------------------------
option(FRETPAINTER_BUILD_TOOLS "Build the offline render / screenshot tool" OFF)
if(FRETPAINTER_BUILD_TOOLS)
    juce_add_console_app(FretPainterRender PRODUCT_NAME "FretPainterRender")
    target_sources(FretPainterRender PRIVATE tools/RenderTool.cpp)
    target_include_directories(FretPainterRender PRIVATE Source ${juce_SOURCE_DIR}/modules)
    target_compile_definitions(FretPainterRender PRIVATE JUCE_STANDALONE_APPLICATION=1
        JUCE_MODULE_AVAILABLE_juce_audio_utils=1 JUCE_MODULE_AVAILABLE_juce_dsp=1 JUCE_MODULE_AVAILABLE_juce_audio_processors=1
        JUCE_MODULE_AVAILABLE_juce_gui_extra=1 JUCE_MODULE_AVAILABLE_juce_audio_formats=1)
    target_link_libraries(FretPainterRender PRIVATE FretPainter)
endif()
