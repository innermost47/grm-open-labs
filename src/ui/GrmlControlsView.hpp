// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (C) 2026 Anthony Charretier
#pragma once

#include <juce_gui_basics/juce_gui_basics.h>
#include "GrmlEnvironment.hpp"
#include "Theme.hpp"

class GrmlControlsView : public juce::Component
{
public:
	std::function<void(const std::string&, float)> onNodeValueChanged;

	GrmlControlsView(grm::Theme& t) : theme(t)
	{
		viewport.setViewedComponent(&container, false);
		viewport.setScrollBarsShown(true, false);
		addAndMakeVisible(viewport);
	}

	void buildWidgets(const grml::Program& prog)
	{
		container.removeAllChildren();
		widgetComponents.clear();

		for (const auto& w : prog.widgets)
		{
			auto item = std::make_unique<WidgetItem>();
			item->targetNode = w.targetNode;
			item->type = w.type;

			item->label = std::make_unique<juce::Label>("", w.label);
			item->label->setFont(juce::FontOptions(12.0f, juce::Font::bold));
			item->label->setColour(juce::Label::textColourId, theme.labelText);
			item->label->setJustificationType(juce::Justification::centredLeft);
			container.addAndMakeVisible(*item->label);

			if (w.type == grml::WidgetType::Choice)
			{
				auto combo = std::make_unique<juce::ComboBox>();
				for (int i = 0; i < (int)w.options.size(); ++i)
				{
					juce::String opt = w.options[i];
					int eq = opt.indexOfChar('=');
					juce::String txt = (eq >= 0) ? opt.substring(0, eq) : opt;
					combo->addItem(txt, i + 1);
				}
				combo->setSelectedId(1, juce::dontSendNotification);
				combo->onChange = [this, node = w.targetNode, c = combo.get()]
					{
						if (onNodeValueChanged)
							onNodeValueChanged(node, (float)(c->getSelectedId() - 1));
					};
				container.addAndMakeVisible(*combo);
				item->comp = std::move(combo);
			}
			else if (w.type == grml::WidgetType::Toggle)
			{
				auto toggle = std::make_unique<juce::ToggleButton>(w.label);
				toggle->onClick = [this, node = w.targetNode, t = toggle.get()]
					{
						if (onNodeValueChanged)
							onNodeValueChanged(node, t->getToggleState() ? 1.0f : 0.0f);
					};
				container.addAndMakeVisible(*toggle);
				item->comp = std::move(toggle);
			}
			else
			{
				auto slider = std::make_unique<juce::Slider>(
					w.type == grml::WidgetType::Knob ? juce::Slider::RotaryHorizontalVerticalDrag
					: juce::Slider::LinearHorizontal,
					juce::Slider::TextBoxBelow);

				slider->setRange(w.min, w.max);

				if (w.max / (w.min > 0 ? w.min : 1.0f) > 1000.0f && w.min > 0.0f)
				{
					slider->setSkewFactorFromMidPoint(std::sqrt(w.min * w.max));
				}

				slider->setValue(w.defaultValue, juce::dontSendNotification);
				slider->setTextBoxStyle(juce::Slider::TextBoxBelow, false, 90, 18);

				slider->onValueChange = [this, node = w.targetNode, s = slider.get()] {
					if (onNodeValueChanged)
						onNodeValueChanged(node, (float)s->getValue());
					};

				if (onNodeValueChanged)
				{
					onNodeValueChanged(w.targetNode, w.defaultValue);
				}

				container.addAndMakeVisible(*slider);
				item->comp = std::move(slider);
			}

			widgetComponents.push_back(std::move(item));
		}

		resized();
	}

	void resized() override
	{
		viewport.setBounds(getLocalBounds());
		int totalW = juce::jmax(100, viewport.getMaximumVisibleWidth() - 25);
		int y = 12;

		for (auto& item : widgetComponents)
		{
			item->label->setBounds(12, y, totalW - 10, 18);
			y += 20;

			if (item->type == grml::WidgetType::Knob)
			{
				item->comp->setBounds(12, y, 95, 85);
				y += 92;
			}
			else if (item->type == grml::WidgetType::Choice)
			{
				item->comp->setBounds(12, y, juce::jmin(totalW - 10, 320), 26);
				y += 32;
			}
			else
			{
				item->comp->setBounds(12, y, totalW - 10, 32);
				y += 38;
			}
		}

		container.setSize(totalW, y + 20);
	}

private:
	struct WidgetItem
	{
		std::string targetNode;
		grml::WidgetType type;
		std::unique_ptr<juce::Label> label;
		std::unique_ptr<juce::Component> comp;
	};

	grm::Theme& theme;
	juce::Viewport viewport;
	juce::Component container;
	std::vector<std::unique_ptr<WidgetItem>> widgetComponents;
};