// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (C) 2026 Anthony Charretier
#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_audio_utils/juce_audio_utils.h>
#include "AgnosticEngine.hpp"
#include "DynamicSolverThread.hpp"
#include "Mailbox.hpp"

class GrmOpenLabsAudioProcessor : public juce::AudioProcessor
{
public:
	GrmOpenLabsAudioProcessor();
	~GrmOpenLabsAudioProcessor() override;

	void prepareToPlay(double sampleRate, int samplesPerBlock) override;
	void releaseResources() override;
	void processBlock(juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

	juce::AudioProcessorEditor* createEditor() override;
	bool hasEditor() const override { return true; }
	const juce::String getName() const override { return "GRM Open Labs"; }
	bool acceptsMidi() const override { return true; }
	bool producesMidi() const override { return false; }
	double getTailLengthSeconds() const override { return 0.0; }

	int getNumPrograms() override { return 1; }
	int getCurrentProgram() override { return 0; }
	void setCurrentProgram(int) override {}
	const juce::String getProgramName(int) override { return {}; }
	void changeProgramName(int, const juce::String&) override {}

	void getStateInformation(juce::MemoryBlock& destData) override;
	void setStateInformation(const void* data, int sizeInBytes) override;

	juce::MidiKeyboardState& getKeyboardState() { return keyboardState; }
	grm::DynamicSolverThread& getSolver() { return *solver; }

	juce::String getCurrentGrmlSource() const { return currentGrmlSource; }
	void setCurrentGrmlSource(const juce::String& src) { currentGrmlSource = src; }

	void loadFactoryFile();
	static juce::File findFactoryFile();

	bool getEngineTelemetry(std::unordered_map<std::string, double>& dest)
	{
		return engine.getTelemetry(dest);
	}

	void setKnobValue(const juce::String& paramName, double value);
	double getKnobValue(const juce::String& paramName, double fallbackValue = 0.0) const;

private:
	mutable std::mutex knobMutex;
	std::map<std::string, double> knobValues;
	grmg::Mailbox<grm::DynamicGraphModel> mailbox;
	std::unique_ptr<grm::DynamicSolverThread> solver;
	grm::AgnosticEngine engine;

	juce::MidiKeyboardState keyboardState;
	juce::String currentGrmlSource;

	int activeNote = -1;
	double currentPitchBend = 0.0;

	std::shared_ptr<std::atomic<bool>> aliveFlag = std::make_shared<std::atomic<bool>>(true);

	JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(GrmOpenLabsAudioProcessor)
};