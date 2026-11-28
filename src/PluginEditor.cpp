// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (C) 2026 Anthony Charretier
#include "PluginEditor.h"
#include "PluginProcessor.h"

#include <algorithm>

GrmOpenLabsPluginEditor::GrmOpenLabsPluginEditor(GrmOpenLabsAudioProcessor& p)
	: AudioProcessorEditor(&p),
	processor(p),
	theme(instrument::get_instrument_theme()),
	customLookAndFeel(theme),
	keyboard(p.getKeyboardState(), juce::MidiKeyboardComponent::horizontalKeyboard),
	splitResizerBar(&splitLayout, 1, true)
{
	setLookAndFeel(&customLookAndFeel);

	leftContainer = std::make_unique<juce::Component>();
	addAndMakeVisible(*leftContainer);

	codeEditor = std::make_unique<juce::CodeEditorComponent>(codeDocument, &tokeniser);
	codeEditor->setFont(juce::FontOptions(juce::Font::getDefaultMonospacedFontName(), 13.5f, juce::Font::plain));
	codeEditor->setTabSize(4, true);
	addAndMakeVisible(*codeEditor);

	controlsView = std::make_unique<GrmlControlsView>(theme);
	if (controlsView != nullptr)
	{
		controlsView->getInitialNodeValue = [this](const std::string& nodeName, float defaultVal) -> float
			{
				return static_cast<float>(processor.getKnobValue(juce::String(nodeName), static_cast<double>(defaultVal)));
			};

		controlsView->onNodeValueChanged = [this](const std::string& nodeName, float value)
			{
				processor.setKnobValue(juce::String(nodeName), static_cast<double>(value));
				processor.getSolver().updateNodeValue(nodeName, value);
			};
	}
	addAndMakeVisible(*controlsView);

	debuggerComponent = std::make_unique<NodeDebuggerComponent>(processor, theme);
	addAndMakeVisible(*debuggerComponent);

	applyDefaultSplitProportions();
	addAndMakeVisible(splitResizerBar);

	auto setupBtn = [this](juce::TextButton& btn)
		{
			btn.setColour(juce::TextButton::buttonColourId, theme.headerBg);
			btn.setColour(juce::TextButton::textColourOffId, theme.headerText);
			addAndMakeVisible(btn);
		};

	setupBtn(btnViewCode);
	setupBtn(btnViewUI);
	setupBtn(btnViewSplit);
	setupBtn(btnCompile);
	setupBtn(btnLoad);
	setupBtn(btnExport);
	setupBtn(btnResetFactory);

	btnResetFactory.onClick = [this]
		{
			resetDebugger();
			processor.loadFactoryFile();
			codeDocument.replaceAllContent(processor.getCurrentGrmlSource());
			compileCurrentCode();
		};
	btnViewCode.onClick = [this]
		{
			currentView = ViewMode::CodeOnly;
			resized();
		};
	btnViewUI.onClick = [this]
		{
			currentView = ViewMode::UIOnly;
			resized();
		};
	btnViewSplit.onClick = [this]
		{
			currentView = ViewMode::Split;
			splitInitialized = false;
			resized();
		};

	btnCompile.onClick = [this]
		{ compileCurrentCode(); };
	btnLoad.onClick = [this]
		{ loadGrmFile(); };
	btnExport.onClick = [this]
		{ exportGrmFile(); };

	statusLabel.setFont(juce::FontOptions(12.0f, juce::Font::plain));
	statusLabel.setColour(juce::Label::textColourId, juce::Colour(0, 220, 130));
	statusLabel.setText("GRM Ready", juce::dontSendNotification);
	addAndMakeVisible(statusLabel);

	keyboard.setAvailableRange(21, 108);
	keyboard.setScrollButtonsVisible(false);
	keyboard.setColour(juce::MidiKeyboardComponent::whiteNoteColourId, theme.pianoWhiteKeys);
	keyboard.setColour(juce::MidiKeyboardComponent::blackNoteColourId, theme.pianoBlackKeys);
	keyboard.setColour(juce::MidiKeyboardComponent::keyDownOverlayColourId, theme.pianoKeyDown);
	addAndMakeVisible(keyboard);

	codeDocument.replaceAllContent(processor.getCurrentGrmlSource());
	compileCurrentCode();

	setSize(1300, 800);
	setResizable(true, true);
}

