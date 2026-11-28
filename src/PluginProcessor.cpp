// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (C) 2026 Anthony Charretier
#include "PluginProcessor.h"
#include "PluginEditor.h"
#include <algorithm>
#include <cmath>
#include <exception>

namespace
{
	inline float sanitizeAudioSample(float value) noexcept
	{
		const double clean = grml::dsp::sanitize(static_cast<double>(value), 0.0, 4.0);
		if (std::abs(clean) < 1e-30)
			return 0.0f;
		return static_cast<float>(std::clamp(clean, -4.0, 4.0));
	}

	inline double computeMidiPitchHz(int midiNote, double pitchBend) noexcept
	{
		const int clampedNote = std::clamp(midiNote, 0, 127);
		const double clampedBend = std::clamp(grml::dsp::sanitize(pitchBend, 0.0, 1.0), -1.0, 1.0);
		const double semitones = std::clamp(static_cast<double>(clampedNote - 69) + (clampedBend * 2.0), -96.0, 96.0);
		const double hz = 440.0 * grml::dsp::safePow(2.0, semitones / 12.0, 1.0, 100.0);
		return std::clamp(grml::dsp::sanitize(hz, 440.0), 1.0, 20000.0);
	}
} // namespace

GrmOpenLabsAudioProcessor::GrmOpenLabsAudioProcessor()
	: AudioProcessor(BusesProperties().withOutput("Output", juce::AudioChannelSet::stereo(), true))
{
	try
	{
		solver = std::make_unique<grm::DynamicSolverThread>(mailbox);

		loadFactoryFile();

		grml::Program initialProg;
		std::string err;
		if (solver != nullptr && grml::Parser::parse(currentGrmlSource.toStdString(), initialProg, err))
		{
			solver->updateProgram(initialProg);
		}
	}
	catch (...)
	{
		engine.diagnostics.recordException(701);
	}
}

GrmOpenLabsAudioProcessor::~GrmOpenLabsAudioProcessor()
{
	try
	{
		solver.reset();
		if (aliveFlag)
			aliveFlag->store(false, std::memory_order_release);
	}
	catch (...)
	{
		engine.diagnostics.recordException(702);
	}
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
	try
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
	catch (...)
	{
		engine.diagnostics.recordException(703);
	}
}

void GrmOpenLabsAudioProcessor::prepareToPlay(double sampleRate, int /*samplesPerBlock*/)
{
	try
	{
		const double safeSr = std::clamp(grml::dsp::sanitize(sampleRate, 48000.0), 8000.0, 384000.0);
		if (solver != nullptr)
			solver->setSampleRate(safeSr);
		engine.prepare(safeSr);
	}
	catch (...)
	{
		engine.diagnostics.recordException(704);
	}
}

void GrmOpenLabsAudioProcessor::releaseResources() {}

