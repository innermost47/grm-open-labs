// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (C) 2026 Anthony Charretier
#include "PluginEditor.h"
#include "PluginProcessor.h"

GrmOpenLabsPluginEditor::GrmOpenLabsPluginEditor(GrmOpenLabsAudioProcessor& p)
	: AudioProcessorEditor(&p),
	processor(p),
	theme(instrument::get_instrument_theme()),
	customLookAndFeel(theme),
	keyboard(p.getKeyboardState(), juce::MidiKeyboardComponent::horizontalKeyboard)
{
	setLookAndFeel(&customLookAndFeel);

	codeEditor = std::make_unique<juce::CodeEditorComponent>(codeDocument, &tokeniser);
	addAndMakeVisible(*codeEditor);

	controlsView = std::make_unique<GrmlControlsView>(theme);
	controlsView->onNodeValueChanged = [this](const std::string& node, float val)
		{
			processor.getSolver().updateNodeValue(node, val);
		};
	addAndMakeVisible(*controlsView);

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
			processor.loadFactoryFile();
			codeDocument.replaceAllContent(processor.getCurrentGrmlSource());
			compileCurrentCode();
		};
	btnViewCode.onClick = [this]
		{ currentView = ViewMode::CodeOnly; resized(); };
	btnViewUI.onClick = [this]
		{ currentView = ViewMode::UIOnly; resized(); };
	btnViewSplit.onClick = [this]
		{ currentView = ViewMode::Split; resized(); };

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

	debuggerComponent = std::make_unique<NodeDebuggerComponent>(processor, theme);
	addAndMakeVisible(*debuggerComponent);

	setSize(1300, 800);
	setResizable(true, true);
}

GrmOpenLabsPluginEditor::~GrmOpenLabsPluginEditor()
{
	setLookAndFeel(nullptr);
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
	g.drawHorizontalLine(40, 0.0f, (float)getWidth());
}

void GrmOpenLabsPluginEditor::resized()
{
	auto bounds = getLocalBounds();

	auto kbArea = bounds.removeFromBottom(80);
	keyboard.setBounds(kbArea);
	keyboard.setKeyWidth((float)kbArea.getWidth() / 52.0f);

	auto toolbar = bounds.removeFromTop(40);
	int btnW = 90;
	int pad = 5;
	btnViewCode.setBounds(pad, 6, btnW, 28);
	btnViewUI.setBounds(btnViewCode.getRight() + pad, 6, btnW, 28);
	btnViewSplit.setBounds(btnViewUI.getRight() + pad, 6, btnW, 28);

	btnCompile.setBounds(btnViewSplit.getRight() + 15, 6, 110, 28);
	btnResetFactory.setBounds(btnCompile.getRight() + 5, 6, 120, 28);
	btnLoad.setBounds(btnResetFactory.getRight() + 5, 6, 95, 28);
	btnExport.setBounds(btnLoad.getRight() + 5, 6, 105, 28);
	statusLabel.setBounds(btnExport.getRight() + 15, 6, 300, 28);

	if (currentView == ViewMode::CodeOnly)
	{
		codeEditor->setVisible(true);
		debuggerComponent->setVisible(true);
		controlsView->setVisible(false);

		auto codeArea = bounds.removeFromTop((bounds.getHeight() * 3) / 4);
		codeEditor->setBounds(codeArea);
		debuggerComponent->setBounds(bounds);
	}
	else if (currentView == ViewMode::UIOnly)
	{
		codeEditor->setVisible(false);
		debuggerComponent->setVisible(false);
		controlsView->setVisible(true);
		controlsView->setBounds(bounds);
	}
	else
	{
		codeEditor->setVisible(true);
		debuggerComponent->setVisible(true);
		controlsView->setVisible(true);

		int halfW = bounds.getWidth() / 2;
		auto leftArea = bounds.removeFromLeft(halfW);

		auto codeArea = leftArea.removeFromTop((leftArea.getHeight() * 3) / 4);
		codeEditor->setBounds(codeArea);
		debuggerComponent->setBounds(leftArea);

		controlsView->setBounds(bounds);
	}
}