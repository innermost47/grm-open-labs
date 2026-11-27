// SPDX - License - Identifier : AGPL - 3.0 - or -later
// Copyright(C) 2026 Anthony Charretier
#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include <vector>
#include <cmath>
#include <algorithm>
#include "models/model.hpp"

namespace poc
{

    static constexpr double SQRT2 = 1.41421356237309504880;
    static constexpr double AIR_DENSITY = 1.204;
    static constexpr double BOW_SHARPNESS = 100.0;
    static constexpr double BOW_MU = 0.8;
    static constexpr double BOW_ACCEL = 4.0;

    struct RawMode
    {
        double f, at_e, at_p, extra;
    };

    struct BesselZero
    {
        double j;
        int m;
    };

    inline const std::vector<BesselZero> &get_bessel_zeros()
    {
        static std::vector<BesselZero> zeros = []
        {
            std::vector<BesselZero> z;
            for (int m = 0; m <= 24; ++m)
            {
                double prev = std::cyl_bessel_j((double)m, 0.05);
                for (double x = 0.1; x < 90.0; x += 0.05)
                {
                    double cur = std::cyl_bessel_j((double)m, x);
                    if (prev * cur < 0.0)
                    {
                        double lo = x - 0.05, hi = x;
                        for (int i = 0; i < 50; ++i)
                        {
                            double mid = 0.5 * (lo + hi);
                            double fm = std::cyl_bessel_j((double)m, mid);
                            if (fm * std::cyl_bessel_j((double)m, lo) <= 0.0)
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

    inline double bar_shape(int n, double beta, double x)
    {
        double s = (n % 2 == 1) ? 1.0 : -1.0;
        return std::cos(beta * x) - std::sin(beta * x) + std::exp(-beta * x) + s * std::exp(-beta * (1.0 - x));
    }

    struct VoiceModes
    {
        int count = 0;
        double freq[MAX_MODES];
        double decay[MAX_MODES];
        double at_excite[MAX_MODES];
        double at_pickup[MAX_MODES];
        double mass = 1.0;
        double size = 0.0;
    };

    inline void compute_modes_for_voice(const ParamsData &p, double f0, double sample_rate, VoiceModes &m)
    {
        m.count = 0;
        std::vector<RawMode> raw;
        bool air = false;

        if (p.geometry == G_STRING)
        {
            double r = p.thickness, T = p.tension;
            double A = PI * r * r, mu = p.density * A, c = std::sqrt(T / mu);
            double I = PI * r * r * r * r / 4.0;
            double a = std::pow(c / (2.0 * f0), 2.0), k = PI * PI * p.young * I / T;
            double L = std::sqrt(0.5 * (a + std::sqrt(a * a + 4.0 * a * k)));
            double B = k / (L * L);
            m.mass = mu * L;
            m.size = L;
            double xe = p.position, xp = p.pickup;
            for (int n = 1; n <= 200; ++n)
            {
                double f = n * c / (2.0 * L) * std::sqrt(1.0 + B * n * n);
                raw.push_back({f, SQRT2 * std::sin(n * PI * xe), SQRT2 * std::sin(n * PI * xp), 0.0});
            }
        }
        else if (p.geometry == G_BAR)
        {
            static const double BETA[4] = {4.7300408, 7.8532046, 10.9956078, 14.1371655};
            double h = p.thickness, width = h * p.aspect;
            double K = std::sqrt(p.young * h * h / (12.0 * p.density));
            double L = std::sqrt(BETA[0] * BETA[0] * K / (2.0 * PI * f0));
            m.mass = p.density * h * width * L;
            m.size = L;
            for (int n = 1; n <= 64; ++n)
            {
                double beta = n <= 4 ? BETA[n - 1] : (2 * n + 1) * PI / 2.0;
                double f = beta * beta * K / (2.0 * PI * L * L);
                raw.push_back({f, bar_shape(n, beta, p.position), bar_shape(n, beta, p.pickup), 0.0});
            }
        }
        else if (p.geometry == G_MEMBRANE)
        {
            double sigma = p.density * p.thickness;
            double c = std::sqrt(p.tension / sigma);
            const auto &zeros = get_bessel_zeros();
            double a = zeros[0].j * c / (2.0 * PI * f0);
            m.mass = sigma * PI * a * a;
            m.size = a;
            const double angle_e = 0.0, angle_p = 1.0;
            for (const auto &z : zeros)
            {
                double norm = std::cyl_bessel_j(z.m + 1.0, z.j);
                double mean_square = z.m == 0 ? norm * norm : norm * norm / 2.0;
                double scale = 1.0 / std::sqrt(mean_square);
                double e = std::cyl_bessel_j((double)z.m, z.j * p.position) * std::cos(z.m * angle_e) * scale;
                double q = std::cyl_bessel_j((double)z.m, z.j * p.pickup) * std::cos(z.m * angle_p) * scale;
                raw.push_back({z.j * c / (2.0 * PI * a), e, q, 0.0});
            }
        }
        else if (p.geometry == G_PLATE)
        {
            double h = p.thickness, nu = p.poisson, r = p.aspect;
            double D = p.young * h * h * h / (12.0 * (1.0 - nu * nu));
            double K = std::sqrt(D / (p.density * h));
            double a = std::sqrt(PI / 2.0 * K * (1.0 + 1.0 / (r * r)) / f0), b = r * a;
            m.mass = p.density * h * a * b;
            m.size = a;
            const double ye = 0.41, yp = 0.63;
            for (int i = 1; i <= 24; ++i)
                for (int j = 1; j <= 24; ++j)
                {
                    double f = PI / 2.0 * K * (i * i / (a * a) + j * j / (b * b));
                    double e = 2.0 * std::sin(i * PI * p.position) * std::sin(j * PI * ye);
                    double q = 2.0 * std::sin(i * PI * p.pickup) * std::sin(j * PI * yp);
                    raw.push_back({f, e, q, 0.0});
                }
        }
        else
        {
            bool closed = (p.geometry == G_TUBE_CLOSED);
            air = true;
            double c = sound_speed(p.temperature), r = p.thickness;
            int open_ends = closed ? 1 : 2;
            double L_eff = closed ? c / (4.0 * f0) : c / (2.0 * f0);
            double L = std::max(0.0, L_eff - 0.61 * r * open_ends);
            m.mass = AIR_DENSITY * PI * r * r * L_eff;
            m.size = L;
            for (int n = 1; n <= 200; ++n)
            {
                double f, e, q;
                if (closed)
                {
                    int k = 2 * n - 1;
                    f = k * c / (4.0 * L_eff);
                    e = SQRT2 * std::cos(k * PI * p.position / 2.0);
                    q = SQRT2 * std::cos(k * PI * p.pickup / 2.0);
                }
                else
                {
                    f = n * c / (2.0 * L_eff);
                    e = SQRT2 * std::sin(n * PI * p.position);
                    q = SQRT2 * std::sin(n * PI * p.pickup);
                }
                double kr = 2.0 * PI * f / c * r;
                double wall = 3e-5 * std::sqrt(f) / r * c;
                double radiation = open_ends * kr * kr * c / (4.0 * L_eff);
                raw.push_back({f, e, q, wall + radiation});
            }
        }

        std::sort(raw.begin(), raw.end(), [](const RawMode &a, const RawMode &b)
                  { return a.f < b.f; });
        int wanted = std::clamp((int)std::lround(p.modes), 1, MAX_MODES);
        double eta = air ? 0.0 : p.loss;
        for (const auto &r : raw)
        {
            if (m.count >= wanted || r.f >= 0.45 * sample_rate)
                break;
            int k = m.count++;
            m.freq[k] = r.f;
            m.decay[k] = PI * r.f * eta + p.air_damp + r.extra;
            m.at_excite[k] = r.at_e;
            m.at_pickup[k] = r.at_p;
        }
    }

    class Voice
    {
    public:
        bool active = false;
        bool held = false;
        int note = -1;
        double age = 0.0;
        VoiceModes modes;

        void start(const ParamsData &p, int n, double vel, double sample_rate)
        {
            dt = 1.0 / sample_rate;
            note = n;
            velocity = vel;
            double f0 = 440.0 * std::pow(2.0, (n - 69) / 12.0);
            compute_modes_for_voice(p, f0, sample_rate, modes);
            set_decay(0.0);
            exciter = p.exciter;
            for (int k = 0; k < MAX_MODES; ++k)
                q[k] = q1[k] = 0.0;
            hammer = false;
            bow_v = 0.0;
            bow_dv = 0.0;

            if (exciter == E_PLUCK)
            {
                double F = p.pluck_f * velocity;
                for (int k = 0; k < modes.count; ++k)
                {
                    double w = 2.0 * PI * modes.freq[k];
                    q[k] = q1[k] = F * modes.at_excite[k] / (modes.mass * w * w);
                }
            }
            else if (exciter == E_STRIKE)
            {
                hammer = true;
                xh = 0.0;
                vh = p.strike_v * velocity;
                off_contact = 0.0;
            }
            else
            {
                bow_f = p.bow_f * velocity;
            }

            y_e_prev = 0.0;
            for (int k = 0; k < modes.count; ++k)
                y_e_prev += modes.at_excite[k] * q[k];
            y_p_prev = 0.0;
            for (int k = 0; k < modes.count; ++k)
                y_p_prev += modes.at_pickup[k] * q[k];
            peak = 0.0;
            quiet = 0.0;
            age = 0.0;
            active = true;
            held = true;
        }

        void release(const ParamsData &p)
        {
            held = false;
            set_decay(p.damper);
        }

        double tick(const ParamsData &p)
        {
            double free[MAX_MODES];
            double y_e_free = 0.0, G = 0.0;
            for (int k = 0; k < modes.count; ++k)
            {
                free[k] = a1[k] * q[k] - a2[k] * q1[k];
                y_e_free += modes.at_excite[k] * free[k];
                G += modes.at_excite[k] * modes.at_excite[k] * b[k];
            }

            double F = 0.0;
            if (exciter == E_STRIKE && hammer)
            {
                double mh = p.hammer_mass, K = p.hammer_k, pw = p.hertz_p;
                double ch = dt * dt / mh;
                double xh_free = xh + vh * dt;
                double d0 = xh_free - y_e_free;
                if (d0 > 0.0)
                {
                    double lo = 0.0, hi = d0 / (G + ch);
                    for (int i = 0; i < 48; ++i)
                    {
                        double mid = 0.5 * (lo + hi);
                        double d = std::max(d0 - (G + ch) * mid, 0.0);
                        if (mid - K * std::pow(d, pw) < 0.0)
                            lo = mid;
                        else
                            hi = mid;
                    }
                    F = 0.5 * (lo + hi);
                }
                vh -= F / mh * dt;
                xh = xh_free - ch * F;
                if (F == 0.0 && vh <= 0.0)
                {
                    off_contact += dt;
                    if (off_contact > 0.005)
                        hammer = false;
                }
                else
                {
                    off_contact = 0.0;
                }
            }
            else if (exciter == E_BOW && held)
            {
                double target = p.bow_v;
                bow_v = std::min(target, bow_v + BOW_ACCEL * dt);
                double Z = G / dt, Fb = bow_f * BOW_MU;
                double dv0 = bow_v - (y_e_free - y_e_prev) / dt;
                auto phi = [](double x)
                { return std::sqrt(2.0 * BOW_SHARPNESS) * x * std::exp(-BOW_SHARPNESS * x * x + 0.5); };
                auto dphi = [](double x)
                {
                    return std::sqrt(2.0 * BOW_SHARPNESS) * std::exp(-BOW_SHARPNESS * x * x + 0.5) * (1.0 - 2.0 * BOW_SHARPNESS * x * x);
                };
                double lo = dv0 - Z * Fb - 1e-12, hi = dv0 + Z * Fb + 1e-12;
                double x = (bow_dv > lo && bow_dv < hi) ? bow_dv : 0.5 * (lo + hi);
                for (int i = 0; i < 40; ++i)
                {
                    double h = x - dv0 + Z * Fb * phi(x);
                    if (std::fabs(h) < 1e-12)
                        break;
                    if (h < 0.0)
                        lo = x;
                    else
                        hi = x;
                    double dh = 1.0 + Z * Fb * dphi(x);
                    double next = dh > 1e-9 ? x - h / dh : 0.5 * (lo + hi);
                    x = (next > lo && next < hi) ? next : 0.5 * (lo + hi);
                }
                bow_dv = x;
                F = Fb * phi(x);
            }

            double y_e = 0.0, y_p = 0.0;
            for (int k = 0; k < modes.count; ++k)
            {
                q1[k] = q[k];
                q[k] = free[k] + b[k] * modes.at_excite[k] * F;
                y_e += modes.at_excite[k] * q[k];
                y_p += modes.at_pickup[k] * q[k];
            }

            double v = (y_p - y_p_prev) / dt;
            y_p_prev = y_p;
            y_e_prev = y_e;
            age += dt;
            double a = std::fabs(v);
            peak = std::max(peak, a);
            bool driven = hammer || (exciter == E_BOW && held);
            if (!driven && a < peak * 3e-5)
                quiet += dt;
            else
                quiet = 0.0;
            if (quiet > 0.2 || age > 60.0 || !std::isfinite(v))
                active = false;
            return std::isfinite(v) ? v : 0.0;
        }

    private:
        double a1[MAX_MODES], a2[MAX_MODES], b[MAX_MODES];
        double q[MAX_MODES], q1[MAX_MODES];
        double dt = 1.0 / 48000.0;
        double velocity = 1.0;
        int exciter = E_PLUCK;
        double xh = 0.0, vh = 0.0, off_contact = 0.0;
        bool hammer = false;
        double bow_v = 0.0, bow_f = 0.0, bow_dv = 0.0;
        double y_e_prev = 0.0, y_p_prev = 0.0;
        double quiet = 0.0, peak = 0.0;

        void set_decay(double extra)
        {
            for (int k = 0; k < modes.count; ++k)
            {
                double sigma = modes.decay[k] + extra;
                double w = 2.0 * PI * modes.freq[k];
                double wd = std::sqrt(std::max(w * w - sigma * sigma, 1e-6));
                double r = std::exp(-sigma * dt);
                a1[k] = 2.0 * r * std::cos(wd * dt);
                a2[k] = r * r;
                b[k] = dt * dt / modes.mass;
            }
        }
    };

    class RoomDSP
    {
    public:
        static constexpr int MAX_DELAY = 192000;

        void prepare(double sr)
        {
            sampleRate = sr;
            for (int i = 0; i < RoomConfig::LINES; ++i)
            {
                line[i].assign(MAX_DELAY, 0.0);
                pos[i] = 0;
                lp[i] = 0.0;
            }
            direct.assign(MAX_DELAY, 0.0);
            dpos = 0;
            air_lp = 0.0;
        }

        void applyConfig(const RoomConfig &c)
        {
            cfg = c;
        }

        void process(double in, double &l, double &r)
        {
            if (direct.empty())
            {
                l = in;
                r = in;
                return;
            }

            int ddel = std::clamp(cfg.ddelay, 1, MAX_DELAY - 1);
            direct[dpos] = in;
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
                o[i] = lp[i];
            }

            double y[RoomConfig::LINES] = {
                0.5 * (o[0] + o[1] + o[2] + o[3]),
                0.5 * (o[0] - o[1] + o[2] - o[3]),
                0.5 * (o[0] + o[1] - o[2] - o[3]),
                0.5 * (o[0] - o[1] - o[2] + o[3])};

            for (int i = 0; i < RoomConfig::LINES; ++i)
            {
                int lineLen = std::clamp(cfg.line_lens[i], 17, MAX_DELAY - 1);

                if (pos[i] >= lineLen)
                    pos[i] = 0;

                double gain = std::min(cfg.g[i], 0.995);
                line[i][pos[i]] = gain * y[i] + air_lp;
                pos[i] = (pos[i] + 1) % lineLen;
            }

            double dry = cfg.direct_gain * air_lp;
            l = dry + cfg.wet * (o[0] + o[2]);
            r = dry + cfg.wet * (o[1] + o[3]);
        }

    private:
        double sampleRate = 48000.0;
        RoomConfig cfg;
        std::vector<double> line[RoomConfig::LINES];
        int pos[RoomConfig::LINES] = {0, 0, 0, 0};
        double lp[RoomConfig::LINES] = {0, 0, 0, 0};
        std::vector<double> direct;
        int dpos = 0;
        double air_lp = 0.0;
    };

    class Engine
    {
    public:
        void prepare(double sr, int /*samplesPerBlock*/)
        {
            sampleRate = sr;
            room.prepare(sr);
        }

        void updateModel(const Model &m)
        {
            model = m;
            room.applyConfig(m.room);
        }

        void noteOn(int note, float velocity)
        {
            int chosen = -1;
            for (int i = 0; i < MAX_VOICES; ++i)
            {
                if (!voices[i].active)
                {
                    chosen = i;
                    break;
                }
            }
            if (chosen < 0)
            {
                chosen = 0;
                for (int i = 1; i < MAX_VOICES; ++i)
                {
                    if (voices[i].age > voices[chosen].age)
                        chosen = i;
                }
            }
            voices[chosen].start(model.params, note, (double)velocity, sampleRate);
        }

        void noteOff(int note)
        {
            for (auto &v : voices)
            {
                if (v.active && v.held && v.note == note)
                    v.release(model.params);
            }
        }

        void render(juce::AudioBuffer<float> &buffer)
        {
            auto *left = buffer.getWritePointer(0);
            auto *right = buffer.getNumChannels() > 1 ? buffer.getWritePointer(1) : nullptr;
            const int frames = buffer.getNumSamples();

            double level = std::pow(10.0, model.params.level / 20.0);
            double release = std::exp(-1.0 / (2.0 * sampleRate));

            for (int i = 0; i < frames; ++i)
            {
                double s = 0.0;
                for (auto &v : voices)
                {
                    if (v.active)
                        s += v.tick(model.params);
                }

                double l, r;
                room.process(s, l, r);

                double currentPeak = std::max(std::fabs(l), std::fabs(r));
                peak = std::max(currentPeak, peak * release);

                double comp = (peak > 0.3) ? (0.3 / peak) : 1.0;

                left[i] = (float)std::tanh(l * comp * level);
                if (right)
                    right[i] = (float)std::tanh(r * comp * level);
            }
        }

    private:
        double sampleRate = 48000.0;
        Model model;
        Voice voices[MAX_VOICES];
        RoomDSP room;
        double peak = 0.0;
    };
} // namespace poc