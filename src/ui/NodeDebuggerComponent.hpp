// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (C) 2026 Anthony Charretier
#pragma once

#include <juce_gui_basics/juce_gui_basics.h>
#include <unordered_map>
#include <string>
#include "PluginProcessor.h"
#include "Theme.hpp"

class NodeDebuggerComponent : public juce::Component, public juce::Timer
{
public:
	NodeDebuggerComponent(GrmOpenLabsAudioProcessor& p, grm::Theme& t)
		: processor(p), theme(t), contentComp(t)
	{
		addAndMakeVisible(viewport);
		viewport.setViewedComponent(&contentComp, false);
		viewport.setScrollBarsShown(true, true);

		addAndMakeVisible(copyButton);
		copyButton.setButtonText("COPY ALL");
		copyButton.setColour(juce::TextButton::buttonColourId, theme.columnBg);
		copyButton.setColour(juce::TextButton::textColourOffId, theme.headerText);
		copyButton.onClick = [this]() {
			juce::String allText;
			for (const auto& kv : latestValues)
			{
				allText << kv.first << " = " << juce::String::formatted("%g", kv.second) << "\n";
			}
			juce::SystemClipboard::copyTextToClipboard(allText);
			};

		startTimerHz(1);
	}

	~NodeDebuggerComponent() override
	{
		stopTimer();
	}

	void timerCallback() override
	{
		if (processor.getEngineTelemetry(latestValues))
		{
			contentComp.setValues(latestValues);
			resized();
		}
	}

	void paint(juce::Graphics& g) override
	{
		g.fillAll(theme.headerBg);
		g.setColour(theme.headerBorder);
		g.drawRect(getLocalBounds(), 1);

		g.fillRect(juce::Rectangle<int>(0, 0, getWidth(), 26));

		g.setColour(theme.headerText);
		g.setFont(juce::FontOptions(11.0f, juce::Font::bold));
		g.drawText(" RT MODEL DEBUGGER", 8, 4, getWidth() - 90, 18, juce::Justification::left);
	}

	void resized() override
	{
		int headerH = 26;
		copyButton.setBounds(getWidth() - 85, 3, 80, 20);
		viewport.setBounds(0, headerH, getWidth(), getHeight() - headerH);

		int rowH = 18;
		int totalContentH = std::max(viewport.getHeight(), (int)latestValues.size() * rowH + 30);
		contentComp.setSize(juce::jmax(viewport.getWidth() - 16, 280), totalContentH);
	}

private:
	GrmOpenLabsAudioProcessor& processor;
	grm::Theme& theme;
	std::unordered_map<std::string, double> latestValues;

	class DebuggerContentComponent : public juce::Component
	{
	public:
		DebuggerContentComponent(grm::Theme& t) : theme(t) {}

		void setValues(const std::unordered_map<std::string, double>& vals)
		{
			values = vals;
			repaint();
		}

		void paint(juce::Graphics& g) override
		{
			g.setColour(theme.labelText);
			g.setFont(juce::FontOptions(11.0f, juce::Font::plain));

			int y = 6;
			int rowH = 18;
			for (const auto& kv : values)
			{
				juce::String line = juce::String(kv.first) + " = " + juce::String::formatted("%g", kv.second);
				g.drawText(line, 8, y, getWidth() - 16, rowH, juce::Justification::centredLeft);
				y += rowH;
			}

			if (values.empty())
			{
				g.drawText("Waiting for audio engine & active nodes...", 8, y, getWidth() - 16, rowH, juce::Justification::centredLeft);
			}
		}

	private:
		grm::Theme& theme;
		std::unordered_map<std::string, double> values;
	};

	juce::Viewport viewport;
	DebuggerContentComponent contentComp;
	juce::TextButton copyButton;
};