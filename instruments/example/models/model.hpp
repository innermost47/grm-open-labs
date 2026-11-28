// SPDX - License - Identifier : AGPL - 3.0 - or -later
// Copyright(C) 2026 Anthony Charretier
#pragma once
#include "InstrumentContract.hpp"

namespace instrument
{

    constexpr int NUM_MODULES = 4;
    constexpr int MODES_PER_MODULE = 24;
    constexpr int MAX_VOICES = 8;

    enum ModuleGeom
    {
        GEOM_OFF = 0,
        GEOM_STRING,
        GEOM_BAR,
        GEOM_MEMBRANE,
        GEOM_DISC,
        GEOM_PLATE,
        GEOM_TUBE
    };

    struct BodyModuleParams
    {
        int geom = GEOM_OFF;
        double pitchOffset = 0.0;
        double shape_z = 0.0;
        double thickness = 0.001;
        double density = 7850.0;
        double young = 2e11;
        double loss = 1e-4;
        double tension = 80.0;
        double pos = 0.15;
        double pickup = 0.8;
        double outMix = 0.0;
    };

    struct ExciterParams
    {
        int type = 0;
        int target = 0;
        double speed = 3.0;
        double stiffness = 5e9;
        double mass = 0.01;
        double pluck_f = 5.0;
        double bow_f = 0.5;
    };

    struct CouplingMatrix
    {
        double c12 = 0.0;
        double c23 = 0.0;
        double c34 = 0.0;
        double c13 = 0.0;
    };

    struct RoomConfig
    {
        static constexpr int LINES = 4;
        int line_lens[LINES] = {17, 17, 17, 17};
        double g[LINES] = {0.0, 0.0, 0.0, 0.0};
        int ddelay = 1;
        double direct_gain = 1.0;
        double wet = 0.2;
        double air_a = 0.0;
        double key = -1.0;
    };

    struct Model
    {
        ExciterParams exciter;
        BodyModuleParams modules[NUM_MODULES];
        CouplingMatrix coupling;
        RoomConfig room;
        double masterLevel = 0.0;
    };

} // namespace instrument