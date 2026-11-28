// SPDX - License - Identifier : AGPL - 3.0 - or -later
// Copyright(C) 2026 Anthony Charretier
#pragma once
#include <vector>
#include <cmath>
#include <algorithm>

namespace grmg
{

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

    class RoomDSP
    {
    public:
        static constexpr int MAX_DELAY = 192000;

        void prepare(double /*sr*/)
        {
            for (int i = 0; i < RoomConfig::LINES; ++i)
            {
                line[i].assign(MAX_DELAY, 0.0);
                pos[i] = 0;
                lp[i] = 0.0;
                hp[i] = 0.0;
                dc_loop[i] = 0.0;
            }
            direct.assign(MAX_DELAY, 0.0);
            dpos = 0;
            air_lp = 0.0;
            dc_in_x = 0.0;
            dc_in_y = 0.0;
        }

        void applyConfig(const RoomConfig &c) { cfg = c; }

        void process(double in, double &l, double &r)
        {
            if (direct.empty())
            {
                l = in;
                r = in;
                return;
            }

            double in_clean = in - dc_in_x + 0.997 * dc_in_y;
            dc_in_x = in;
            dc_in_y = in_clean;

            int ddel = std::clamp(cfg.ddelay, 1, MAX_DELAY - 1);
            direct[dpos] = in_clean;
            int rd = dpos - ddel;
            if (rd < 0)
                rd += (int)direct.size();
            double d = direct[rd];
            dpos = (dpos + 1) % (int)direct.size();

            air_lp = (1.0 - cfg.air_a) * d + cfg.air_a * air_lp;

            double o[RoomConfig::LINES];
            for (int i = 0; i < RoomConfig::LINES; ++i)
            {
                lp[i] += 0.7 * (line[i][pos[i]] - lp[i]);
                hp[i] = lp[i] - dc_loop[i];
                dc_loop[i] += 0.01 * hp[i];
                o[i] = hp[i];
            }

            double y[RoomConfig::LINES] = {
                0.5 * (o[0] + o[1] + o[2] + o[3]), 0.5 * (o[0] - o[1] + o[2] - o[3]),
                0.5 * (o[0] + o[1] - o[2] - o[3]), 0.5 * (o[0] - o[1] - o[2] + o[3])};

            static const double B_IN[RoomConfig::LINES] = {1.0, -1.0, 1.0, -1.0};

            for (int i = 0; i < RoomConfig::LINES; ++i)
            {
                int lineLen = std::clamp(cfg.line_lens[i], 17, MAX_DELAY - 1);
                if (pos[i] >= lineLen)
                    pos[i] = 0;
                line[i][pos[i]] = std::min(cfg.g[i], 0.990) * y[i] + B_IN[i] * air_lp;
                pos[i] = (pos[i] + 1) % lineLen;
            }

            double dry = cfg.direct_gain * air_lp;
            double safeWet = std::min(cfg.wet, 1.2);
            l = dry + safeWet * (o[0] + o[2]);
            r = dry + safeWet * (o[1] + o[3]);
        }

    private:
        RoomConfig cfg;
        std::vector<double> line[RoomConfig::LINES];
        int pos[RoomConfig::LINES] = {0, 0, 0, 0};
        double lp[RoomConfig::LINES] = {0, 0, 0, 0};
        double hp[RoomConfig::LINES] = {0, 0, 0, 0};
        double dc_loop[RoomConfig::LINES] = {0, 0, 0, 0};
        std::vector<double> direct;
        int dpos = 0;
        double air_lp = 0.0;
        double dc_in_x = 0.0, dc_in_y = 0.0;
    };

} // namespace grmg