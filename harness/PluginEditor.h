// SPDX - License - Identifier : AGPL - 3.0 - or -later
// Copyright(C) 2026 Anthony Charretier
#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_audio_utils/juce_audio_utils.h>

class GrmOpenLabsPluginAudioProcessor;

class GrmOpenLabsPluginEditor : public juce::AudioProcessorEditor
{
public:
    GrmOpenLabsPluginEditor(GrmOpenLabsPluginAudioProcessor &p);
    ~GrmOpenLabsPluginEditor() override = default;

    void resized() override;

private:
    GrmOpenLabsPluginAudioProcessor &processor;
    std::unique_ptr<juce::GenericAudioProcessorEditor> genericEditor;
    juce::MidiKeyboardComponent keyboard;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(GrmOpenLabsPluginEditor)
};