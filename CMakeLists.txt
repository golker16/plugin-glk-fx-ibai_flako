cmake_minimum_required(VERSION 3.22)

project(PluginSaturador1 VERSION 0.0.1)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# Ajusta esta ruta a tu JUCE
# O usa add_subdirectory(JUCE) si lo tienes como submódulo.
add_subdirectory(JUCE)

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
    PluginProcessor.h
    PluginProcessor-1.cpp
    PluginProcessor-2.cpp
    funciones.h
)

# BinaryData con assets/ibai.png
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

# Si necesitas warnings/flags extra, agrégalos aquí
