// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (C) 2026 Anthony Charretier
#pragma once

#include <juce_gui_basics/juce_gui_basics.h>
#include <algorithm>
#include <cmath>
#include <string>
#include <unordered_map>
#include "PluginProcessor.h"
#include "Theme.hpp"

class NodeDebuggerComponent : public juce::Component, public juce::Timer
{
public:
	NodeDebuggerComponent(GrmOpenLabsAudioProcessor &p, grm::Theme &t)
		: processor(p), theme(t), contentComp(t)
	{
		addAndMakeVisible(viewport);
		viewport.setViewedComponent(&contentComp, false);
		viewport.setScrollBarsShown(true, true);

		addAndMakeVisible(resetButton);
		resetButton.setButtonText("RESET");
		resetButton.setColour(juce::TextButton::buttonColourId, theme.columnBg);
		resetButton.setColour(juce::TextButton::textColourOffId, theme.headerText);
		resetButton.onClick = [this]()
		{
			reset();
		};

		addAndMakeVisible(copyButton);
		copyButton.setButtonText("COPY ALL");
		copyButton.setColour(juce::TextButton::buttonColourId, theme.columnBg);
		copyButton.setColour(juce::TextButton::textColourOffId, theme.headerText);
		copyButton.onClick = [this]()
		{
			juce::String allText;
			for (const auto &kv : latestValues)
			{
				allText << kv.first << " = " << juce::String::formatted("%g", kv.second) << "\n";
			}
			juce::SystemClipboard::copyTextToClipboard(allText);

			copiedTicksRemaining = 3;
			copyButton.setButtonText("COPIED");
			copyButton.setColour(juce::TextButton::buttonColourId, juce::Colour(30, 120, 75));
			copyButton.setColour(juce::TextButton::textColourOffId, juce::Colours::white);
		};

		startTimerHz(1);
	}

	~NodeDebuggerComponent() override
	{
		stopTimer();
	}

	void reset()
	{
		latestValues.clear();
		copiedTicksRemaining = 0;
		copyButton.setButtonText("COPY ALL");
		copyButton.setColour(juce::TextButton::buttonColourId, theme.columnBg);
		copyButton.setColour(juce::TextButton::textColourOffId, theme.headerText);
		contentComp.clear();
		resized();
		repaint();
	}

	void timerCallback() override
	{
		if (copiedTicksRemaining > 0)
		{
			--copiedTicksRemaining;
			if (copiedTicksRemaining == 0)
			{
				copyButton.setButtonText("COPY ALL");
				copyButton.setColour(juce::TextButton::buttonColourId, theme.columnBg);
				copyButton.setColour(juce::TextButton::textColourOffId, theme.headerText);
			}
		}

		if (processor.getEngineTelemetry(latestValues))
		{
			contentComp.setValues(latestValues);
			resized();
		}
	}

	void paint(juce::Graphics &g) override
	{
		g.fillAll(theme.headerBg);
		g.setColour(theme.headerBorder);
		g.drawRect(getLocalBounds(), 1);

		g.fillRect(juce::Rectangle<int>(0, 0, getWidth(), 26));

		g.setColour(theme.headerText);
		g.setFont(juce::FontOptions(11.0f, juce::Font::bold));
		g.drawText(" RT MODEL DEBUGGER", 8, 4, std::max(40, getWidth() - 165), 18, juce::Justification::left);
	}

	void resized() override
	{
		constexpr int headerH = 26;
		copyButton.setBounds(getWidth() - 84, 3, 78, 20);
		resetButton.setBounds(getWidth() - 152, 3, 64, 20);
		viewport.setBounds(0, headerH, getWidth(), std::max(0, getHeight() - headerH));

		constexpr int rowH = 18;
		const int totalContentH = std::max(viewport.getHeight(), static_cast<int>(latestValues.size()) * rowH + 24);
		contentComp.setSize(juce::jmax(viewport.getWidth() - 16, 280), totalContentH);
	}

private:
	GrmOpenLabsAudioProcessor &processor;
	grm::Theme &theme;
	std::unordered_map<std::string, double> latestValues;
	int copiedTicksRemaining = 0;

	class DebuggerContentComponent : public juce::Component
	{
	public:
		explicit DebuggerContentComponent(grm::Theme &t) : theme(t) {}

		void setValues(const std::unordered_map<std::string, double> &vals)
		{
			values = vals;
			repaint();
		}

		void clear()
		{
			values.clear();
			repaint();
		}

		void paint(juce::Graphics &g) override
		{
			g.setFont(juce::FontOptions(11.5f, juce::Font::plain));

			int y = 6;
			constexpr int rowH = 18;

			if (values.empty())
			{
				g.setColour(theme.labelText.withAlpha(0.65f));
				g.drawText("Waiting for audio engine & active nodes...", 8, y, getWidth() - 16, rowH, juce::Justification::centredLeft);
				return;
			}

			for (const auto &kv : values)
			{
				const double v = kv.second;
				juce::Colour valColour = colourForValue(v);

				const juce::String nameStr = juce::String(kv.first) + " = ";
				const juce::String valStr = juce::String::formatted("%g", v);

				g.setColour(theme.labelText);
				const int nameW = g.getCurrentFont().getStringWidth(nameStr);
				g.drawText(nameStr, 8, y, nameW + 4, rowH, juce::Justification::centredLeft);

				g.setColour(valColour);
				g.drawText(valStr, 8 + nameW + 4, y, std::max(40, getWidth() - 20 - nameW), rowH, juce::Justification::centredLeft);

				y += rowH;
			}
		}

	private:
		juce::Colour colourForValue(double v) const noexcept
		{
			if (!std::isfinite(v) || std::abs(v) > 1e6)
				return juce::Colour(255, 85, 85);
			if (std::abs(v) < 1e-12)
				return juce::Colour(135, 145, 160);
			if (v > 0.0)
				return juce::Colour(80, 220, 140);
			return juce::Colour(255, 185, 75);
		}

		grm::Theme &theme;
		std::unordered_map<std::string, double> values;
	};

	juce::Viewport viewport;
	DebuggerContentComponent contentComp;
	juce::TextButton resetButton;
	juce::TextButton copyButton;
};