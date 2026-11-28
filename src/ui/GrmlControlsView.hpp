// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (C) 2026 Anthony Charretier
#pragma once

#include <algorithm>
#include <cmath>
#include <functional>
#include <memory>
#include <string>
#include <vector>
#include <juce_gui_basics/juce_gui_basics.h>
#include "GrmlEnvironment.hpp"
#include "Theme.hpp"

class GrmlControlsView : public juce::Component
{
public:
	std::function<void(const std::string&, float)> onNodeValueChanged;
	std::function<float(const std::string&, float)> getInitialNodeValue;

	explicit GrmlControlsView(grm::Theme& t) : theme(t)
	{
		viewport.setViewedComponent(&container, false);
		viewport.setScrollBarsShown(true, false, true, false);
		viewport.setScrollBarThickness(12);
		addAndMakeVisible(viewport);
	}

	void buildWidgets(const grml::Program& prog)
	{
		container.removeAllChildren();
		compactCards.clear();
		fullWidthRows.clear();

		for (const auto& w : prog.widgets)
		{
			const float startVal = resolveStartValue(w.targetNode, w.defaultValue);

			if (w.type == grml::WidgetType::Knob || w.type == grml::WidgetType::Toggle)
			{
				auto card = std::make_unique<CompactCard>();
				card->targetNode = w.targetNode;
				card->type = w.type;

				card->label = std::make_unique<juce::Label>("", w.label);
				card->label->setFont(juce::FontOptions(11.5f, juce::Font::bold));
				card->label->setColour(juce::Label::textColourId, theme.labelText);
				card->label->setJustificationType(juce::Justification::centred);
				card->addAndMakeVisible(*card->label);

				if (w.type == grml::WidgetType::Knob)
				{
					auto slider = std::make_unique<juce::Slider>(
						juce::Slider::RotaryHorizontalVerticalDrag,
						juce::Slider::TextBoxBelow);

					configureRange(*slider, w);
					slider->setValue(static_cast<double>(startVal), juce::dontSendNotification);
					slider->setTextBoxStyle(juce::Slider::TextBoxBelow, false, 78, 17);

					slider->onValueChange = [this, node = w.targetNode, s = slider.get()]
						{
							if (onNodeValueChanged)
								onNodeValueChanged(node, static_cast<float>(s->getValue()));
						};

					card->addAndMakeVisible(*slider);
					card->comp = std::move(slider);
				}
				else
				{
					auto toggle = std::make_unique<juce::ToggleButton>();
					toggle->setToggleState(startVal > 0.5f, juce::dontSendNotification);
					toggle->onClick = [this, node = w.targetNode, btn = toggle.get()]
						{
							if (onNodeValueChanged)
								onNodeValueChanged(node, btn->getToggleState() ? 1.0f : 0.0f);
						};

					card->addAndMakeVisible(*toggle);
					card->comp = std::move(toggle);
				}

				if (onNodeValueChanged)
					onNodeValueChanged(w.targetNode, startVal);

				container.addAndMakeVisible(*card);
				compactCards.push_back(std::move(card));
			}
			else
			{
				auto row = std::make_unique<FullRow>();
				row->targetNode = w.targetNode;
				row->type = w.type;

				row->label = std::make_unique<juce::Label>("", w.label);
				row->label->setFont(juce::FontOptions(12.0f, juce::Font::bold));
				row->label->setColour(juce::Label::textColourId, theme.labelText);
				row->label->setJustificationType(juce::Justification::centredLeft);
				row->addAndMakeVisible(*row->label);

				if (w.type == grml::WidgetType::Choice)
				{
					auto combo = std::make_unique<juce::ComboBox>();
					for (int i = 0; i < static_cast<int>(w.options.size()); ++i)
					{
						const juce::String opt = w.options[static_cast<size_t>(i)];
						const int eq = opt.indexOfChar('=');
						const juce::String txt = (eq >= 0) ? opt.substring(0, eq).trim() : opt.trim();
						combo->addItem(txt, i + 1);
					}

					const int defaultIdx = std::clamp(
						static_cast<int>(std::lround(startVal)) + 1,
						1,
						std::max(1, combo->getNumItems()));
					if (combo->getNumItems() > 0)
						combo->setSelectedId(defaultIdx, juce::dontSendNotification);

					combo->onChange = [this, node = w.targetNode, c = combo.get()]
						{
							if (onNodeValueChanged)
								onNodeValueChanged(node, static_cast<float>(c->getSelectedId() - 1));
						};

					row->addAndMakeVisible(*combo);
					row->comp = std::move(combo);
				}
				else
				{
					auto slider = std::make_unique<juce::Slider>(
						juce::Slider::LinearHorizontal,
						juce::Slider::TextBoxRight);

					configureRange(*slider, w);
					slider->setValue(static_cast<double>(startVal), juce::dontSendNotification);
					slider->setTextBoxStyle(juce::Slider::TextBoxRight, false, 84, 20);

					slider->onValueChange = [this, node = w.targetNode, s = slider.get()]
						{
							if (onNodeValueChanged)
								onNodeValueChanged(node, static_cast<float>(s->getValue()));
						};

					row->addAndMakeVisible(*slider);
					row->comp = std::move(slider);
				}

				if (onNodeValueChanged)
					onNodeValueChanged(w.targetNode, startVal);

				container.addAndMakeVisible(*row);
				fullWidthRows.push_back(std::move(row));
			}
		}

		resized();
	}

