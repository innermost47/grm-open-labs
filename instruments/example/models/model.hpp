// SPDX - License - Identifier : AGPL - 3.0 - or -later
// Copyright(C) 2026 Anthony Charretier
#pragma once
#include "InstrumentContract.hpp"
#include <string>

namespace poc
{

    enum Geometry
    {
        G_STRING,
        G_BAR,
        G_MEMBRANE,
        G_PLATE,
        G_TUBE_OPEN,
        G_TUBE_CLOSED,
        G_COUNT
    };
    enum Exciter
    {
        E_STRIKE,
        E_PLUCK,
        E_BOW,
        E_COUNT
    };

    constexpr int MAX_MODES = 64;
    constexpr int MAX_VOICES = 8;

    struct ParamsData
    {
        int geometry = G_STRING;
        int exciter = E_PLUCK;

        double density;
        double young;
        double poisson;
        double loss;
        double thickness;
        double tension;
        double aspect;
        double modes;
        double position;
        double pickup;
        double hammer_mass;
        double hammer_k;
        double hertz_p;
        double strike_v;
        double pluck_f;
        double bow_f;
        double bow_v;
        double damper;
        double air_damp;
        double temperature;
        double distance;
        double room;
        double absorption;
        double level;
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
        ParamsData params;
        RoomConfig room;
    };

} // namespace poc