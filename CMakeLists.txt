cmake_minimum_required(VERSION 3.22)

project(PluginSaturador1 VERSION 0.0.1)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# ============================================================
# JUCE via FetchContent (NO requiere carpeta ./JUCE en el repo)
# ============================================================
include(FetchContent)

# Puedes fijar la versión desde CMake:
#   cmake -S . -B build -DJUCE_TAG=7.0.12
# Si no defines JUCE_TAG, usa este default.
set(JUCE_TAG "7.0.12" CACHE STRING "JUCE git tag/commit to fetch")

FetchContent_Declare(
    juce
    GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
    GIT_TAG        ${JUCE_TAG}
    GIT_SHALLOW    TRUE
)

FetchContent_MakeAvailable(juce)

# =========================
# Plugin target
# =========================
juce_add_plugin(PluginSaturador1
    COMPANY_NAME "TuEmpresa"
    IS_SYNTH FALSE
    NEEDS_MIDI_INPUT FALSE
    NEEDS_MIDI_OUTPUT FALSE
    IS_MIDI_EFFECT FALSE
    EDITOR_WANTS_KEYBOARD_FOCUS FALSE
    COPY_PLUGIN_AFTER_BUILD TRUE
    PLUGIN_MANUFACTURER_CODE TUE1
    PLUGIN_CODE SAT1
    FORMATS AU VST3 Standalone
    PRODUCT_NAME "PluginSaturador1"
)

target_sources(PluginSaturador1 PRIVATE
    PluginProcessor-1.cpp
    PluginProcessor-2.cpp
    funciones.h
)

# ✅ CLAVE: genera JuceHeader.h y ajusta include dirs
juce_generate_juce_header(PluginSaturador1)

# =========================
# BinaryData con assets/ibai.png
# =========================
juce_add_binary_data(PluginSaturador1Assets
    SOURCES
        assets/ibai.png
)

target_link_libraries(PluginSaturador1 PRIVATE
    juce::juce_audio_utils
    PluginSaturador1Assets
)

target_compile_definitions(PluginSaturador1 PRIVATE
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    PLUGIN_HAS_ASSETS=1
)

