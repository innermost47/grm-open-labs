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

    inline double sanitize(double x, double fallback = 0.0, double maxAbs = 1e9) noexcept
    {
        const double safeFallback = std::isfinite(fallback) ? fallback : 0.0;
        if (!std::isfinite(x))
            return safeFallback;
        if (std::abs(x) < 1e-30)
            return 0.0;
        const double limit = std::isfinite(maxAbs) ? std::max(1.0, maxAbs) : 1e9;
        return std::clamp(x, -limit, limit);
    }

    inline double safeDiv(double num, double den, double fallback = 0.0, double minDen = 1e-12) noexcept
    {
        const double n = sanitize(num);
        const double d = sanitize(den);
        const double eps = std::max(1e-30, std::abs(sanitize(minDen, 1e-12)));
        if (std::abs(d) < eps)
            return sanitize(fallback);
        return sanitize(n / d, fallback);
    }

    inline double safePow(double base, double expVal, double fallback = 0.0, double maxOut = 1e9) noexcept
    {
        const double b = sanitize(base);
        const double e = sanitize(expVal, 0.0, 1e4);
        const double limit = std::isfinite(maxOut) ? std::max(1.0, maxOut) : 1e9;
        if (b < 0.0 && std::floor(e) != e)
            return sanitize(fallback, 0.0, limit);
        if (b == 0.0)
        {
            if (e > 0.0)
                return 0.0;
            if (e == 0.0)
                return 1.0;
            return sanitize(fallback, 0.0, limit);
        }
        const double absB = std::max(1e-300, std::abs(b));
        const double logMag = std::abs(e * std::log(absB));
        if (!std::isfinite(logMag) || logMag > 60.0)
        {
            const bool oddNeg = (b < 0.0) && ((std::llround(sanitize(e, 0.0, 1e6)) & 1LL) != 0LL);
            return oddNeg ? -limit : limit;
        }
        return sanitize(std::pow(b, e), fallback, limit);
    }

    inline double soundSpeed(double celsius) noexcept
    {
        const double temp = sanitize(celsius, 20.0, 1e4);
        const double ratio = std::max(0.05, 1.0 + safeDiv(temp, 273.15, 0.0));
        return sanitize(331.3 * std::sqrt(ratio), 343.0, 1e5);
    }

    inline double dbToLinear(double db) noexcept
    {
        const double safeDb = sanitize(db, 0.0, 200.0);
        return safePow(10.0, safeDiv(safeDb, 20.0, 0.0), 1.0, 1e6);
    }

    inline double softClip(double x) noexcept
    {
        return sanitize(x, 0.0, 4.0);
    }

    inline double risingEdge(double current, double previous) noexcept
    {
        const double cur = sanitize(current);
        const double prev = sanitize(previous);
        const double diff = cur - prev;
        return (diff > 0.0) ? sanitize(diff) : 0.0;
    }

    inline double slewStep(double current, double target, double rateHz, double dt) noexcept
    {
        const double cur = sanitize(current);
        const double tgt = sanitize(target);
        const double rate = std::clamp(sanitize(rateHz), 0.0, 1e6);
        const double step = std::clamp(sanitize(dt, 1.0 / 48000.0), 0.0, 1.0);
        const double expArg = std::clamp(-rate * step, -50.0, 0.0);
        const double alpha = 1.0 - std::exp(expArg);
        return sanitize(cur + alpha * (tgt - cur));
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
                        z.push_back({sanitize(0.5 * (lo + hi)), m});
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
        const double b = sanitize(beta, 4.7300408, 1e4);
        const double u = std::clamp(sanitize(x, 0.5), 0.0, 1.0);
        const double s = (n % 2 == 1) ? 1.0 : -1.0;
        const double e1 = std::exp(std::clamp(-b * u, -50.0, 50.0));
        const double e2 = std::exp(std::clamp(-b * (1.0 - u), -50.0, 50.0));
        return sanitize(std::cos(b * u) - std::sin(b * u) + e1 + s * e2, 0.0, 1e3);
    }

    inline double geomSize(double kindVal, double f0, double aParam, double bParam, double cParam) noexcept
    {
        const int kind = static_cast<int>(std::llround(sanitize(kindVal)));
        const double freq0 = std::clamp(sanitize(f0, 220.0), 1.0, 20000.0);
        const double a = sanitize(aParam, 1.0);
        const double b = sanitize(bParam, 0.0);
        (void)cParam;

        switch (kind)
        {
        case 1:
        {
            constexpr double kBeta1 = 4.7300408;
            const double K = std::clamp(a, 1e-6, 1e6);
            return sanitize(std::sqrt(safeDiv(kBeta1 * kBeta1 * K, kTwoPi * freq0, 1.0)), 0.0, 1e4);
        }
        case 2:
        {
            const double c = std::clamp(a, 1e-3, 1e5);
            const auto &zeros = besselZeros();
            const double j1 = zeros.empty() ? 2.40482555769577276862 : sanitize(zeros[0].j, 2.40482555769577276862);
            return sanitize(safeDiv(j1 * c, kTwoPi * freq0, 0.1), 0.0, 1e4);
        }
        case 3:
        {
            const double K = std::clamp(a, 1e-6, 1e6);
            const double asp = std::clamp(b, 0.1, 10.0);
            const double factor = 0.5 * kPi * K * (1.0 + safeDiv(1.0, asp * asp, 1.0));
            return sanitize(std::sqrt(std::max(0.0, safeDiv(factor, freq0, 0.01))), 0.0, 1e4);
        }
        case 4:
        {
            const double c = std::clamp(a, 1.0, 1e5);
            const double r = std::clamp(b, 0.0, 10.0);
            const double lEff = safeDiv(c, 2.0 * freq0, 0.5);
            return sanitize(std::max(0.0, lEff - 1.22 * r), 0.0, 1e4);
        }
        case 5:
        {
            const double c = std::clamp(a, 1.0, 1e5);
            const double r = std::clamp(b, 0.0, 10.0);
            const double lEff = safeDiv(c, 4.0 * freq0, 0.25);
            return sanitize(std::max(0.0, lEff - 0.61 * r), 0.0, 1e4);
        }
        case 0:
        default:
        {
            const double c = std::clamp(a, 1e-3, 1e5);
            const double B = std::clamp(b, 0.0, 100.0);
            const double baseL = safeDiv(c, 2.0 * freq0, 0.5);
            return sanitize(baseL * std::sqrt(std::max(0.01, 1.0 + B)), 0.0, 1e4);
        }
        }
    }

    inline double geomFreq(double kindVal, double f0, double modeIdx, double p1, double p2) noexcept
    {
        const int kind = static_cast<int>(std::llround(sanitize(kindVal)));
        const int n = std::clamp(static_cast<int>(std::llround(sanitize(modeIdx, 1.0))), 1, 256);
        const double freq0 = std::clamp(sanitize(f0, 220.0), 1.0, 20000.0);
        const double a1 = sanitize(p1);
        const double a2 = sanitize(p2);

        double outFreq = freq0;
        switch (kind)
        {
        case 1:
        {
            static constexpr double kBeta[4] = {4.7300408, 7.8532046, 10.9956078, 14.1371655};
            const double beta = (n <= 4) ? kBeta[n - 1] : (2.0 * n + 1.0) * kPi * 0.5;
            const double disp = 1.0 + std::clamp(a1, 0.0, 100.0) * 0.02 * static_cast<double>((n - 1) * (n - 1));
            outFreq = freq0 * safeDiv(beta * beta, kBeta[0] * kBeta[0], 1.0) * disp;
            break;
        }
        case 2:
        {
            const auto &zeros = besselZeros();
            if (zeros.empty())
            {
                outFreq = freq0 * static_cast<double>(n);
            }
            else
            {
                const int idx = std::clamp(n - 1, 0, static_cast<int>(zeros.size()) - 1);
                const double j0 = std::max(1e-6, sanitize(zeros[0].j, 2.40482555769577276862));
                const double jn = sanitize(zeros[idx].j, j0);
                outFreq = freq0 * safeDiv(jn, j0, 1.0);
            }
            break;
        }
        case 3:
        {
            const double asp = std::clamp(a1, 0.1, 10.0);
            const int i = std::max(1, ((n - 1) % 8) + 1);
            const int j = std::max(1, ((n - 1) / 8) + 1);
            const double denom = std::max(1e-6, 1.0 + safeDiv(1.0, asp * asp, 1.0));
            const double num = static_cast<double>(i * i) + safeDiv(static_cast<double>(j * j), asp * asp, 1.0);
            outFreq = freq0 * safeDiv(num, denom, 1.0);
            break;
        }
        case 4:
            outFreq = freq0 * static_cast<double>(n);
            break;
        case 5:
            outFreq = freq0 * static_cast<double>(2 * n - 1);
            break;
        case 0:
        default:
        {
            const double B = std::clamp(a1, 0.0, 100.0);
            const double nSq = static_cast<double>(n * n);
            outFreq = freq0 * static_cast<double>(n) * std::sqrt(std::max(0.01, safeDiv(1.0 + B * nSq, 1.0 + B, 1.0)));
            break;
        }
        }
        (void)a2;
        return std::clamp(sanitize(outFreq, freq0), 1.0, 24000.0);
    }

    inline double geomShape(double kindVal, double modeIdx, double xPos, double p1 = 0.0) noexcept
    {
        const int kind = static_cast<int>(std::llround(sanitize(kindVal)));
        const int n = std::clamp(static_cast<int>(std::llround(sanitize(modeIdx, 1.0))), 1, 256);
        const double x = std::clamp(sanitize(xPos, 0.5), 0.01, 0.99);
        const double extra = sanitize(p1);

        double shapeVal = 0.0;
        switch (kind)
        {
        case 1:
        {
            static constexpr double kBeta[4] = {4.7300408, 7.8532046, 10.9956078, 14.1371655};
            const double beta = (n <= 4) ? kBeta[n - 1] : (2.0 * n + 1.0) * kPi * 0.5;
            shapeVal = barShape(n, beta, x);
            break;
        }
        case 2:
        {
            const auto &zeros = besselZeros();
            if (zeros.empty())
            {
                shapeVal = std::sin(static_cast<double>(n) * kPi * x);
            }
            else
            {
                const int idx = std::clamp(n - 1, 0, static_cast<int>(zeros.size()) - 1);
                const auto &z = zeros[idx];
                const double norm = sanitize(std::cyl_bessel_j(z.m + 1.0, z.j), 1.0);
                const double meanSq = (z.m == 0) ? (norm * norm) : (0.5 * norm * norm);
                const double scale = safeDiv(1.0, std::max(1e-9, std::sqrt(std::max(0.0, meanSq))), 1.0);
                shapeVal = std::cyl_bessel_j(static_cast<double>(z.m), z.j * x) * std::cos(static_cast<double>(z.m) * extra) * scale;
            }
            break;
        }
        case 3:
        {
            const int i = std::max(1, ((n - 1) % 8) + 1);
            const int j = std::max(1, ((n - 1) / 8) + 1);
            shapeVal = 2.0 * std::sin(static_cast<double>(i) * kPi * x) * std::sin(static_cast<double>(j) * kPi * 0.41);
            break;
        }
        case 5:
        {
            const int k = 2 * n - 1;
            shapeVal = kSqrt2 * std::cos(static_cast<double>(k) * kPi * x * 0.5);
            break;
        }
        case 0:
        case 4:
        default:
            shapeVal = kSqrt2 * std::sin(static_cast<double>(n) * kPi * x);
            break;
        }
        return std::clamp(sanitize(shapeVal), -10.0, 10.0);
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
        const double curX = sanitize(x, 0.0, 1.0);
        const double prevX = sanitize(xPrev, 0.0, 1.0);
        const double f = sanitize(force, 0.0, 1e7);
        const double safeMass = std::clamp(sanitize(massKg, 0.01), 1e-6, 1e6);
        const double stepDt = std::clamp(sanitize(dt, 1.0 / 48000.0), 1e-7, 0.05);
        const double freq = std::clamp(sanitize(freqHz, 220.0), 1.0, 24000.0);
        const double sigma = std::clamp(sanitize(decayRate, 1.0), 0.0, 1e5);

        const double w = kTwoPi * freq;
        const double wd = std::sqrt(std::max(w * w - sigma * sigma, 1.0));
        const double r = std::exp(std::clamp(-sigma * stepDt, -50.0, 0.0));
        const double a1 = 2.0 * r * std::cos(wd * stepDt);
        const double a2 = r * r;
        const double b = safeDiv(stepDt * stepDt, safeMass, 0.0);
        const double out = a1 * curX - a2 * prevX + b * f;
        return std::clamp(sanitize(out), -1.0, 1.0);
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
        const double hPos = sanitize(hammerPos);
        const double hVel = sanitize(hammerVel);
        const double sPos = sanitize(surfacePos);
        const double compG = std::clamp(sanitize(complianceG, 1e-6), 0.0, 1e6);
        const double mh = std::clamp(sanitize(hammerMass, 0.01), 1e-5, 1e4);
        const double stepDt = std::clamp(sanitize(dt, 1.0 / 48000.0), 1e-7, 0.05);
        const double ch = safeDiv(stepDt * stepDt, mh, 0.0);
        const double xhFree = sanitize(hPos + hVel * stepDt);
        const double d0 = sanitize(xhFree - sPos);
        const double denom = std::max(1e-18, sanitize(compG + ch, 1e-18));
        if (d0 <= 0.0)
            return 0.0;

        const double kSafe = std::clamp(sanitize(stiffnessK, 1e6), 0.0, 1e12);
        const double pSafe = std::clamp(sanitize(exponentP, 2.0), 1.0, 4.0);
        if (kSafe <= 0.0)
            return 0.0;

        double lo = 0.0;
        double hi = std::clamp(safeDiv(d0, denom, 0.0), 0.0, 1e7);
        for (int i = 0; i < 32; ++i)
        {
            const double mid = 0.5 * (lo + hi);
            const double d = std::max(0.0, sanitize(d0 - denom * mid));
            const double fLaw = safePow(d, pSafe, 0.0, 1e7) * kSafe;
            if (mid - fLaw < 0.0)
                lo = mid;
            else
                hi = mid;
        }
        return std::clamp(sanitize(0.5 * (lo + hi)), 0.0, 1e7);
    }

    inline double bowFriction(
        double bowSpeed,
        double relativeVel,
        double normalForce,
        double muPeak = 0.8,
        double sharpness = 100.0) noexcept
    {
        const double vBow = sanitize(bowSpeed);
        const double vRel = sanitize(relativeVel);
        const double fNorm = sanitize(normalForce);
        const double mu = std::clamp(sanitize(muPeak, 0.8), 0.0, 10.0);
        const double sharp = std::clamp(sanitize(sharpness, 100.0), 0.01, 500.0);

        const double dv = std::clamp(vBow - vRel, -100.0, 100.0);
        const double expTerm = std::exp(std::clamp(-sharp * dv * dv + 0.5, -50.0, 50.0));
        const double phi = std::sqrt(2.0 * sharp) * dv * expTerm;
        return sanitize(fNorm * mu * phi, 0.0, 1e7);
    }

    inline double modeActive(double modeIndex, double activeModesCount) noexcept
    {
        const double idx = std::max(1.0, sanitize(modeIndex, 1.0));
        const double count = std::max(0.0, sanitize(activeModesCount, 0.0));
        if (idx <= std::floor(count + 1e-9))
            return 1.0;
        const double frac = count - std::floor(count);
        if (idx <= std::ceil(count - 1e-9) && frac > 0.0)
            return std::clamp(sanitize(frac), 0.0, 1.0);
        return 0.0;
    }

    inline double axisScale(double axisCode, double sx, double sy, double sz) noexcept
    {
        const int axis = static_cast<int>(std::llround(sanitize(axisCode)));
        const double xScale = sanitize(sx, 1.0);
        const double yScale = sanitize(sy, 1.0);
        const double zScale = sanitize(sz, 1.0);
        switch (axis)
        {
        case 1:
            return yScale;
        case 2:
            return zScale;
        case 0:
        default:
            return xScale;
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
        const double ratio = std::clamp(sanitize(baseRatio, 1.0), 0.01, 1e5);
        const double n = std::clamp(sanitize(modeIndex, 1.0), 1.0, 256.0);
        const int axis = static_cast<int>(std::llround(sanitize(axisCode, 2.0)));
        const double s = std::clamp(sanitize(stretch, 1.0), 0.1, 10.0);
        const double t = std::clamp(sanitize(twist, 0.0), -5.0, 5.0);
        const double b = std::clamp(sanitize(bend, 0.0), -5.0, 5.0);

        const double axisWeight = (axis == 2) ? 1.25 : ((axis == 1) ? 1.10 : 1.0);
        const double stretchTerm = safePow(s, 0.5 * axisWeight, 1.0, 1e3);
        const double bendTerm = 1.0 + b * 0.015 * ((n - 1.0) * (n - 1.0)) * axisWeight;
        const double twistTerm = 1.0 + t * 0.02 * std::sin(n * 0.7);
        const double modFactor = std::max(0.1, sanitize(bendTerm * twistTerm, 1.0));
        return std::clamp(sanitize(ratio * stretchTerm * modFactor, ratio), 0.05, 1e5);
    }

    inline double deformCoord(
        double coord,
        double secondaryCoord,
        double axisCode,
        double stretch,
        double warp) noexcept
    {
        const double u = std::clamp(sanitize(coord, 0.5), 0.0, 1.0);
        const double v = std::clamp(sanitize(secondaryCoord, 0.5), 0.0, 1.0);
        const int axis = static_cast<int>(std::llround(sanitize(axisCode, 2.0)));
        const double s = std::clamp(sanitize(stretch, 1.0), 0.1, 10.0);
        const double w = std::clamp(sanitize(warp, 0.0), -4.0, 4.0);

        const double axisShift = (axis == 2) ? 0.35 : ((axis == 1) ? 0.18 : 0.0);
        const double invSqrtS = safeDiv(1.0, std::max(0.01, std::sqrt(s)), 1.0);
        const double stretched = safePow(u, invSqrtS, u, 10.0);
        const double warped = sanitize(stretched + w * 0.12 * std::sin(kPi * u) * (0.5 + v + axisShift), u);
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
            const double targetSr = std::clamp(sanitize(sr, 48000.0), 8000.0, 384000.0);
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

            const double rSize = std::clamp(sanitize(roomSize, 8.0), 2.0, 200.0);
            const double absCoeff = std::clamp(sanitize(absorption, 0.2), 0.01, 1.0);
            const double dist = std::clamp(sanitize(distance, 2.0), 0.3, 100.0);
            const double tempC = std::clamp(sanitize(temperature, 20.0), -80.0, 120.0);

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
                const double c = std::max(50.0, soundSpeed(tempC));
                const double w = rSize;
                const double d = 0.75 * w;
                const double h = std::max(2.4, 0.35 * w);
                const double volume = std::max(1.0, sanitize(w * d * h, 100.0));
                const double surfaceArea = std::max(1.0, sanitize(2.0 * (w * d + w * h + d * h), 100.0));
                const double rt60 = std::clamp(safeDiv(0.161 * volume, surfaceArea * absCoeff, 1.0), 0.05, 60.0);
                const double meanFreePath = std::max(0.1, safeDiv(4.0 * volume, surfaceArea, 1.0));

                constexpr double kSpread[grmg::RoomConfig::LINES] = {1.0, 1.31, 1.71, 2.13};
                for (int i = 0; i < grmg::RoomConfig::LINES; ++i)
                {
                    const double rawLen = safeDiv(meanFreePath, c, 0.01) * sampleRate * kSpread[i];
                    const int len = std::clamp(static_cast<int>(std::llround(sanitize(rawLen, 64.0))), 17, 131071) | 1;
                    cfg.line_lens[i] = len;
                    const double expFactor = safeDiv(-3.0 * static_cast<double>(len), rt60 * sampleRate, -0.001);
                    cfg.g[i] = std::clamp(std::exp(std::clamp(expFactor, -50.0, 0.0)), 0.0, 0.99999);
                }

                const double rawDelay = safeDiv(dist, c, 0.01) * sampleRate;
                cfg.ddelay = std::clamp(static_cast<int>(std::llround(sanitize(rawDelay, 1.0))), 1, 131072);
                cfg.direct_gain = std::clamp(safeDiv(1.0, dist, 0.5), 0.0, 10.0);
                const double criticalDist = std::max(0.05, sanitize(0.057 * std::sqrt(safeDiv(volume, rt60, 1.0)), 1.0));
                const double gMean = 0.25 * (cfg.g[0] + cfg.g[1] + cfg.g[2] + cfg.g[3]);
                const double wetNum = std::sqrt(std::max(1e-6, 1.0 - gMean * gMean));
                cfg.wet = std::clamp(safeDiv(wetNum, criticalDist, 0.2), 0.05, 1.1);
                const double cutoff = std::clamp(safeDiv(1e5, dist, 1000.0), 20.0, 0.45 * sampleRate);
                cfg.air_a = std::clamp(std::exp(std::clamp(-kTwoPi * safeDiv(cutoff, sampleRate, 0.05), -50.0, 0.0)), 0.0, 1.0);

                dsp.applyConfig(cfg);
            }

            const double cleanIn = sanitize(inputSignal, 0.0, 1e4);
            if (!hasSample || std::abs(cleanIn - lastInput) > 0.0 ||
                std::abs(outL) > 1e-12 || std::abs(outR) > 1e-12)
            {
                double l = 0.0;
                double r = 0.0;
                dsp.process(cleanIn, l, r);
                outL = std::clamp(sanitize(l, 0.0, 1e4), -1e4, 1e4);
                outR = std::clamp(sanitize(r, 0.0, 1e4), -1e4, 1e4);
                lastInput = cleanIn;
                hasSample = true;
            }
        }
    };
} // namespace grml::dsp