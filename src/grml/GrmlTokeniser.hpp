// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (C) 2026 Anthony Charretier
#pragma once

#include <juce_gui_extra/juce_gui_extra.h>

class GrmlTokeniser : public juce::CodeTokeniser
{
public:
    enum TokenType
    {
        tokenError = 0,
        tokenComment,
        tokenKeyword,
        tokenWidget,
        tokenIdentifier,
        tokenNumber,
        tokenOperator,
        tokenString
    };

    int readNextToken(juce::CodeDocument::Iterator &source) override
    {
        source.skipWhitespace();
        auto c = source.nextChar();

        if (c == 0)
            return 0;

        if (c == '#')
        {
            source.skipToEndOfLine();
            return tokenComment;
        }

        if (c == '"')
        {
            while (auto next = source.nextChar())
            {
                if (next == '"')
                    break;
            }
            return tokenString;
        }

        if (juce::CharacterFunctions::isDigit(c) || c == '.')
        {
            while (juce::CharacterFunctions::isDigit(source.peekNextChar()) || source.peekNextChar() == '.')
                source.nextChar();
            return tokenNumber;
        }

        if (juce::CharacterFunctions::isLetter(c) || c == '_')
        {
            juce::String ident(c);
            while (juce::CharacterFunctions::isLetterOrDigit(source.peekNextChar()) || source.peekNextChar() == '_')
                ident << source.nextChar();

            if (ident == "node" || ident == "relate" || ident == "observe" || ident == "input" ||
                ident == "var" || ident == "set" || ident == "when" || ident == "network" ||
                ident == "call" || ident == "use" || ident == "signed" || ident == "positive" ||
                ident == "output" || ident == "rail")
                return tokenKeyword;

            if (ident == "widget" || ident == "column" || ident == "row" || ident == "tabs")
                return tokenWidget;

            return tokenIdentifier;
        }

        return tokenOperator;
    }

    juce::CodeEditorComponent::ColourScheme getDefaultColourScheme() override
    {
        struct Type
        {
            const char *name;
            juce::Colour colour;
        };

        const Type types[] =
            {
                {"Error", juce::Colours::red},
                {"Comment", juce::Colour(110, 125, 140)},
                {"Keyword", juce::Colour(0, 180, 255)},
                {"Widget", juce::Colour(245, 170, 60)},
                {"Identifier", juce::Colour(220, 225, 230)},
                {"Number", juce::Colour(140, 220, 110)},
                {"Operator", juce::Colour(255, 120, 120)},
                {"String", juce::Colour(230, 210, 140)}};

        juce::CodeEditorComponent::ColourScheme cs;

        for (auto &t : types)
            cs.set(t.name, t.colour);

        return cs;
    }
};