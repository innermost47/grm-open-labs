// SPDX - License - Identifier : AGPL - 3.0 - or -later
// Copyright(C) 2026 Anthony Charretier
#pragma once
#include "InstrumentContract.hpp"
#include <vector>

namespace instrument
{

    inline const std::vector<grm::ParamDef> &get_model_parameters()
    {
        static const std::vector<grm::ParamDef> defs = []
        {
            std::vector<grm::ParamDef> p;

            p.push_back(grm::ParamDef::Choice("exc_type", "Exciter Type", {"Strike", "Pluck", "Bow"}, 0));
            p.push_back(grm::ParamDef::Choice("exc_target", "Strike Target", {"Module 1", "Module 2", "Module 3", "Module 4", "All"}, 0));
            p.push_back(grm::ParamDef::Float("exc_speed", "Strike Speed", 0.1f, 15.0f, 3.0f, "m/s"));
            p.push_back(grm::ParamDef::Float("exc_stiff", "Impact Stiff.", 1e3f, 1e11f, 5e9f, "N/m"));
            p.push_back(grm::ParamDef::Float("exc_mass", "Hammer Mass", 0.001f, 0.5f, 0.01f, "kg"));
            p.push_back(grm::ParamDef::Float("exc_pluck_f", "Pluck Force", 0.1f, 50.0f, 5.0f, "N"));
            p.push_back(grm::ParamDef::Float("exc_bow_f", "Bow Force", 0.01f, 5.0f, 0.5f, "N"));

            const std::vector<std::string> geoms = {
                "Off", "String (1D)", "Bar (Beam)", "Membrane", "Disc (Cymbal/Bell)", "Plate (2D)", "Acoustic Tube"};

            for (int i = 1; i <= 4; ++i)
            {
                std::string prefix = "m" + std::to_string(i) + "_";
                int defGeom = (i == 1) ? 1 : ((i == 2) ? 5 : 0);

                p.push_back(grm::ParamDef::Choice(prefix + "geom", "Topology", geoms, defGeom));
                p.push_back(grm::ParamDef::Float(prefix + "pitch", "Semitones", -24.0f, 24.0f, 0.0f, "st"));
                p.push_back(grm::ParamDef::Float(prefix + "shape_z", "Shape Z", 0.0f, 1.0f, 0.0f, ""));
                p.push_back(grm::ParamDef::Float(prefix + "thickness", "Thickness", 0.0001f, 0.05f, 0.001f, "m"));
                p.push_back(grm::ParamDef::Float(prefix + "density", "Density", 500.0f, 15000.0f, 7850.0f, "kg/m³"));
                p.push_back(grm::ParamDef::Float(prefix + "young", "Young Mod.", 1e8f, 4e11f, 2e11f, "Pa"));
                p.push_back(grm::ParamDef::Float(prefix + "loss", "Loss (1/Q)", 1e-5f, 0.05f, 5e-4f, ""));
                p.push_back(grm::ParamDef::Float(prefix + "tension", "Tension", 5.0f, 5000.0f, 80.0f, "N"));
                p.push_back(grm::ParamDef::Float(prefix + "pos", "In Position", 0.01f, 0.99f, 0.15f, ""));
                p.push_back(grm::ParamDef::Float(prefix + "pickup", "Out Pickup", 0.01f, 0.99f, 0.80f, ""));
                p.push_back(grm::ParamDef::Float(prefix + "out_mix", "Out Send", 0.0f, 1.0f, (i == 1 || i == 2) ? 0.7f : 0.0f, ""));
            }

            p.push_back(grm::ParamDef::Float("coup_1_2", "Coupling 1 -> 2", 0.0f, 1.0f, 0.5f, ""));
            p.push_back(grm::ParamDef::Float("coup_2_3", "Coupling 2 -> 3", 0.0f, 1.0f, 0.0f, ""));
            p.push_back(grm::ParamDef::Float("coup_3_4", "Coupling 3 -> 4", 0.0f, 1.0f, 0.0f, ""));
            p.push_back(grm::ParamDef::Float("coup_1_3", "Direct 1 -> 3", 0.0f, 1.0f, 0.0f, ""));

            p.push_back(grm::ParamDef::Float("coup_room", "Room Size", 2.0f, 50.0f, 8.0f, "m"));
            p.push_back(grm::ParamDef::Float("coup_absorp", "Absorption", 0.01f, 1.0f, 0.25f, ""));
            p.push_back(grm::ParamDef::Float("coup_level", "Master Level", -30.0f, 12.0f, 0.0f, "dB"));

            return p;
        }();

        return defs;
    }

} // namespace instrument