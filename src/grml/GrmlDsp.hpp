// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (C) 2026 Anthony Charretier
#pragma once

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
} // namespace grml::dsp