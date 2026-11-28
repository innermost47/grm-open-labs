// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (C) 2026 Anthony Charretier
#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_audio_utils/juce_audio_utils.h>
#include <juce_gui_extra/juce_gui_extra.h>
#include "GrmlTokeniser.hpp"
#include "GrmlControlsView.hpp"
#include "NodeDebuggerComponent.hpp"
#include "Theme.hpp"

class GrmOpenLabsAudioProcessor;

class GrmOpenLabsPluginEditor : public juce::AudioProcessorEditor
{
public:
	GrmOpenLabsPluginEditor(GrmOpenLabsAudioProcessor &p);
	~GrmOpenLabsPluginEditor() override;

	void paint(juce::Graphics &g) override;
	void resized() override;
	void resetDebugger();
	void wrapLongEditorLines(int maxCols = 96);

private:
	void compileCurrentCode();
	void loadGrmFile();
	void exportGrmFile();
	void applyDefaultSplitProportions();

	GrmOpenLabsAudioProcessor &processor;
	grm::Theme theme;
	grm::CustomLookAndFeel customLookAndFeel;

	bool splitInitialized = false;

	juce::TextButton btnViewCode{"CODE"};
	juce::TextButton btnViewUI{"CONTROLS"};
	juce::TextButton btnViewSplit{"SPLIT"};
	juce::TextButton btnCompile{"RELOAD / RUN"};
	juce::TextButton btnLoad{"OPEN .GRM"};
	juce::TextButton btnExport{"EXPORT .GRM"};
	juce::TextButton btnResetFactory{"RESET FACTORY"};
	juce::Label statusLabel;

	enum class ViewMode
	{
		CodeOnly,
		UIOnly,
		Split
	};
	ViewMode currentView = ViewMode::Split;

	juce::CodeDocument codeDocument;
	GrmlTokeniser tokeniser;
	std::unique_ptr<juce::CodeEditorComponent> codeEditor;

	std::unique_ptr<GrmlControlsView> controlsView;

	juce::MidiKeyboardComponent keyboard;

	std::unique_ptr<juce::FileChooser> fileChooser;

	std::unique_ptr<NodeDebuggerComponent> debuggerComponent;
	juce::StretchableLayoutManager splitLayout;
	juce::StretchableLayoutResizerBar splitResizerBar;
	std::unique_ptr<juce::Component> leftContainer;

	JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(GrmOpenLabsPluginEditor)
};