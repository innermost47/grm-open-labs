// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (C) 2026 Anthony Charretier
#include "PluginProcessor.h"
#include "PluginEditor.h"
#include <cmath>

GrmOpenLabsAudioProcessor::GrmOpenLabsAudioProcessor()
	: AudioProcessor(BusesProperties().withOutput("Output", juce::AudioChannelSet::stereo(), true))
{
	solver = std::make_unique<grm::DynamicSolverThread>(mailbox);

	loadFactoryFile();

	grml::Program initialProg;
	std::string err;
	if (grml::Parser::parse(currentGrmlSource.toStdString(), initialProg, err))
	{
		solver->updateProgram(initialProg);
	}
}

GrmOpenLabsAudioProcessor::~GrmOpenLabsAudioProcessor()
{
	solver.reset();
}

juce::File GrmOpenLabsAudioProcessor::findFactoryFile()
{
	auto exeDir = juce::File::getSpecialLocation(juce::File::currentExecutableFile).getParentDirectory();
	auto fileNearExe = exeDir.getChildFile("factory_synth.grml");
	if (fileNearExe.existsAsFile())
		return fileNearExe;

	auto fileParent = exeDir.getParentDirectory().getChildFile("factory_synth.grml");
	if (fileParent.existsAsFile())
		return fileParent;

	auto currentDir = juce::File::getCurrentWorkingDirectory().getChildFile("factory_synth.grml");
	if (currentDir.existsAsFile())
		return currentDir;

	return {};
}

void GrmOpenLabsAudioProcessor::loadFactoryFile()
{
	auto f = findFactoryFile();
	if (f.existsAsFile())
	{
		currentGrmlSource = f.loadFileAsString();
	}
	else
	{
		currentGrmlSource = "# ERROR: File 'factory_synth.grml' not found on disk!\n";
	}
}

void GrmOpenLabsAudioProcessor::prepareToPlay(double sampleRate, int /*samplesPerBlock*/)
{
	solver->setSampleRate(sampleRate);
	engine.prepare(sampleRate);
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

	buffer.clear();

	const int totalSamples = buffer.getNumSamples();
	int currentSample = 0;

	for (const auto metadata : midiMessages)
	{
		const auto msg = metadata.getMessage();
		const int messagePosition = std::clamp(metadata.samplePosition, 0, totalSamples);

		if (messagePosition > currentSample)
		{
			engine.render(buffer, currentSample, messagePosition - currentSample);
			currentSample = messagePosition;
		}

		if (msg.isNoteOn())
		{
			const int incomingNote = msg.getNoteNumber();
			const double semitones = (incomingNote - 69) + (currentPitchBend * 2.0);
			const double pitchHz = 440.0 * std::pow(2.0, semitones / 12.0);

			if (activeNote >= 0 && currentSample < totalSamples)
			{
				engine.setInput("gate", 0.0);
				engine.render(buffer, currentSample, 1);
				currentSample += 1;
			}

			activeNote = incomingNote;
			engine.setInput("gate", 1.0);
			engine.setInput("velocity", static_cast<double>(msg.getFloatVelocity()));
			engine.setInput("note", static_cast<double>(activeNote));
			engine.setInput("pitch", pitchHz);
			engine.setInput("freq", pitchHz);
		}
		else if (msg.isNoteOff())
		{
			if (msg.getNoteNumber() == activeNote)
			{
				engine.setInput("gate", 0.0);
				activeNote = -1;
			}
		}
		else if (msg.isPitchWheel())
		{
			currentPitchBend = (msg.getPitchWheelValue() - 8192) / 8192.0;
			engine.setInput("pitchbend", currentPitchBend);

			if (activeNote >= 0)
			{
				double semitones = (activeNote - 69) + (currentPitchBend * 2.0);
				double pitchHz = 440.0 * std::pow(2.0, semitones / 12.0);
				engine.setInput("pitch", pitchHz);
				engine.setInput("freq", pitchHz);
			}
		}
		else if (msg.isController() && msg.getControllerNumber() == 1)
		{
			engine.setInput("modwheel", msg.getControllerValue() / 127.0);
		}
		else if (msg.isAllNotesOff() || msg.isAllSoundOff())
		{
			engine.setInput("gate", 0.0);
			activeNote = -1;
		}
	}

	if (currentSample < totalSamples)
	{
		engine.render(buffer, currentSample, totalSamples - currentSample);
	}
}

juce::AudioProcessorEditor *GrmOpenLabsAudioProcessor::createEditor()
{
	return new GrmOpenLabsPluginEditor(*this);
}

void GrmOpenLabsAudioProcessor::getStateInformation(juce::MemoryBlock &destData)
{
	juce::XmlElement xml("GrmOpenLabs");
	xml.setAttribute("grmlCode", currentGrmlSource);
	copyXmlToBinary(xml, destData);
}

void GrmOpenLabsAudioProcessor::setStateInformation(const void *data, int sizeInBytes)
{
	auto xml = getXmlFromBinary(data, sizeInBytes);
	if (xml != nullptr && xml->hasTagName("GrmOpenLabs"))
	{
		currentGrmlSource = xml->getStringAttribute("grmlCode", currentGrmlSource);
		grml::Program prog;
		std::string err;
		if (solver != nullptr && grml::Parser::parse(currentGrmlSource.toStdString(), prog, err))
		{
			solver->updateProgram(prog);
		}
	}
}

juce::AudioProcessor *JUCE_CALLTYPE createPluginFilter()
{
	return new GrmOpenLabsAudioProcessor();
}