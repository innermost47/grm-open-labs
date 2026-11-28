// SPDX - License - Identifier : AGPL - 3.0 - or -later
// Copyright(C) 2026 Anthony Charretier
#include "PluginProcessor.h"
#include "PluginEditor.h"
#include "models/parameters.hpp"

GrmOpenLabsPluginEditor::GrmOpenLabsPluginEditor(GrmOpenLabsAudioProcessor &p)
    : AudioProcessorEditor(&p),
      processor(p),
      keyboard(p.getKeyboardState(), juce::MidiKeyboardComponent::horizontalKeyboard),
      theme(instrument::get_instrument_theme()),
      customLookAndFeel(theme)
{
    buildColumnLayout();

    keyboard.setAvailableRange(21, 108);
    keyboard.setScrollButtonsVisible(false);
    keyboard.setColour(juce::MidiKeyboardComponent::whiteNoteColourId, theme.pianoWhiteKeys);
    keyboard.setColour(juce::MidiKeyboardComponent::blackNoteColourId, theme.pianoBlackKeys);
    keyboard.setColour(juce::MidiKeyboardComponent::keyDownOverlayColourId, theme.pianoKeyDown);
    keyboard.setColour(juce::MidiKeyboardComponent::mouseOverKeyOverlayColourId, theme.pianoKeyDown.withAlpha(0.25f));
    addAndMakeVisible(keyboard);

    if (useColumns)
    {
        setSize(1580, 780);
    }
    else
    {
        setSize(800, 650);
    }
    setResizable(true, true);
}

GrmOpenLabsPluginEditor::~GrmOpenLabsPluginEditor()
{
    setLookAndFeel(nullptr);
}

void GrmOpenLabsPluginEditor::buildColumnLayout()
{
    const auto &defs = instrument::get_model_parameters();

    bool hasModules = false;
    for (const auto &d : defs)
    {
        if (d.id.rfind("m1_", 0) == 0)
        {
            hasModules = true;
            break;
        }
    }

    if (!hasModules)
    {
        useColumns = false;
        fallbackEditor = std::make_unique<juce::GenericAudioProcessorEditor>(processor);
        addAndMakeVisible(*fallbackEditor);
        return;
    }

    useColumns = true;
    const std::vector<std::pair<juce::String, juce::String>> colDefs = {
        {"exc_", "EXCITER"},
        {"m1_", "MODULE 1"},
        {"m2_", "MODULE 2"},
        {"m3_", "MODULE 3"},
        {"m4_", "MODULE 4"},
        {"coup_", "COUPLING & ROOM"}};

    for (const auto &cDef : colDefs)
    {
        auto col = std::make_unique<Column>();
        col->title = cDef.second;
        col->viewport.setViewedComponent(&col->container, false);
        col->viewport.setScrollBarsShown(true, false);
        addAndMakeVisible(col->viewport);
        columns.push_back(std::move(col));
    }

    auto &apvts = processor.getAPVTS();

    for (const auto &def : defs)
    {
        int targetCol = 5;
        if (def.id.rfind("exc_", 0) == 0)
            targetCol = 0;
        else if (def.id.rfind("m1_", 0) == 0)
            targetCol = 1;
        else if (def.id.rfind("m2_", 0) == 0)
            targetCol = 2;
        else if (def.id.rfind("m3_", 0) == 0)
            targetCol = 3;
        else if (def.id.rfind("m4_", 0) == 0)
            targetCol = 4;

        auto &col = columns[targetCol];
        auto pCtrl = std::make_unique<ParamControl>();

        pCtrl->label = std::make_unique<juce::Label>("", def.name);
        pCtrl->label->setFont(juce::FontOptions(12.0f, juce::Font::bold));
        pCtrl->label->setColour(juce::Label::textColourId, juce::Colour(210, 215, 220));
        col->container.addAndMakeVisible(*pCtrl->label);

        if (def.type == grm::ParamType::Choice)
        {
            auto combo = std::make_unique<juce::ComboBox>();
            for (int i = 0; i < (int)def.choices.size(); ++i)
            {
                combo->addItem(def.choices[i], i + 1);
            }
            pCtrl->comboAttach = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment>(apvts, def.id, *combo);
            col->container.addAndMakeVisible(*combo);
            pCtrl->control = std::move(combo);
        }
        else if (def.type == grm::ParamType::Bool)
        {
            auto btn = std::make_unique<juce::ToggleButton>(def.name);
            pCtrl->buttonAttach = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment>(apvts, def.id, *btn);
            col->container.addAndMakeVisible(*btn);
            pCtrl->control = std::move(btn);
        }
        else
        {
            auto slider = std::make_unique<juce::Slider>(juce::Slider::RotaryHorizontalVerticalDrag, juce::Slider::TextBoxBelow);
            slider->setTextValueSuffix(" " + def.unit);
            pCtrl->sliderAttach = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment>(apvts, def.id, *slider);
            col->container.addAndMakeVisible(*slider);
            pCtrl->control = std::move(slider);
        }

        col->controls.push_back(std::move(pCtrl));
    }
}

