// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (C) 2026 Anthony Charretier
#pragma once

#include "RoomDSP.hpp"

#include <algorithm>
#include <cmath>
#include <vector>

namespace grml::dsp
{
    constexpr double kPi = 3.14159265358979323846;
    constexpr double kTwoPi = 6.28318530717958647692;
    constexpr double kSqrt2 = 1.41421356237309504880;
    constexpr double kAirDensity = 1.204;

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

    inline double risingEdge(double current, double previous) noexcept
    {
        const double diff = current - previous;
        return (diff > 0.0) ? diff : 0.0;
    }

    inline double slewStep(double current, double target, double rateHz, double dt) noexcept
    {
        if (!std::isfinite(target))
            return std::isfinite(current) ? current : 0.0;
        const double alpha = 1.0 - std::exp(-std::max(0.0, rateHz) * std::max(0.0, dt));
        const double res = current + alpha * (target - current);
        return std::isfinite(res) ? res : 0.0;
    }

    struct BesselZero
    {
        double j = 0.0;
        int m = 0;
    };

    inline const std::vector<BesselZero> &besselZeros()
    {
        static const std::vector<BesselZero> zeros = []
        {
            std::vector<BesselZero> z;
            for (int m = 0; m <= 24; ++m)
            {
                double prev = std::cyl_bessel_j(static_cast<double>(m), 0.05);
                for (double x = 0.1; x < 90.0; x += 0.05)
                {
                    const double cur = std::cyl_bessel_j(static_cast<double>(m), x);
                    if (prev * cur < 0.0)
                    {
                        double lo = x - 0.05;
                        double hi = x;
                        for (int i = 0; i < 50; ++i)
                        {
                            const double mid = 0.5 * (lo + hi);
                            const double fm = std::cyl_bessel_j(static_cast<double>(m), mid);
                            if (fm * std::cyl_bessel_j(static_cast<double>(m), lo) <= 0.0)
                                hi = mid;
                            else
                                lo = mid;
                        }
                        z.push_back({0.5 * (lo + hi), m});
                    }
                    prev = cur;
                }
            }
            std::sort(z.begin(), z.end(), [](const BesselZero &a, const BesselZero &b)
                      { return a.j < b.j; });
            return z;
        }();
        return zeros;
    }

    inline double barShape(int n, double beta, double x) noexcept
    {
        const double s = (n % 2 == 1) ? 1.0 : -1.0;
        return std::cos(beta * x) - std::sin(beta * x) + std::exp(-beta * x) + s * std::exp(-beta * (1.0 - x));
    }

    inline double geomSize(double kindVal, double f0, double aParam, double bParam, double cParam) noexcept
    {
        const int kind = static_cast<int>(std::lround(kindVal));
        const double freq0 = std::max(1.0, f0);
        switch (kind)
        {
        case 1:
        {
            constexpr double kBeta1 = 4.7300408;
            const double K = std::max(1e-6, aParam);
            return std::sqrt(kBeta1 * kBeta1 * K / (kTwoPi * freq0));
        }
        case 2:
        {
            const double c = std::max(1e-3, aParam);
            const auto &zeros = besselZeros();
            const double j1 = zeros.empty() ? 2.40482555769577276862 : zeros[0].j;
            return j1 * c / (kTwoPi * freq0);
        }
        case 3:
        {
            const double K = std::max(1e-6, aParam);
            const double asp = std::clamp(bParam, 0.1, 10.0);
            return std::sqrt(0.5 * kPi * K * (1.0 + 1.0 / (asp * asp)) / freq0);
        }
        case 4:
        {
            const double c = std::max(1.0, aParam);
            const double r = std::max(0.0, bParam);
            const double lEff = c / (2.0 * freq0);
            return std::max(0.0, lEff - 1.22 * r);
        }
        case 5:
        {
            const double c = std::max(1.0, aParam);
            const double r = std::max(0.0, bParam);
            const double lEff = c / (4.0 * freq0);
            return std::max(0.0, lEff - 0.61 * r);
        }
        case 0:
        default:
        {
            const double c = std::max(1e-3, aParam);
            const double B = std::max(0.0, bParam);
            const double baseL = c / (2.0 * freq0);
            return baseL * std::sqrt(std::max(0.01, 1.0 + B));
        }
        }
    }

    inline double geomFreq(double kindVal, double f0, double modeIdx, double p1, double p2) noexcept
    {
        const int kind = static_cast<int>(std::lround(kindVal));
        const int n = std::max(1, static_cast<int>(std::lround(modeIdx)));
        const double freq0 = std::max(1.0, f0);

        switch (kind)
        {
        case 1:
        {
            static constexpr double kBeta[4] = {4.7300408, 7.8532046, 10.9956078, 14.1371655};
            const double beta = (n <= 4) ? kBeta[n - 1] : (2.0 * n + 1.0) * kPi * 0.5;
            const double disp = 1.0 + std::max(0.0, p1) * 0.02 * static_cast<double>((n - 1) * (n - 1));
            return freq0 * (beta * beta / (kBeta[0] * kBeta[0])) * disp;
        }
        case 2:
        {
            const auto &zeros = besselZeros();
            if (zeros.empty())
                return freq0 * static_cast<double>(n);
            const int idx = std::clamp(n - 1, 0, static_cast<int>(zeros.size()) - 1);
            return freq0 * (zeros[idx].j / zeros[0].j);
        }
        case 3:
        {
            const double asp = std::clamp(p1, 0.1, 10.0);
            const int i = std::max(1, ((n - 1) % 8) + 1);
            const int j = std::max(1, ((n - 1) / 8) + 1);
            const double denom = 1.0 + 1.0 / (asp * asp);
            return freq0 * (static_cast<double>(i * i) + static_cast<double>(j * j) / (asp * asp)) / denom;
        }
        case 4:
            return freq0 * static_cast<double>(n);
        case 5:
            return freq0 * static_cast<double>(2 * n - 1);
        case 0:
        default:
        {
            const double B = std::max(0.0, p1);
            return freq0 * static_cast<double>(n) * std::sqrt((1.0 + B * static_cast<double>(n * n)) / (1.0 + B));
        }
        }
    }

