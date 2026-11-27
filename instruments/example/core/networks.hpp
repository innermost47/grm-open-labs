// SPDX - License - Identifier : AGPL - 3.0 - or -later
// Copyright(C) 2026 Anthony Charretier
#pragma once
#include <cmath>
#include "grm.hpp"
#include "models/model.hpp"

namespace poc
{

    static constexpr double PI = 3.14159265358979323846;

    inline void solve_network(const grm::Settings &s, double sampleRate, Model &outModel)
    {
        outModel.exciter.type = (int)std::lround(s["exc_type"]);
        outModel.exciter.target = (int)std::lround(s["exc_target"]);
        outModel.exciter.speed = s["exc_speed"];
        outModel.exciter.stiffness = s["exc_stiff"];
        outModel.exciter.mass = s["exc_mass"];
        outModel.exciter.pluck_f = s["exc_pluck_f"];
        outModel.exciter.bow_f = s["exc_bow_f"];

        for (int i = 0; i < NUM_MODULES; ++i)
        {
            std::string p = "m" + std::to_string(i + 1) + "_";
            auto &m = outModel.modules[i];

            m.geom = (int)std::lround(s[p + "geom"]);
            m.pitchOffset = s[p + "pitch"];
            m.shape_z = s[p + "shape_z"];
            m.thickness = s[p + "thickness"];
            m.density = s[p + "density"];
            m.young = s[p + "young"];
            m.loss = s[p + "loss"];
            m.pos = s[p + "pos"];
            m.pickup = s[p + "pickup"];
            m.outMix = s[p + "out_mix"];

            if (m.geom == GEOM_STRING && m.thickness > 0.0 && m.density > 0.0)
            {
                grm::Network net;
                net.add_node("L", 0.65);
                net.add_node("mu", m.density * (PI * m.thickness * m.thickness));
                net.add_node("c", 200.0);
                net.add_node("T", 70.0);
                net.add_node("f1", 110.0);

                net.add_log("wave_speed", {{"c", 2}, {"mu", 1}, {"T", -1}}, 0.0, 1e-9);
                net.add_log("fundamental", {{"f1", 1}, {"L", 1}, {"c", -1}}, -std::log10(2.0), 1e-9);

                const double one_percent = 0.01 / grm::LN10;
                auto result = net.solve({{"mu", {m.density * (PI * m.thickness * m.thickness), one_percent}},
                                         {"f1", {110.0, 1e-9}}});

                m.tension = result["T"];
            }
            else
            {
                m.tension = s[p + "tension"];
            }
        }

        outModel.coupling.c12 = s["coup_1_2"];
        outModel.coupling.c23 = s["coup_2_3"];
        outModel.coupling.c34 = s["coup_3_4"];
        outModel.coupling.c13 = s["coup_1_3"];

        double rSize = s["coup_room"];
        double rAbs = s["coup_absorp"];
        outModel.masterLevel = s["coup_level"];

        double c = 343.0;
        double W = rSize, D = 0.75 * W, H = std::max(2.4, 0.35 * W);
        double V = W * D * H, S = 2.0 * (W * D + W * H + D * H);
        double rt60 = 0.161 * V / (S * rAbs);
        double mean_free_path = 4.0 * V / S;
        static const double SPREAD[RoomConfig::LINES] = {1.0, 1.31, 1.71, 2.13};

        for (int i = 0; i < RoomConfig::LINES; ++i)
        {
            int len = std::max(17, (int)(mean_free_path / c * sampleRate * SPREAD[i])) | 1;
            outModel.room.line_lens[i] = len;
            outModel.room.g[i] = std::pow(10.0, -3.0 * len / (rt60 * sampleRate));
        }

        double dist = 2.0;
        outModel.room.ddelay = std::max(1, (int)(dist / c * sampleRate));
        outModel.room.direct_gain = 1.0 / dist;
        double critical = 0.057 * std::sqrt(V / rt60);
        double g_mean = 0.25 * (outModel.room.g[0] + outModel.room.g[1] + outModel.room.g[2] + outModel.room.g[3]);
        outModel.room.wet = std::sqrt(std::max(1.0 - g_mean * g_mean, 1e-6)) / critical;
        outModel.room.air_a = std::exp(-2.0 * PI * 10000.0 / sampleRate);
    }

} // namespace poc