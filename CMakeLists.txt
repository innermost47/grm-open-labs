# SPDX-License-Identifier: AGPL-3.0-or-later
# Copyright (C) 2026 Anthony Charretier
cmake_minimum_required(VERSION 3.17)
project(GrmOpenLabs VERSION 0.1.1 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

include(FetchContent)

FetchContent_Declare(cppgrm
    GIT_REPOSITORY https://github.com/innermost47/cppgrm.git
    GIT_TAG        main
    GIT_SHALLOW    ON
)
FetchContent_MakeAvailable(cppgrm)

FetchContent_Declare(juce
    GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
    GIT_TAG        8.0.4
    GIT_SHALLOW    ON
)
FetchContent_MakeAvailable(juce)

juce_add_plugin(GrmOpenLabs
    COMPANY_NAME "InnerMost47"
    PLUGIN_MANUFACTURER_CODE GrmL
    PLUGIN_CODE GrmO
    FORMATS VST3 Standalone
    IS_SYNTH TRUE
    NEEDS_MIDI_INPUT TRUE
    NEEDS_MIDI_OUTPUT FALSE
    IS_MIDI_EFFECT FALSE
    PRODUCT_NAME "GRM Open Labs"
)

target_sources(GrmOpenLabs PRIVATE
    src/PluginProcessor.cpp
    src/PluginProcessor.h
    src/PluginEditor.cpp
    src/PluginEditor.h

    src/grml/GrmlParser.hpp
    src/grml/GrmlEnvironment.hpp
    src/grml/GrmlTokeniser.hpp
    src/grml/GrmlDsp.hpp

    src/engine/AgnosticEngine.hpp
    src/engine/DynamicSolverThread.hpp
    src/engine/Mailbox.hpp
    src/engine/RoomDSP.hpp

    src/ui/GrmlControlsView.hpp
    src/ui/NodeDebuggerComponent.hpp
    src/ui/Theme.hpp
)

target_include_directories(GrmOpenLabs PRIVATE
    src
    src/grml
    src/engine
    src/ui
    ${cppgrm_SOURCE_DIR}
)

target_link_libraries(GrmOpenLabs PRIVATE
    juce::juce_audio_utils
    juce::juce_audio_processors
    juce::juce_gui_extra    
    juce::juce_gui_basics
    cppgrm
)

add_custom_command(TARGET GrmOpenLabs POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_if_different
        "${CMAKE_CURRENT_SOURCE_DIR}/factory_synth.grml"
        "$<TARGET_FILE_DIR:GrmOpenLabs>/factory_synth.grml"
)

juce_generate_juce_header(GrmOpenLabs)