    inline double geomShape(double kindVal, double modeIdx, double xPos, double p1 = 0.0) noexcept
    {
        const int kind = static_cast<int>(std::lround(kindVal));
        const int n = std::max(1, static_cast<int>(std::lround(modeIdx)));
        const double x = std::clamp(xPos, 0.01, 0.99);

        switch (kind)
        {
        case 1:
        {
            static constexpr double kBeta[4] = {4.7300408, 7.8532046, 10.9956078, 14.1371655};
            const double beta = (n <= 4) ? kBeta[n - 1] : (2.0 * n + 1.0) * kPi * 0.5;
            return barShape(n, beta, x);
        }
        case 2:
        {
            const auto &zeros = besselZeros();
            if (zeros.empty())
                return std::sin(static_cast<double>(n) * kPi * x);
            const int idx = std::clamp(n - 1, 0, static_cast<int>(zeros.size()) - 1);
            const auto &z = zeros[idx];
            const double norm = std::cyl_bessel_j(z.m + 1.0, z.j);
            const double meanSq = (z.m == 0) ? (norm * norm) : (0.5 * norm * norm);
            const double scale = 1.0 / std::max(1e-9, std::sqrt(meanSq));
            return std::cyl_bessel_j(static_cast<double>(z.m), z.j * x) * std::cos(static_cast<double>(z.m) * p1) * scale;
        }
        case 3:
        {
            const int i = std::max(1, ((n - 1) % 8) + 1);
            const int j = std::max(1, ((n - 1) / 8) + 1);
            return 2.0 * std::sin(static_cast<double>(i) * kPi * x) * std::sin(static_cast<double>(j) * kPi * 0.41);
        }
        case 5:
        {
            const int k = 2 * n - 1;
            return kSqrt2 * std::cos(static_cast<double>(k) * kPi * x * 0.5);
        }
        case 0:
        case 4:
        default:
            return kSqrt2 * std::sin(static_cast<double>(n) * kPi * x);
        }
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
        const double safeMass = std::max(1e-7, massKg);
        const double stepDt = std::max(1e-7, dt);
        const double w = kTwoPi * std::max(1.0, freqHz);
        const double sigma = std::max(0.0, decayRate);
        const double wd = std::sqrt(std::max(w * w - sigma * sigma, 1.0));
        const double r = std::exp(-sigma * stepDt);
        const double a1 = 2.0 * r * std::cos(wd * stepDt);
        const double a2 = r * r;
        const double b = (stepDt * stepDt) / safeMass;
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
        const double stepDt = std::max(1e-7, dt);
        const double ch = (stepDt * stepDt) / mh;
        const double xhFree = hammerPos + hammerVel * stepDt;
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

    inline double modeActive(double modeIndex, double activeModesCount) noexcept
    {
        const double idx = std::max(1.0, modeIndex);
        const double count = std::max(0.0, activeModesCount);
        if (idx <= std::floor(count + 1e-9))
            return 1.0;
        const double frac = count - std::floor(count);
        if (idx <= std::ceil(count - 1e-9) && frac > 0.0)
            return std::clamp(frac, 0.0, 1.0);
        return 0.0;
    }

    inline double axisScale(double axisCode, double sx, double sy, double sz) noexcept
    {
        const int axis = static_cast<int>(std::lround(axisCode));
        switch (axis)
        {
        case 1:
            return sy;
        case 2:
            return sz;
        case 0:
        default:
            return sx;
        }
    }

    inline double deformRatio(
        double baseRatio,
        double modeIndex,
        double axisCode,
        double stretch,
        double twist,
        double bend) noexcept
    {
        const double ratio = std::max(0.01, baseRatio);
        const double n = std::max(1.0, modeIndex);
        const int axis = static_cast<int>(std::lround(axisCode));
        const double s = std::clamp(stretch, 0.1, 10.0);
        const double t = std::clamp(twist, -5.0, 5.0);
        const double b = std::clamp(bend, -5.0, 5.0);

        const double axisWeight = (axis == 2) ? 1.25 : ((axis == 1) ? 1.10 : 1.0);
        const double stretchTerm = std::pow(s, 0.5 * axisWeight);
        const double bendTerm = 1.0 + b * 0.015 * ((n - 1.0) * (n - 1.0)) * axisWeight;
        const double twistTerm = 1.0 + t * 0.02 * std::sin(n * 0.7);
        const double out = ratio * stretchTerm * std::max(0.1, bendTerm * twistTerm);
        return std::isfinite(out) ? std::max(0.05, out) : ratio;
    }

    inline double deformCoord(
        double coord,
        double secondaryCoord,
        double axisCode,
        double stretch,
        double warp) noexcept
    {
        const double u = std::clamp(coord, 0.0, 1.0);
        const double v = std::clamp(secondaryCoord, 0.0, 1.0);
        const int axis = static_cast<int>(std::lround(axisCode));
        const double s = std::clamp(stretch, 0.1, 10.0);
        const double w = std::clamp(warp, -4.0, 4.0);

        const double axisShift = (axis == 2) ? 0.35 : ((axis == 1) ? 0.18 : 0.0);
        const double stretched = std::pow(u, 1.0 / std::sqrt(s));
        const double warped = stretched + w * 0.12 * std::sin(kPi * u) * (0.5 + v + axisShift);
        return std::clamp(warped, 0.01, 0.99);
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