void GrmOpenLabsAudioProcessor::processBlock(juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midiMessages)
{
	try
	{
		juce::ScopedNoDenormals noDenormals;

		const int totalSamples = buffer.getNumSamples();
		const int numChannels = buffer.getNumChannels();
		if (totalSamples <= 0 || numChannels <= 0)
			return;

		keyboardState.processNextMidiBuffer(midiMessages, 0, totalSamples, true);

		if (auto* newModel = mailbox.take())
		{
			engine.updateModel(*newModel);
		}

		buffer.clear();

		currentPitchBend = std::clamp(grml::dsp::sanitize(currentPitchBend, 0.0, 1.0), -1.0, 1.0);

		int currentSample = 0;

		for (const auto metadata : midiMessages)
		{
			const auto msg = metadata.getMessage();
			const int clampedPos = std::clamp(metadata.samplePosition, 0, totalSamples);
			const int messagePosition = std::max(currentSample, clampedPos);

			if (messagePosition > currentSample)
			{
				engine.render(buffer, currentSample, messagePosition - currentSample);
				currentSample = messagePosition;
			}

			if (msg.isNoteOn())
			{
				const int incomingNote = std::clamp(msg.getNoteNumber(), 0, 127);
				const double pitchHz = computeMidiPitchHz(incomingNote, currentPitchBend);
				const double safeVel = std::clamp(grml::dsp::sanitize(static_cast<double>(msg.getFloatVelocity()), 0.8), 0.0, 1.0);

				if (activeNote >= 0 && currentSample < totalSamples)
				{
					engine.setInput("gate", 0.0);
					engine.render(buffer, currentSample, 1);
					currentSample += 1;
				}

				activeNote = incomingNote;
				engine.diagnostics.recordNoteOn(activeNote, pitchHz, safeVel);
				engine.setInput("gate", 1.0);
				engine.setInput("velocity", safeVel);
				engine.setInput("note", static_cast<double>(activeNote));
				engine.setInput("pitch", pitchHz);
				engine.setInput("freq", pitchHz);
			}
			else if (msg.isNoteOff())
			{
				const int offNote = std::clamp(msg.getNoteNumber(), 0, 127);
				engine.diagnostics.recordNoteOff(offNote);
				if (msg.getNoteNumber() == activeNote)
				{
					engine.setInput("gate", 0.0);
					activeNote = -1;
				}
			}
			else if (msg.isPitchWheel())
			{
				const double rawBend = (static_cast<double>(msg.getPitchWheelValue()) - 8192.0) / 8192.0;
				currentPitchBend = std::clamp(grml::dsp::sanitize(rawBend, 0.0, 1.0), -1.0, 1.0);
				engine.setInput("pitchbend", currentPitchBend);

				if (activeNote >= 0)
				{
					const double pitchHz = computeMidiPitchHz(activeNote, currentPitchBend);
					engine.setInput("pitch", pitchHz);
					engine.setInput("freq", pitchHz);
				}
			}
			else if (msg.isController() && msg.getControllerNumber() == 1)
			{
				const double modVal = std::clamp(grml::dsp::sanitize(static_cast<double>(msg.getControllerValue()) / 127.0, 0.0, 1.0), 0.0, 1.0);
				engine.setInput("modwheel", modVal);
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

		for (int ch = 0; ch < numChannels; ++ch)
		{
			float* channelData = buffer.getWritePointer(ch);
			if (channelData == nullptr)
				continue;

			for (int i = 0; i < totalSamples; ++i)
			{
				channelData[i] = sanitizeAudioSample(channelData[i]);
			}
		}
	}
	catch (...)
	{
		engine.diagnostics.recordException(705);
	}
}

juce::AudioProcessorEditor* GrmOpenLabsAudioProcessor::createEditor()
{
	return new GrmOpenLabsPluginEditor(*this);
}

void GrmOpenLabsAudioProcessor::setKnobValue(const juce::String& paramName, double value)
{
	const std::string key = paramName.toStdString();
	if (key.empty())
		return;

	const double safeVal = std::clamp(grml::dsp::sanitize(value, 0.0, 1e7), -1e7, 1e7);

	{
		std::lock_guard<std::mutex> lock(knobMutex);
		knobValues[key] = safeVal;
	}

	std::weak_ptr<std::atomic<bool>> weakAlive = aliveFlag;
	juce::MessageManager::callAsync([this, weakAlive, key, safeVal]()
		{
			const auto guard = weakAlive.lock();
			if (!guard || !guard->load(std::memory_order_acquire))
				return;

			engine.setInput(key, safeVal);
			if (solver != nullptr)
				solver->updateNodeValue(key, static_cast<float>(safeVal));
		});
}

double GrmOpenLabsAudioProcessor::getKnobValue(const juce::String& paramName, double fallbackValue) const
{
	const std::string key = paramName.toStdString();
	const double safeFallback = grml::dsp::sanitize(fallbackValue, 0.0, 1e7);
	if (key.empty())
		return safeFallback;

	std::lock_guard<std::mutex> lock(knobMutex);
	const auto it = knobValues.find(key);
	if (it != knobValues.end() && std::isfinite(it->second))
		return it->second;

	return safeFallback;
}

void GrmOpenLabsAudioProcessor::getStateInformation(juce::MemoryBlock& destData)
{
	try
	{
		juce::XmlElement xml("GrmOpenLabs");
		xml.setAttribute("grmlCode", currentGrmlSource);

		auto* knobsXml = xml.createNewChildElement("KnobValues");
		{
			std::lock_guard<std::mutex> lock(knobMutex);
			for (const auto& entry : knobValues)
			{
				auto* paramEl = knobsXml->createNewChildElement("Param");
				paramEl->setAttribute("name", juce::String(entry.first));
				paramEl->setAttribute("value", entry.second);
			}
		}

		copyXmlToBinary(xml, destData);
	}
	catch (...)
	{
		engine.diagnostics.recordException(706);
	}
}

void GrmOpenLabsAudioProcessor::setStateInformation(const void* data, int sizeInBytes)
{
	try
	{
		if (data == nullptr || sizeInBytes <= 0)
			return;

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

			if (auto* knobsXml = xml->getChildByName("KnobValues"))
			{
				for (auto* paramEl : knobsXml->getChildWithTagNameIterator("Param"))
				{
					const juce::String name = paramEl->getStringAttribute("name");
					const double val = paramEl->getDoubleAttribute("value", 0.0);
					if (name.isNotEmpty())
						setKnobValue(name, val);
				}
			}
		}
	}
	catch (...)
	{
		engine.diagnostics.recordException(707);
	}
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
	return new GrmOpenLabsAudioProcessor();
}