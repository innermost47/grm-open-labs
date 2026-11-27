// SPDX - License - Identifier : AGPL - 3.0 - or -later
// Copyright(C) 2026 Anthony Charretier
#include "PluginProcessor.h"
#include "PluginEditor.h"
#include "models/parameters.hpp"

GrmOpenLabsPluginEditor::GrmOpenLabsPluginEditor(GrmOpenLabsPluginAudioProcessor &p)
    : AudioProcessorEditor(&p),
      processor(p),
      keyboard(p.getKeyboardState(), juce::MidiKeyboardComponent::horizontalKeyboard)
{
    genericEditor = std::make_unique<juce::GenericAudioProcessorEditor>(p);
    addAndMakeVisible(*genericEditor);

    keyboard.setAvailableRange(24, 96);
    keyboard.setKeyWidth(20.0f);
    addAndMakeVisible(keyboard);

    setSize(800, 650);
    setResizable(true, true);
}

void GrmOpenLabsPluginEditor::resized()
{
    auto bounds = getLocalBounds();

    keyboard.setBounds(bounds.removeFromBottom(90));

    if (genericEditor)
    {
        genericEditor->setBounds(bounds);
    }
}

juce::AudioProcessorValueTreeState::ParameterLayout GrmOpenLabsPluginAudioProcessor::createLayout()
{
    std::vector<std::unique_ptr<juce::RangedAudioParameter>> params;

    for (const auto &def : poc::get_model_parameters())
    {
        if (def.type == grm::ParamType::Choice)
        {
            juce::StringArray choiceArray;
            for (const auto &c : def.choices)
                choiceArray.add(c);

            params.push_back(std::make_unique<juce::AudioParameterChoice>(
                juce::ParameterID(def.id, 1),
                def.name,
                choiceArray,
                (int)def.defaultValue));
        }
        else if (def.type == grm::ParamType::Bool)
        {
            params.push_back(std::make_unique<juce::AudioParameterBool>(
                juce::ParameterID(def.id, 1),
                def.name,
                def.defaultValue >= 0.5f));
        }
        else
        {
            params.push_back(std::make_unique<juce::AudioParameterFloat>(
                juce::ParameterID(def.id, 1),
                def.name,
                juce::NormalisableRange<float>(def.min, def.max),
                def.defaultValue,
                def.unit));
        }
    }
    return {params.begin(), params.end()};
}

GrmOpenLabsPluginAudioProcessor::GrmOpenLabsPluginAudioProcessor()
    : AudioProcessor(BusesProperties().withOutput("Output", juce::AudioChannelSet::stereo(), true)),
      apvts(*this, nullptr, "PARAMS", createLayout())
{
    solver = std::make_unique<SolverThread>(apvts, mailbox);
}

GrmOpenLabsPluginAudioProcessor::~GrmOpenLabsPluginAudioProcessor()
{
    solver.reset();
}

void GrmOpenLabsPluginAudioProcessor::prepareToPlay(double sampleRate, int samplesPerBlock)
{
    solver->setSampleRate(sampleRate);
    engine.prepare(sampleRate, samplesPerBlock);
}

void GrmOpenLabsPluginAudioProcessor::releaseResources() {}

void GrmOpenLabsPluginAudioProcessor::processBlock(juce::AudioBuffer<float> &buffer, juce::MidiBuffer &midiMessages)
{
    juce::ScopedNoDenormals noDenormals;

    keyboardState.processNextMidiBuffer(midiMessages, 0, buffer.getNumSamples(), true);

    if (auto *newModel = mailbox.take())
    {
        engine.updateModel(*newModel);
    }

    for (const auto metadata : midiMessages)
    {
        auto msg = metadata.getMessage();
        if (msg.isNoteOn())
        {
            engine.noteOn(msg.getNoteNumber(), msg.getFloatVelocity());
        }
        else if (msg.isNoteOff())
        {
            engine.noteOff(msg.getNoteNumber());
        }
    }

    buffer.clear();
    engine.render(buffer);
}

juce::AudioProcessorEditor *GrmOpenLabsPluginAudioProcessor::createEditor()
{
    return new GrmOpenLabsPluginEditor(*this);
}

void GrmOpenLabsPluginAudioProcessor::getStateInformation(juce::MemoryBlock &destData)
{
    auto state = apvts.copyState();
    std::unique_ptr<juce::XmlElement> xml(state.createXml());
    copyXmlToBinary(*xml, destData);
}

void GrmOpenLabsPluginAudioProcessor::setStateInformation(const void *data, int sizeInBytes)
{
    std::unique_ptr<juce::XmlElement> xmlState(getXmlFromBinary(data, sizeInBytes));
    if (xmlState && xmlState->hasTagName(apvts.state.getType()))
    {
        apvts.replaceState(juce::ValueTree::fromXml(*xmlState));
    }
}

juce::AudioProcessor *JUCE_CALLTYPE createPluginFilter()
{
    return new GrmOpenLabsPluginAudioProcessor();
}