void GrmOpenLabsPluginEditor::paint(juce::Graphics &g)
{
    g.fillAll(theme.windowBg);

    if (useColumns)
    {
        auto bounds = getLocalBounds();
        bounds.removeFromBottom(90);
        int colWidth = bounds.getWidth() / (int)columns.size();

        for (int i = 0; i < (int)columns.size(); ++i)
        {
            auto headerArea = juce::Rectangle<int>(i * colWidth, 0, colWidth, 30);
            g.setColour(theme.headerBg);
            g.fillRect(headerArea);
            g.setColour(theme.headerBorder);
            g.drawRect(headerArea);

            g.setColour(theme.headerText);
            g.setFont(juce::FontOptions(13.0f, juce::Font::bold));
            g.drawText(columns[i]->title, headerArea, juce::Justification::centred);
        }
    }
}

void GrmOpenLabsPluginEditor::resized()
{
    auto bounds = getLocalBounds();
    auto keyboardArea = bounds.removeFromBottom(90);
    keyboard.setBounds(keyboardArea);

    const int numWhiteKeys = 52;
    keyboard.setKeyWidth((float)keyboardArea.getWidth() / (float)numWhiteKeys);

    if (!useColumns && fallbackEditor)
    {
        fallbackEditor->setBounds(bounds);
        return;
    }

    int headerH = 30;
    bounds.removeFromTop(headerH);
    int colWidth = bounds.getWidth() / (int)columns.size();

    for (int i = 0; i < (int)columns.size(); ++i)
    {
        auto colArea = juce::Rectangle<int>(i * colWidth, headerH, colWidth, bounds.getHeight());
        columns[i]->viewport.setBounds(colArea.reduced(2));

        int y = 6;
        int innerW = colWidth - 14;
        for (auto &ctrl : columns[i]->controls)
        {
            ctrl->label->setBounds(4, y, innerW, 18);
            y += 20;
            if (auto *s = dynamic_cast<juce::Slider *>(ctrl->control.get()))
            {
                s->setBounds(4, y, innerW, 64);
                y += 68;
            }
            else
            {
                ctrl->control->setBounds(4, y, innerW, 26);
                y += 30;
            }
        }
        columns[i]->container.setSize(innerW, y + 20);
    }
}

juce::AudioProcessorValueTreeState::ParameterLayout GrmOpenLabsAudioProcessor::createLayout()
{
    std::vector<std::unique_ptr<juce::RangedAudioParameter>> params;

    for (const auto &def : instrument::get_model_parameters())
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

GrmOpenLabsAudioProcessor::GrmOpenLabsAudioProcessor()
    : AudioProcessor(BusesProperties().withOutput("Output", juce::AudioChannelSet::stereo(), true)),
      apvts(*this, nullptr, "PARAMS", createLayout())
{
    solver = std::make_unique<SolverThread>(apvts, mailbox);
}

GrmOpenLabsAudioProcessor::~GrmOpenLabsAudioProcessor()
{
    solver.reset();
}

void GrmOpenLabsAudioProcessor::prepareToPlay(double sampleRate, int samplesPerBlock)
{
    solver->setSampleRate(sampleRate);
    engine.prepare(sampleRate, samplesPerBlock);
}

void GrmOpenLabsAudioProcessor::releaseResources() {}

void GrmOpenLabsAudioProcessor::processBlock(juce::AudioBuffer<float> &buffer, juce::MidiBuffer &midiMessages)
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

juce::AudioProcessorEditor *GrmOpenLabsAudioProcessor::createEditor()
{
    return new GrmOpenLabsPluginEditor(*this);
}

void GrmOpenLabsAudioProcessor::getStateInformation(juce::MemoryBlock &destData)
{
    auto state = apvts.copyState();
    std::unique_ptr<juce::XmlElement> xml(state.createXml());
    copyXmlToBinary(*xml, destData);
}

void GrmOpenLabsAudioProcessor::setStateInformation(const void *data, int sizeInBytes)
{
    std::unique_ptr<juce::XmlElement> xmlState(getXmlFromBinary(data, sizeInBytes));
    if (xmlState && xmlState->hasTagName(apvts.state.getType()))
    {
        apvts.replaceState(juce::ValueTree::fromXml(*xmlState));
    }
}

juce::AudioProcessor *JUCE_CALLTYPE createPluginFilter()
{
    return new GrmOpenLabsAudioProcessor();
}