# SPDX-License-Identifier: AGPL-3.0-or-later
# Copyright (C) 2026 Anthony Charretier
cmake_minimum_required(VERSION 3.22)
project(GRM_VST_TEMPLATE VERSION 0.1.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)


set(INSTRUMENT_DIR "${CMAKE_CURRENT_SOURCE_DIR}/instruments/example" 
    CACHE PATH "Path to the instrument directory (containing models/ and core/)")

get_filename_component(INSTRUMENT_DIR_ABS "${INSTRUMENT_DIR}" ABSOLUTE BASE_DIR "${CMAKE_CURRENT_SOURCE_DIR}")

set(REQUIRED_INSTRUMENT_FILES
    "models/parameters.hpp"
    "models/model.hpp"
    "core/networks.hpp"
    "core/engine.hpp"
)

foreach(CONTRACT_FILE IN LISTS REQUIRED_INSTRUMENT_FILES)
    set(FILE_PATH "${INSTRUMENT_DIR_ABS}/${CONTRACT_FILE}")
    if(NOT EXISTS "${FILE_PATH}")
        message(FATAL_ERROR 
            "\n[GRM ERROR] Missing required instrument contract file:\n"
            "  -> ${FILE_PATH}\n"
            "Ensure that '${INSTRUMENT_DIR_ABS}' contains both 'models/' and 'core/' folders with all required headers.\n"
        )
    endif()
endforeach()

message(STATUS "[GRM] Resolved instrument path: ${INSTRUMENT_DIR_ABS}")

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
    PLUGIN_CODE GrmP
    FORMATS VST3 Standalone
    IS_SYNTH TRUE
    NEEDS_MIDI_INPUT TRUE
    NEEDS_MIDI_OUTPUT FALSE
    IS_MIDI_EFFECT FALSE
    PRODUCT_NAME "GRM Open Labs"
)

target_sources(GrmOpenLabs PRIVATE
    harness/PluginProcessor.cpp
    harness/PluginProcessor.h
    harness/SolverThread.hpp
    harness/Mailbox.hpp
)

target_include_directories(GrmOpenLabs PRIVATE
    "${INSTRUMENT_DIR_ABS}"
    "${CMAKE_CURRENT_SOURCE_DIR}/harness"
    ${cppgrm_SOURCE_DIR}
)

target_link_libraries(GrmOpenLabs PRIVATE
    juce::juce_audio_utils
    juce::juce_audio_processors
    cppgrm
)

juce_generate_juce_header(GrmOpenLabs)