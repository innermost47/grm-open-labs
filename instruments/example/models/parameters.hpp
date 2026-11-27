// SPDX - License - Identifier : AGPL - 3.0 - or -later
// Copyright(C) 2026 Anthony Charretier
#pragma once
#include "InstrumentContract.hpp"
#include <vector>

namespace poc
{

    inline const std::vector<grm::ParamDef> &get_model_parameters()
    {
        static const std::vector<grm::ParamDef> defs = {
            grm::ParamDef::Choice("geometry", "Geometry", {"String (fixed ends)", "Bar (free ends)", "Membrane (circular)", "Plate (rectangular)", "Tube (open)", "Tube (closed)"}, 0),

            grm::ParamDef::Choice("exciter", "Exciter", {"Strike (Hertz contact)", "Pluck (release)", "Bow (friction)"}, 1),

            grm::ParamDef::Float("density", "Density", 1.0f, 20000.0f, 7850.0f, "kg/m³"),
            grm::ParamDef::Float("young", "Young's Modulus", 1.0e5f, 4.0e11f, 2.0e11f, "Pa"),
            grm::ParamDef::Float("poisson", "Poisson Ratio", 0.0f, 0.49f, 0.30f, ""),
            grm::ParamDef::Float("loss", "Internal Loss (1/Q)", 1.0e-5f, 0.10f, 1.0e-4f, ""),
            grm::ParamDef::Float("thickness", "Thickness / Radius", 1.0e-4f, 0.05f, 5.0e-4f, "m"),
            grm::ParamDef::Float("tension", "Tension", 1.0f, 20000.0f, 70.0f, "N"),
            grm::ParamDef::Float("aspect", "Aspect Ratio", 0.2f, 5.0f, 1.3f, ""),
            grm::ParamDef::Float("modes", "Mode Count", 4.0f, 64.0f, 40.0f, ""),
            grm::ParamDef::Float("position", "Excitation Point", 0.01f, 0.99f, 0.13f, ""),
            grm::ParamDef::Float("pickup", "Pickup Point", 0.01f, 0.99f, 0.80f, ""),
            grm::ParamDef::Float("hammer_mass", "Hammer Mass", 1.0e-4f, 1.0f, 0.01f, "kg"),
            grm::ParamDef::Float("hammer_k", "Contact Stiffness", 1.0e3f, 1.0e12f, 1.0e9f, "N/m^p"),
            grm::ParamDef::Float("hertz_p", "Hertz Exponent", 1.0f, 3.5f, 2.5f, ""),
            grm::ParamDef::Float("strike_v", "Strike Speed", 0.1f, 10.0f, 2.0f, "m/s"),
            grm::ParamDef::Float("pluck_f", "Pluck Force", 0.1f, 50.0f, 3.0f, "N"),
            grm::ParamDef::Float("bow_f", "Bow Force", 0.01f, 5.0f, 0.5f, "N"),
            grm::ParamDef::Float("bow_v", "Bow Speed", 0.01f, 2.0f, 0.2f, "m/s"),
            grm::ParamDef::Float("damper", "Damper", 0.0f, 200.0f, 30.0f, "1/s"),
            grm::ParamDef::Float("air_damp", "Air Damping", 0.0f, 20.0f, 1.0f, "1/s"),
            grm::ParamDef::Float("temperature", "Air Temperature", -20.0f, 40.0f, 20.0f, "°C"),
            grm::ParamDef::Float("distance", "Distance", 0.3f, 30.0f, 2.0f, "m"),
            grm::ParamDef::Float("room", "Room Size", 2.0f, 60.0f, 8.0f, "m"),
            grm::ParamDef::Float("absorption", "Wall Absorption", 0.01f, 1.0f, 0.2f, ""),
            grm::ParamDef::Float("level", "Output Level", -40.0f, 20.0f, 0.0f, "dB")};
        return defs;
    }

} // namespace poc