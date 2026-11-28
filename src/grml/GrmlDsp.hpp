// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (C) 2026 Anthony Charretier
#pragma once

#include "RoomDSP.hpp"

#include <algorithm>
#include <cmath>

namespace grml::dsp
{
    constexpr double kPi = 3.14159265358979323846;

    inline double soundSpeed(double celsius) noexcept
    {
        return 331.3 * std::sqrt(std::max(0.05, 1.0 + celsius / 273.15));
    }

    inline double dbToLinear(double db) noexcept
    {
        return std::pow(10.0, db / 20.0);
    }

    inline double softClip(double x) noexcept
    {
        return std::isfinite(x) ? std::tanh(x) : 0.0;
    }

    inline double modalStep(
        double x,
        double xPrev,
        double force,
        double freqHz,
        double decayRate,
        double massKg,
        double dt) noexcept
    {
        const double safeMass = std::max(1e-6, massKg);
        const double w = 2.0 * kPi * std::max(1.0, freqHz);
        const double sigma = std::max(0.0, decayRate);
        const double wd = std::sqrt(std::max(w * w - sigma * sigma, 1e-6));
        const double r = std::exp(-sigma * dt);
        const double a1 = 2.0 * r * std::cos(wd * dt);
        const double a2 = r * r;
        const double b = (dt * dt) / safeMass;
        const double out = a1 * x - a2 * xPrev + b * force;
        return std::isfinite(out) ? std::clamp(out, -1.0, 1.0) : 0.0;
    }

    inline double hertzForce(
        double hammerPos,
        double hammerVel,
        double surfacePos,
        double complianceG,
        double hammerMass,
        double stiffnessK,
        double exponentP,
        double dt) noexcept
    {
        const double mh = std::max(1e-6, hammerMass);
        const double ch = (dt * dt) / mh;
        const double xhFree = hammerPos + hammerVel * dt;
        const double d0 = xhFree - surfacePos;
        const double denom = std::max(1e-18, complianceG + ch);
        if (d0 <= 0.0)
            return 0.0;

        const double kSafe = std::max(1.0, stiffnessK);
        const double pSafe = std::clamp(exponentP, 1.0, 4.0);
        double lo = 0.0;
        double hi = d0 / denom;
        for (int i = 0; i < 32; ++i)
        {
            const double mid = 0.5 * (lo + hi);
            const double d = std::max(d0 - denom * mid, 0.0);
            const double fLaw = kSafe * std::pow(d, pSafe);
            if (mid - fLaw < 0.0)
                lo = mid;
            else
                hi = mid;
        }
        return 0.5 * (lo + hi);
    }

    inline double bowFriction(
        double bowSpeed,
        double relativeVel,
        double normalForce,
        double muPeak = 0.8,
        double sharpness = 100.0) noexcept
    {
        const double dv = bowSpeed - relativeVel;
        const double phi = std::sqrt(2.0 * sharpness) * dv * std::exp(-sharpness * dv * dv + 0.5);
        return normalForce * muPeak * phi;
    }

    struct RoomUnit
    {
        grmg::RoomDSP dsp;
        bool prepared = false;
        double sampleRate = 48000.0;
        double lastRoom = -1.0;
        double lastAbsorption = -1.0;
        double lastDistance = -1.0;
        double lastTemperature = -999.0;
        double lastInput = 0.0;
        double outL = 0.0;
        double outR = 0.0;
        bool hasSample = false;

        void ensurePrepared(double sr) noexcept
        {
            const double targetSr = (sr > 0.0) ? sr : 48000.0;
            if (!prepared || std::abs(sampleRate - targetSr) > 1e-6)
            {
                sampleRate = targetSr;
                dsp.prepare(sampleRate);
                prepared = true;
                lastRoom = -1.0;
                hasSample = false;
            }
        }

        void stepStereo(
            double inputSignal,
            double roomSize,
            double absorption,
            double distance,
            double temperature,
            double sr = 48000.0) noexcept
        {
            ensurePrepared(sr);

            const double rSize = std::max(2.0, roomSize);
            const double absCoeff = std::clamp(absorption, 0.01, 1.0);
            const double dist = std::max(0.3, distance);
            const double tempC = temperature;

            if (std::abs(rSize - lastRoom) > 0.02 ||
                std::abs(absCoeff - lastAbsorption) > 0.005 ||
                std::abs(dist - lastDistance) > 0.02 ||
                std::abs(tempC - lastTemperature) > 0.2)
            {
                lastRoom = rSize;
                lastAbsorption = absCoeff;
                lastDistance = dist;
                lastTemperature = tempC;

                grmg::RoomConfig cfg;
                const double c = soundSpeed(tempC);
                const double w = rSize;
                const double d = 0.75 * w;
                const double h = std::max(2.4, 0.35 * w);
                const double volume = w * d * h;
                const double surfaceArea = 2.0 * (w * d + w * h + d * h);
                const double rt60 = std::max(0.05, 0.161 * volume / (surfaceArea * absCoeff));
                const double meanFreePath = 4.0 * volume / surfaceArea;

                constexpr double kSpread[grmg::RoomConfig::LINES] = {1.0, 1.31, 1.71, 2.13};
                for (int i = 0; i < grmg::RoomConfig::LINES; ++i)
                {
                    cfg.line_lens[i] = std::max(17, static_cast<int>(meanFreePath / c * sampleRate * kSpread[i])) | 1;
                    cfg.g[i] = std::pow(10.0, -3.0 * cfg.line_lens[i] / (rt60 * sampleRate));
                }

                cfg.ddelay = std::max(1, static_cast<int>(dist / c * sampleRate));
                cfg.direct_gain = 1.0 / dist;
                const double criticalDist = 0.057 * std::sqrt(volume / rt60);
                const double gMean = 0.25 * (cfg.g[0] + cfg.g[1] + cfg.g[2] + cfg.g[3]);
                cfg.wet = std::clamp(
                    std::sqrt(std::max(1.0 - gMean * gMean, 1e-6)) / std::max(0.05, criticalDist),
                    0.05,
                    1.1);
                const double cutoff = std::min(0.45 * sampleRate, 1e5 / dist);
                cfg.air_a = std::exp(-2.0 * kPi * cutoff / sampleRate);

                dsp.applyConfig(cfg);
            }

            const double cleanIn = std::isfinite(inputSignal) ? inputSignal : 0.0;
            if (!hasSample || std::abs(cleanIn - lastInput) > 0.0 ||
                std::abs(outL) > 1e-12 || std::abs(outR) > 1e-12)
            {
                double l = 0.0;
                double r = 0.0;
                dsp.process(cleanIn, l, r);
                outL = std::isfinite(l) ? l : 0.0;
                outR = std::isfinite(r) ? r : 0.0;
                lastInput = cleanIn;
                hasSample = true;
            }
        }
    };
} // namespace grml::dsp