GrmOpenLabsPluginEditor::~GrmOpenLabsPluginEditor()
{
	setLookAndFeel(nullptr);
}

void GrmOpenLabsPluginEditor::resetDebugger()
{
	if (debuggerComponent != nullptr)
	{
		debuggerComponent->reset();
	}
}

void GrmOpenLabsPluginEditor::wrapLongEditorLines(int maxCols)
{
	const int limit = std::max(40, maxCols);
	juce::StringArray lines;
	lines.addLines(codeDocument.getAllContent());

	juce::String wrapped;
	for (int i = 0; i < lines.size(); ++i)
	{
		juce::String line = lines[i];
		while (line.length() > limit)
		{
			int breakAt = line.lastIndexOfChar(' ');
			if (breakAt <= limit / 2 || breakAt > limit)
				breakAt = limit;

			wrapped << line.substring(0, breakAt).trimEnd() << "\n  ";
			line = line.substring(breakAt).trimStart();
		}
		wrapped << line;
		if (i + 1 < lines.size())
			wrapped << "\n";
	}

	codeDocument.replaceAllContent(wrapped);
}

void GrmOpenLabsPluginEditor::compileCurrentCode()
{
	juce::String src = codeDocument.getAllContent();
	processor.setCurrentGrmlSource(src);

	grml::Program prog;
	std::string err;
	if (grml::Parser::parse(src.toStdString(), prog, err))
	{
		controlsView->buildWidgets(prog);
		processor.getSolver().updateProgram(prog);
		statusLabel.setColour(juce::Label::textColourId, juce::Colour(0, 220, 130));
		statusLabel.setText("Compiled successfully (" + juce::String(prog.widgets.size()) + " widgets)", juce::dontSendNotification);
	}
	else
	{
		statusLabel.setColour(juce::Label::textColourId, juce::Colours::red);
		statusLabel.setText("Compilation Error: " + juce::String(err), juce::dontSendNotification);
	}
}

void GrmOpenLabsPluginEditor::loadGrmFile()
{
	fileChooser = std::make_unique<juce::FileChooser>(
		"Select a GRML file",
		juce::File::getSpecialLocation(juce::File::userDocumentsDirectory),
		"*.grml");

	auto flags = juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles;

	fileChooser->launchAsync(flags, [this](const juce::FileChooser& fc)
		{
			auto file = fc.getResult();
			if (file.existsAsFile())
			{
				resetDebugger();
				codeDocument.replaceAllContent(file.loadFileAsString());
				compileCurrentCode();
			} });
}

void GrmOpenLabsPluginEditor::exportGrmFile()
{
	fileChooser = std::make_unique<juce::FileChooser>(
		"Export GRML file",
		juce::File::getSpecialLocation(juce::File::userDocumentsDirectory).getChildFile("my_synth.grml"),
		"*.grml");

	auto flags = juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::warnAboutOverwriting;

	fileChooser->launchAsync(flags, [this](const juce::FileChooser& fc)
		{
			auto file = fc.getResult();
			if (file != juce::File{})
			{
				if (file.getFileName().equalsIgnoreCase("factory_synth.grml"))
				{
					juce::AlertWindow::showMessageBoxAsync(
						juce::AlertWindow::WarningIcon,
						"Protected Factory File",
						"The factory file 'factory_synth.grml' cannot be overwritten.\nPlease choose a different filename to save your model.");
					return;
				}

				file.replaceWithText(codeDocument.getAllContent());
				statusLabel.setText("Exported: " + file.getFileName(), juce::dontSendNotification);
			} });
}

void GrmOpenLabsPluginEditor::paint(juce::Graphics& g)
{
	g.fillAll(theme.windowBg);

	auto toolbarArea = getLocalBounds().removeFromTop(40);
	g.setColour(theme.headerBg);
	g.fillRect(toolbarArea);
	g.setColour(theme.headerBorder);
	g.drawHorizontalLine(40, 0.0f, static_cast<float>(getWidth()));
}

