// SPDX - License - Identifier : AGPL - 3.0 - or -later
// Copyright(C) 2026 Anthony Charretier
#pragma once
#include <cmath>
#include <algorithm>
#include "models/model.hpp"

namespace poc
{

    static constexpr double PI = 3.14159265358979323846;

    inline double sound_speed(double celsius)
    {
        return 331.3 * std::sqrt(1.0 + celsius / 273.15);
    }

    inline void solve_network(const grm::Settings &s, double sampleRate, Model &outModel)
    {
        auto &p = outModel.params;

        p.geometry = std::clamp((int)std::lround(s["geometry"]), 0, (int)G_COUNT - 1);
        p.exciter = std::clamp((int)std::lround(s["exciter"]), 0, (int)E_COUNT - 1);
        p.density = s["density"];
        p.young = s["young"];
        p.poisson = s["poisson"];
        p.loss = s["loss"];
        p.thickness = s["thickness"];
        p.tension = s["tension"];
        p.aspect = s["aspect"];
        p.modes = s["modes"];
        p.position = s["position"];
        p.pickup = s["pickup"];
        p.hammer_mass = s["hammer_mass"];
        p.hammer_k = s["hammer_k"];
        p.hertz_p = s["hertz_p"];
        p.strike_v = s["strike_v"];
        p.pluck_f = s["pluck_f"];
        p.bow_f = s["bow_f"];
        p.bow_v = s["bow_v"];
        p.damper = s["damper"];
        p.air_damp = s["air_damp"];
        p.temperature = s["temperature"];
        p.distance = s["distance"];
        p.room = s["room"];
        p.absorption = s["absorption"];
        p.level = s["level"];

        double k = p.room * 1e6 + p.absorption * 1e3 + p.distance + p.temperature * 1e-3 + sampleRate;
        outModel.room.key = k;

        double c = sound_speed(p.temperature);
        double W = p.room, D = 0.75 * W, H = std::max(2.4, 0.35 * W);
        double V = W * D * H, S = 2.0 * (W * D + W * H + D * H);
        double rt60 = 0.161 * V / (S * p.absorption);
        double mean_free_path = 4.0 * V / S;
        static const double SPREAD[RoomConfig::LINES] = {1.0, 1.31, 1.71, 2.13};

        for (int i = 0; i < RoomConfig::LINES; ++i)
        {
            int len = std::max(17, (int)(mean_free_path / c * sampleRate * SPREAD[i])) | 1;
            outModel.room.line_lens[i] = len;
            outModel.room.g[i] = std::pow(10.0, -3.0 * len / (rt60 * sampleRate));
        }

        double dist = p.distance;
        outModel.room.ddelay = std::max(1, (int)(dist / c * sampleRate));
        outModel.room.direct_gain = 1.0 / dist;
        double critical = 0.057 * std::sqrt(V / rt60);
        double g_mean = 0.25 * (outModel.room.g[0] + outModel.room.g[1] + outModel.room.g[2] + outModel.room.g[3]);
        outModel.room.wet = std::sqrt(std::max(1.0 - g_mean * g_mean, 1e-6)) / critical;
        double cutoff = std::min(0.45 * sampleRate, 1e5 / dist);
        outModel.room.air_a = std::exp(-2.0 * PI * cutoff / sampleRate);
    }

} // namespace poc