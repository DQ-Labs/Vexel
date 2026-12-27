cmake_minimum_required(VERSION 3.22)
project(Vexel VERSION 1.1.0 LANGUAGES C CXX)

# ==============================================================================
# Single Source of Truth — App Identity (flows to C++, Installer, and CI)
# ==============================================================================
set(VEXEL_APP_NAME          "Vexel")
set(VEXEL_COMPANY_NAME      "DQ Labs")
set(VEXEL_HEADER_BRAND      "DQ LABS  //  VEXEL")
set(VEXEL_BUNDLE_ID         "com.dqlabs.vexel")
set(VEXEL_MANUFACTURER_CODE "DQLb")
set(VEXEL_PLUGIN_CODE       "Vxl1")
set(VEXEL_LICENSE_NAME      "GNU AGPLv3")
set(VEXEL_LICENSE_URL       "https://www.gnu.org/licenses/agpl-3.0.html")
set(VEXEL_REPO_URL          "https://github.com/DQ-Labs/Vexel")
set(VEXEL_HOMEPAGE_URL      "https://github.com/DQ-Labs/Vexel")
set(VEXEL_SUPPORT_CONTACT   "https://github.com/DQ-Labs/Vexel/issues")
set(VEXEL_BUG_REPORT_URL    "https://github.com/DQ-Labs/Vexel/issues/new?template=bug_report.md")
set(VEXEL_JUCE_VERSION      "8.0.6")
set(VEXEL_JUCE_URL          "https://juce.com/")

configure_file(
    "${CMAKE_CURRENT_SOURCE_DIR}/src/VexelIdentity.h.in"
    "${CMAKE_CURRENT_BINARY_DIR}/generated/VexelIdentity.h"
    @ONLY
)

configure_file(
    "${CMAKE_CURRENT_SOURCE_DIR}/installer/installer_identity.iss.in"
    "${CMAKE_CURRENT_BINARY_DIR}/generated/installer_identity.iss"
    @ONLY
)

if(MSVC)
    set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
endif()

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# JUCE via FetchContent
include(FetchContent)
FetchContent_Declare(
    JUCE
    GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
    GIT_TAG        ${VEXEL_JUCE_VERSION}
    GIT_SHALLOW    TRUE
)
FetchContent_MakeAvailable(JUCE)

set(FORMATS VST3 Standalone)
if(APPLE)
    list(APPEND FORMATS AU)
endif()

# ==============================================================================
# GUI-Free Core Static Library (DSP + Processor — tested headlessly in CI)
# ==============================================================================
add_library(vexel_core STATIC
    # DSP
    src/dsp/TripleBuffer.h
    src/dsp/WavetableBank.h
    src/dsp/WavetableBank.cpp
    src/dsp/WavetableOscillator.h
    src/dsp/WavetableOscillator.cpp
    src/dsp/MultiModeFilter.h
    src/dsp/MultiModeFilter.cpp
    src/dsp/EnvelopeGenerator.h
    src/dsp/LFOEngine.h
    src/dsp/ModulationMatrix.h
    src/dsp/EffectsChain.h
    src/dsp/EffectsChain.cpp
    src/dsp/SynthEngine.h
    src/dsp/SynthEngine.cpp

    # Plugin Core (strictly zero GUI includes)
    src/plugin/MidiMapping.h
    src/plugin/PatchUndoHistory.h
    src/plugin/PluginParameters.h
    src/plugin/PluginProcessor.h
    src/plugin/PluginProcessor.cpp
)

target_include_directories(vexel_core PUBLIC
    src
    src/dsp
    src/plugin
    "${CMAKE_CURRENT_BINARY_DIR}/generated"
)

target_compile_definitions(vexel_core PUBLIC
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    NOMINMAX
)

target_link_libraries(vexel_core PUBLIC
    juce::juce_audio_formats
    juce::juce_audio_processors
    juce::juce_dsp
    juce::juce_recommended_config_flags
    juce::juce_recommended_warning_flags
)

# ==============================================================================
# Plugin Target (VST3 + Standalone + optional macOS AU)
# ==============================================================================
juce_add_plugin(Vexel
    COMPANY_NAME "${VEXEL_COMPANY_NAME}"
    COMPANY_WEBSITE "${VEXEL_HOMEPAGE_URL}"
    BUNDLE_ID "${VEXEL_BUNDLE_ID}"
    PLUGIN_MANUFACTURER_CODE ${VEXEL_MANUFACTURER_CODE}
    PLUGIN_CODE ${VEXEL_PLUGIN_CODE}
    ICON_BIG "${CMAKE_CURRENT_SOURCE_DIR}/assets/icon_512.png"
    ICON_SMALL "${CMAKE_CURRENT_SOURCE_DIR}/assets/icon_64.png"
    FORMATS ${FORMATS}
    PRODUCT_NAME "${VEXEL_APP_NAME}"
    IS_SYNTH TRUE
    NEEDS_MIDI_INPUT TRUE
    NEEDS_MIDI_OUTPUT FALSE
    IS_MIDI_EFFECT FALSE
    EDITOR_WANTS_KEYBOARD_FOCUS TRUE
    COPY_PLUGIN_AFTER_BUILD FALSE
)

target_sources(Vexel PRIVATE
    src/plugin/PluginEntry.cpp

    # GUI
    src/gui/VexelTheme.h
    src/gui/VexelLookAndFeel.h
    src/gui/VexelLookAndFeel.cpp
    src/gui/Wavetable3DView.h
    src/gui/Wavetable3DView.cpp
    src/gui/FilterCurveView.h
    src/gui/FilterCurveView.cpp
    src/gui/EnvelopeEditorView.h
    src/gui/EnvelopeEditorView.cpp
    src/gui/LFOEditorView.h
    src/gui/LFOEditorView.cpp
    src/gui/panels/VexelUiHelpers.h
    src/gui/panels/OscPanel.h
    src/gui/panels/FxPagePanel.h
    src/gui/panels/MatrixPagePanel.h
    src/gui/panels/ModRackPanel.h
    src/gui/panels/AboutOverlay.h
    src/gui/PluginEditor.h
    src/gui/PluginEditor.cpp
    src/gui/PresetBrowserView.h
    src/gui/PresetBrowserView.cpp
)

target_include_directories(Vexel PRIVATE
    src
    src/gui
    "${CMAKE_CURRENT_BINARY_DIR}/generated"
)

target_compile_definitions(Vexel PRIVATE
    JUCE_VST3_CAN_REPLACE_VST2=0
)

target_link_libraries(Vexel PRIVATE
    vexel_core
    juce::juce_audio_utils
    juce::juce_audio_plugin_client
    juce::juce_gui_extra
    juce::juce_recommended_lto_flags
)

# ==============================================================================
# Automated Verification Suites (Headless Core + GUI/Render)
# ==============================================================================
add_executable(VexelCoreTests
    tests/VexelCoreTests.cpp
)

target_link_libraries(VexelCoreTests PRIVATE
    vexel_core
)

add_executable(VexelGuiTests
    tests/VexelGuiTests.cpp
)

add_dependencies(VexelGuiTests Vexel)

target_include_directories(VexelGuiTests PRIVATE
    src
    src/gui
    "${CMAKE_CURRENT_BINARY_DIR}/generated"
)

target_link_libraries(VexelGuiTests PRIVATE
    Vexel
    vexel_core
    juce::juce_audio_utils
    juce::juce_gui_extra
)

enable_testing()
add_test(NAME VexelCoreTests COMMAND VexelCoreTests)
add_test(NAME VexelGuiTests COMMAND VexelGuiTests)