	void resized() override
	{
		viewport.setBounds(getLocalBounds());

		constexpr int kRightScrollGutter = 28;
		constexpr int kLeftPad = 12;
		constexpr int kGap = 8;

		const int usableViewportW = std::max(160, viewport.getMaximumVisibleWidth() - kRightScrollGutter);
		const int contentW = std::max(140, usableViewportW - kLeftPad - kGap);

		int y = 12;

		if (!fullWidthRows.empty())
		{
			for (auto& row : fullWidthRows)
			{
				const int rowH = (row->type == grml::WidgetType::Choice) ? 50 : 42;
				row->setBounds(kLeftPad, y, contentW, rowH);
				row->layoutChildren();
				y += rowH + kGap;
			}
		}

		if (!compactCards.empty())
		{
			constexpr float kCardW = 104.0f;
			constexpr float kCardH = 106.0f;

			juce::FlexBox knobFlex;
			knobFlex.flexDirection = juce::FlexBox::Direction::row;
			knobFlex.flexWrap = juce::FlexBox::Wrap::wrap;
			knobFlex.justifyContent = juce::FlexBox::JustifyContent::flexStart;
			knobFlex.alignContent = juce::FlexBox::AlignContent::flexStart;

			for (auto& card : compactCards)
			{
				juce::FlexItem flexItem(*card);
				flexItem.minWidth = kCardW;
				flexItem.maxWidth = kCardW;
				flexItem.minHeight = kCardH;
				flexItem.maxHeight = kCardH;
				flexItem.margin = juce::FlexItem::Margin(4.0f, 6.0f, 4.0f, 0.0f);
				knobFlex.items.add(flexItem);
			}

			const int cols = std::max(1, static_cast<int>(std::floor((contentW + 6.0f) / (kCardW + 6.0f))));
			const int rows = static_cast<int>(std::ceil(static_cast<double>(compactCards.size()) / cols));
			const int flexHeight = rows * static_cast<int>(kCardH + 8.0f) + 8;

			knobFlex.performLayout(juce::Rectangle<float>(
				static_cast<float>(kLeftPad),
				static_cast<float>(y),
				static_cast<float>(contentW),
				static_cast<float>(flexHeight)));

			for (auto& card : compactCards)
				card->layoutChildren();

			y += flexHeight + 12;
		}

		container.setSize(usableViewportW, y + 24);
	}

private:
	struct CompactCard : public juce::Component
	{
		std::string targetNode;
		grml::WidgetType type = grml::WidgetType::Knob;
		std::unique_ptr<juce::Label> label;
		std::unique_ptr<juce::Component> comp;

		void layoutChildren()
		{
			auto bounds = getLocalBounds();
			if (label)
				label->setBounds(bounds.removeFromTop(18));
			if (comp)
				comp->setBounds(bounds.reduced(2));
		}
	};

	struct FullRow : public juce::Component
	{
		std::string targetNode;
		grml::WidgetType type = grml::WidgetType::Slider;
		std::unique_ptr<juce::Label> label;
		std::unique_ptr<juce::Component> comp;

		void layoutChildren()
		{
			auto bounds = getLocalBounds();
			if (label)
				label->setBounds(bounds.removeFromTop(18));
			if (comp)
				comp->setBounds(bounds.reduced(0, 2));
		}
	};

	float resolveStartValue(const std::string& nodeName, float defaultVal) const
	{
		if (getInitialNodeValue)
		{
			const float candidate = getInitialNodeValue(nodeName, defaultVal);
			if (std::isfinite(candidate))
				return candidate;
		}
		return std::isfinite(defaultVal) ? defaultVal : 0.0f;
	}

	static void configureRange(juce::Slider& slider, const grml::WidgetBinding& w)
	{
		const double lo = static_cast<double>(w.min);
		const double hi = static_cast<double>(w.max);
		slider.setRange(lo, hi);

		if (lo > 0.0 && hi > lo && (hi / lo) > 1000.0)
			slider.setSkewFactorFromMidPoint(std::sqrt(lo * hi));
	}

	grm::Theme& theme;
	juce::Viewport viewport;
	juce::Component container;
	std::vector<std::unique_ptr<CompactCard>> compactCards;
	std::vector<std::unique_ptr<FullRow>> fullWidthRows;
};