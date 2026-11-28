// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (C) 2026 Anthony Charretier
#pragma once

#include <algorithm>
#include <cmath>
#include <vector>

namespace grmg
{
	struct RoomConfig
	{
		static constexpr int LINES = 4;
		int line_lens[LINES] = { 17, 17, 17, 17 };
		double g[LINES] = { 0.0, 0.0, 0.0, 0.0 };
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

		static inline double flushDenormal(double v) noexcept
		{
			if (!std::isfinite(v) || std::abs(v) < 1e-24)
				return 0.0;
			return v;
		}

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
			tailEnv = 0.0;
		}

		void applyConfig(const RoomConfig& c) { cfg = c; }

		void process(double in, double& l, double& r)
		{
			if (direct.empty())
			{
				l = flushDenormal(in);
				r = flushDenormal(in);
				return;
			}

			const double cleanIn = flushDenormal(in);
			double in_clean = cleanIn - dc_in_x + 0.995 * dc_in_y;
			in_clean = flushDenormal(in_clean);
			dc_in_x = cleanIn;
			dc_in_y = in_clean;

			const int ddel = std::clamp(cfg.ddelay, 1, MAX_DELAY - 1);
			direct[dpos] = in_clean;
			int rd = dpos - ddel;
			if (rd < 0)
				rd += static_cast<int>(direct.size());
			const double d = flushDenormal(direct[rd]);
			dpos = (dpos + 1) % static_cast<int>(direct.size());

			const double airAlpha = std::clamp(cfg.air_a, 0.0, 0.99);
			air_lp = flushDenormal((1.0 - airAlpha) * d + airAlpha * air_lp);

			const double instLevel = std::max(std::abs(cleanIn), std::abs(air_lp));
			if (instLevel > tailEnv)
				tailEnv = instLevel;
			else
				tailEnv *= 0.9992;

			const double tailGate = (instLevel < 1e-4 && tailEnv < 5e-3) ? 0.85 : 1.0;

			double o[RoomConfig::LINES]{};
			for (int i = 0; i < RoomConfig::LINES; ++i)
			{
				const int lineLen = std::clamp(cfg.line_lens[i], 17, MAX_DELAY - 1);
				if (pos[i] >= lineLen)
					pos[i] = 0;

				const double delayedSample = flushDenormal(line[i][pos[i]]) * tailGate;
				lp[i] = flushDenormal(lp[i] + 0.7 * (delayedSample - lp[i])) * tailGate;
				hp[i] = flushDenormal(lp[i] - dc_loop[i]);
				dc_loop[i] = flushDenormal(dc_loop[i] + 0.01 * hp[i]);
				o[i] = hp[i];
			}

			const double y[RoomConfig::LINES] = {
				flushDenormal(0.5 * (o[0] + o[1] + o[2] + o[3])),
				flushDenormal(0.5 * (o[0] - o[1] + o[2] - o[3])),
				flushDenormal(0.5 * (o[0] + o[1] - o[2] - o[3])),
				flushDenormal(0.5 * (o[0] - o[1] - o[2] + o[3])) };

			static constexpr double B_IN[RoomConfig::LINES] = { 1.0, -1.0, 1.0, -1.0 };

			for (int i = 0; i < RoomConfig::LINES; ++i)
			{
				const int lineLen = std::clamp(cfg.line_lens[i], 17, MAX_DELAY - 1);
				if (pos[i] >= lineLen)
					pos[i] = 0;

				const double safeGain = std::clamp(cfg.g[i], 0.0, 0.92) * tailGate;
				line[i][pos[i]] = flushDenormal(safeGain * y[i] + B_IN[i] * air_lp);
				pos[i] = (pos[i] + 1) % lineLen;
			}

			const double dry = flushDenormal(cfg.direct_gain * air_lp);
			const double safeWet = std::clamp(cfg.wet, 0.0, 1.0);
			double outL = flushDenormal(dry + safeWet * (o[0] + o[2]));
			double outR = flushDenormal(dry + safeWet * (o[1] + o[3]));

			if (instLevel < 1e-6 && tailEnv < 1e-4)
			{
				outL = 0.0;
				outR = 0.0;
			}

			l = outL;
			r = outR;
		}

	private:
		RoomConfig cfg;
		std::vector<double> line[RoomConfig::LINES];
		int pos[RoomConfig::LINES] = { 0, 0, 0, 0 };
		double lp[RoomConfig::LINES] = { 0, 0, 0, 0 };
		double hp[RoomConfig::LINES] = { 0, 0, 0, 0 };
		double dc_loop[RoomConfig::LINES] = { 0, 0, 0, 0 };
		std::vector<double> direct;
		int dpos = 0;
		double air_lp = 0.0;
		double dc_in_x = 0.0, dc_in_y = 0.0;
		double tailEnv = 0.0;
	};
} // namespace grmg