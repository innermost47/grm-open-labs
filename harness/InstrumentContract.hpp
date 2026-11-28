// SPDX - License - Identifier : AGPL - 3.0 - or -later
// Copyright(C) 2026 Anthony Charretier
#pragma once
#include <string>
#include <vector>
#include <unordered_map>
#include <cmath>
#include "RoomDSP.hpp"

namespace grm
{

    enum class ParamType
    {
        Float,
        Choice,
        Bool
    };

    struct ParamDef
    {
        std::string id;
        std::string name;
        ParamType type = ParamType::Float;
        float min = 0.0f;
        float max = 1.0f;
        float defaultValue = 0.0f;
        std::string unit = "";
        std::vector<std::string> choices = {};

        static ParamDef Float(std::string id, std::string name, float min, float max, float def, std::string unit = "")
        {
            return {id, name, ParamType::Float, min, max, def, unit, {}};
        }

        static ParamDef Choice(std::string id, std::string name, std::vector<std::string> choices, int defaultIndex = 0)
        {
            return {id, name, ParamType::Choice, 0.0f, (float)(choices.empty() ? 0 : choices.size() - 1), (float)defaultIndex, "", choices};
        }

        static ParamDef Bool(std::string id, std::string name, bool defaultVal = false)
        {
            return {id, name, ParamType::Bool, 0.0f, 1.0f, defaultVal ? 1.0f : 0.0f, "", {}};
        }
    };

    struct Settings
    {
        std::unordered_map<std::string, float> values;

        float get(const std::string &id, float fallback = 0.0f) const
        {
            auto it = values.find(id);
            return (it != values.end()) ? it->second : fallback;
        }

        float operator[](const std::string &id) const
        {
            return get(id, 0.0f);
        }
    };

    struct Mode
    {
        float freqHz = 440.0f;
        float decayTau = 1.0f;
        float amplitude = 1.0f;
    };

    inline float midi_to_hz(int noteNumber)
    {
        return 440.0f * std::pow(2.0f, (noteNumber - 69) / 12.0f);
    }

} // namespace grm