void GrmOpenLabsPluginEditor::applyDefaultSplitProportions()
{
	splitLayout.setItemLayout(0, 0.15, 0.85, 0.497);
	splitLayout.setItemLayout(1, 6.0, 6.0, 6.0);
	splitLayout.setItemLayout(2, 0.15, 0.85, 0.497);
}

void GrmOpenLabsPluginEditor::resized()
{
	auto bounds = getLocalBounds();

	auto toolbar = bounds.removeFromTop(40);
	auto kbArea = bounds.removeFromBottom(80);

	keyboard.setBounds(kbArea);
	keyboard.setKeyWidth(static_cast<float>(kbArea.getWidth()) / 52.0f);

	const int btnW = 90;
	const int pad = 5;
	const int btnY = toolbar.getY() + 6;
	const int btnH = 28;

	btnViewCode.setBounds(pad, btnY, btnW, btnH);
	btnViewUI.setBounds(btnViewCode.getRight() + pad, btnY, btnW, btnH);
	btnViewSplit.setBounds(btnViewUI.getRight() + pad, btnY, btnW, btnH);

	btnCompile.setBounds(btnViewSplit.getRight() + 15, btnY, 110, btnH);
	btnResetFactory.setBounds(btnCompile.getRight() + 5, btnY, 120, btnH);
	btnLoad.setBounds(btnResetFactory.getRight() + 5, btnY, 95, btnH);
	btnExport.setBounds(btnLoad.getRight() + 5, btnY, 105, btnH);

	const int statusX = btnExport.getRight() + 15;
	const int statusW = std::max(40, toolbar.getRight() - statusX - 8);
	statusLabel.setBounds(statusX, btnY, statusW, btnH);

	if (currentView == ViewMode::CodeOnly)
	{
		codeEditor->setVisible(true);
		debuggerComponent->setVisible(true);
		controlsView->setVisible(false);
		leftContainer->setVisible(false);
		splitResizerBar.setVisible(false);

		auto codeArea = bounds.removeFromTop((bounds.getHeight() * 3) / 4);
		codeEditor->setBounds(codeArea);
		debuggerComponent->setBounds(bounds);
	}
	else if (currentView == ViewMode::UIOnly)
	{
		codeEditor->setVisible(false);
		debuggerComponent->setVisible(false);
		controlsView->setVisible(true);
		leftContainer->setVisible(false);
		splitResizerBar.setVisible(false);

		controlsView->setBounds(bounds);
	}
	else
	{
		codeEditor->setVisible(true);
		debuggerComponent->setVisible(true);
		controlsView->setVisible(true);
		leftContainer->setVisible(false);
		splitResizerBar.setVisible(true);

		const int barW = 6;
		const int minPaneW = std::min(220, std::max(80, bounds.getWidth() / 5));
		const int maxPaneW = std::max(minPaneW, bounds.getWidth() - minPaneW - barW);

		if (!splitInitialized)
		{
			const double halfW = std::clamp(bounds.getWidth() * 0.5, static_cast<double>(minPaneW), static_cast<double>(maxPaneW));
			splitLayout.setItemLayout(0, static_cast<double>(minPaneW), static_cast<double>(maxPaneW), halfW);
			splitLayout.setItemLayout(1, static_cast<double>(barW), static_cast<double>(barW), static_cast<double>(barW));
			splitLayout.setItemLayout(2, static_cast<double>(minPaneW), static_cast<double>(maxPaneW), halfW);
			splitInitialized = true;
		}

		juce::Component leftProxy;
		juce::Component* comps[] = { &leftProxy, &splitResizerBar, controlsView.get() };
		splitLayout.layOutComponents(comps, 3, bounds.getX(), bounds.getY(), bounds.getWidth(), bounds.getHeight(), false, true);

		auto leftBounds = leftProxy.getBounds();
		auto codeArea = leftBounds.removeFromTop((leftBounds.getHeight() * 3) / 4);
		codeEditor->setBounds(codeArea);
		debuggerComponent->setBounds(leftBounds);

		splitResizerBar.toFront(false);
	}
}