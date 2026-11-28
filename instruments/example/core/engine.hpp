// SPDX - License - Identifier : AGPL - 3.0 - or -later
// Copyright(C) 2026 Anthony Charretier
#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include <vector>
#include <cmath>
#include <algorithm>
#include "models/model.hpp"

namespace instrument
{

    static constexpr double SQRT2 = 1.41421356237309504880;

    struct RawMode
    {
        double f, at_e, at_p;
    };

    inline double bar_shape(int n, double beta, double x)
    {
        double s = (n % 2 == 1) ? 1.0 : -1.0;
        return std::cos(beta * x) - std::sin(beta * x) + std::exp(-beta * x) + s * std::exp(-beta * (1.0 - x));
    }

    class RoomDSP
    {
    public:
        static constexpr int MAX_DELAY = 192000;

        void prepare(double sr)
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

    struct ResonatorBank
    {
        int count = 0;
        double a1[MODES_PER_MODULE], a2[MODES_PER_MODULE], b[MODES_PER_MODULE];
        double q[MODES_PER_MODULE], q1[MODES_PER_MODULE];
        double at_e[MODES_PER_MODULE], at_p[MODES_PER_MODULE];
        double mass = 1.0;
        double y_p_prev = 0.0;

        double bow_v = 0.0;
        double bow_dv = 0.0;

        void reset()
        {
            count = 0;
            for (int k = 0; k < MODES_PER_MODULE; ++k)
            {
                q[k] = q1[k] = 0.0;
                a1[k] = a2[k] = b[k] = 0.0;
            }
            y_p_prev = 0.0;
            bow_v = 0.0;
            bow_dv = 0.0;
        }

        void setup(const BodyModuleParams &p, double f0, double sr)
        {
            reset();
            if (p.geom == GEOM_OFF)
                return;

            double noteFreq = f0 * std::pow(2.0, p.pitchOffset / 12.0);
            std::vector<RawMode> raw;

            if (p.geom == GEOM_STRING)
            {
                double r = p.thickness, T = p.tension;
                double mu = p.density * PI * r * r, c = std::sqrt(T / mu);
                double L = c / (2.0 * noteFreq);
                mass = mu * L;
                for (int n = 1; n <= MODES_PER_MODULE; ++n)
                {
                    double f = (n * c / (2.0 * L)) * (1.0 + p.shape_z * 0.05 * n);
                    raw.push_back({f, SQRT2 * std::sin(n * PI * p.pos), SQRT2 * std::sin(n * PI * p.pickup)});
                }
            }
            else if (p.geom == GEOM_BAR)
            {
                static const double BETA[4] = {4.73, 7.85, 11.0, 14.14};
                double K = std::sqrt(p.young * p.thickness * p.thickness / (12.0 * p.density));
                double L = std::sqrt(BETA[0] * BETA[0] * K / (2.0 * PI * noteFreq));
                mass = p.density * p.thickness * p.thickness * 1.5 * L;
                for (int n = 1; n <= MODES_PER_MODULE; ++n)
                {
                    double beta = n <= 4 ? BETA[n - 1] : (2 * n + 1) * PI / 2.0;
                    double arch = (n == 2) ? (1.0 - 0.25 * p.shape_z) : 1.0;
                    double f = (beta * beta * K / (2.0 * PI * L * L)) * arch;
                    raw.push_back({f, bar_shape(n, beta, p.pos), bar_shape(n, beta, p.pickup)});
                }
            }
            else if (p.geom == GEOM_MEMBRANE)
            {
                double sigma = p.density * p.thickness;
                double c = std::sqrt(p.tension / sigma);
                double R = 2.4048 * c / (2.0 * PI * noteFreq);
                mass = sigma * PI * R * R;
                for (int n = 1; n <= MODES_PER_MODULE; ++n)
                {
                    double f = noteFreq * std::sqrt((double)n);
                    raw.push_back({f, std::sin(n * PI * p.pos), std::sin(n * PI * p.pickup)});
                }
            }
            else if (p.geom == GEOM_DISC)
            {
                double h = p.thickness;
                double K = std::sqrt(p.young * h * h / (12.0 * p.density));
                double R = std::sqrt(2.0 * PI * K / noteFreq);
                mass = juce::jmax(0.001, p.density * PI * R * R * h * 0.1);
                double domeShift = p.shape_z * 800.0;
                for (int m_d = 0; m_d <= 5; ++m_d)
                {
                    for (int n_c = 0; n_c <= 3; ++n_c)
                    {
                        if (m_d == 0 && n_c == 0)
                            continue;
                        double beta = (2.0 * n_c + m_d);
                        double f = std::sqrt(std::pow((beta * beta * PI / (2.0 * R * R)) * K, 2.0) + domeShift * domeShift);
                        raw.push_back({f, SQRT2 * std::cos(m_d * PI * p.pos), SQRT2 * std::cos(m_d * PI * p.pickup)});
                    }
                }
            }
            else
            { // PLATE ou TUBE
                double c = 343.0;
                double L = c / (2.0 * noteFreq);
                mass = 0.01;
                for (int n = 1; n <= MODES_PER_MODULE; ++n)
                {
                    double f = n * noteFreq * (1.0 + p.shape_z * 0.08 * n);
                    raw.push_back({f, SQRT2 * std::sin(n * PI * p.pos), SQRT2 * std::sin(n * PI * p.pickup)});
                }
            }

            std::sort(raw.begin(), raw.end(), [](const RawMode &a, const RawMode &b)
                      { return a.f < b.f; });
            double dt = 1.0 / sr;

            for (const auto &r : raw)
            {
                if (count >= MODES_PER_MODULE || r.f >= 0.45 * sr)
                    break;
                int k = count++;
                at_e[k] = r.at_e;
                at_p[k] = r.at_p;

                double sigma = PI * r.f * p.loss + 1.0;
                double w = 2.0 * PI * r.f;
                double wd = std::sqrt(std::max(w * w - sigma * sigma, 1e-6));
                double radius = std::exp(-sigma * dt);

                a1[k] = 2.0 * radius * std::cos(wd * dt);
                a2[k] = radius * radius;
                b[k] = (dt * dt) / mass;
            }
        }

        double tick(double inputForce, double dt)
        {
            if (count == 0)
                return 0.0;
            double y_p = 0.0;
            for (int k = 0; k < count; ++k)
            {
                double free = a1[k] * q[k] - a2[k] * q1[k];
                q1[k] = q[k];
                q[k] = free + b[k] * at_e[k] * inputForce;
                y_p += at_p[k] * q[k];
            }
            double v = (y_p - y_p_prev) / dt;
            y_p_prev = y_p;
            return v;
        }
    };

    class ModularVoice
    {
    public:
        bool active = false;
        bool held = true;
        int note = -1;
        double age = 0.0;
        ResonatorBank bodies[NUM_MODULES];

        void start(const Model &m, int n, double vel, double sr)
        {
            note = n;
            age = 0.0;
            active = true;
            held = true;
            dt = 1.0 / sr;
            exciter = m.exciter;
            velocity = vel;

            double f0 = 440.0 * std::pow(2.0, (n - 69) / 12.0);
            for (int i = 0; i < NUM_MODULES; ++i)
            {
                bodies[i].setup(m.modules[i], f0, sr);
            }

            strikeForce = 0.0;
            if (exciter.type == 0)
            {
                strikeForce = exciter.speed * velocity * 40.0;
            }
            else if (exciter.type == 1)
            {
                strikeForce = exciter.pluck_f * velocity * 10.0;
            }
        }

        void release()
        {
            held = false;
        }

        double tick(const Model &m)
        {
            if (!active)
                return 0.0;
            age += dt;

            double F_in = strikeForce;
            strikeForce *= 0.88;

            double f_mod[NUM_MODULES] = {0.0, 0.0, 0.0, 0.0};
            int targetMod = (exciter.target >= 0 && exciter.target < NUM_MODULES) ? exciter.target : 0;

            if (exciter.type == 2 && held)
            {
                double targetV = 0.2;
                double F_fric = exciter.bow_f * 15.0 * velocity;
                double curV = (bodies[targetMod].count > 0) ? (bodies[targetMod].y_p_prev / dt) : 0.0;
                double dv = targetV - curV;
                double fricForce = F_fric * (dv / (0.1 + std::fabs(dv))) * std::exp(-2.0 * dv * dv);
                f_mod[targetMod] += fricForce;
            }
            else
            {
                if (exciter.target == 4)
                {
                    for (int i = 0; i < NUM_MODULES; ++i)
                    {
                        if (m.modules[i].geom != GEOM_OFF)
                            f_mod[i] += F_in;
                    }
                }
                else
                {
                    f_mod[targetMod] += F_in;
                }
            }

            double v[NUM_MODULES] = {0.0, 0.0, 0.0, 0.0};

            v[0] = bodies[0].tick(f_mod[0], dt);
            v[0] *= (held ? 1.0 : 0.85);

            f_mod[1] += v[0] * m.coupling.c12 * 100.0;
            v[1] = bodies[1].tick(f_mod[1], dt) * (held ? 1.0 : 0.85);

            f_mod[2] += v[1] * m.coupling.c23 * 100.0 + v[0] * m.coupling.c13 * 60.0;
            v[2] = bodies[2].tick(f_mod[2], dt) * (held ? 1.0 : 0.85);

            f_mod[3] += v[2] * m.coupling.c34 * 100.0;
            v[3] = bodies[3].tick(f_mod[3], dt) * (held ? 1.0 : 0.85);

            double mixOut = 0.0;
            for (int i = 0; i < NUM_MODULES; ++i)
            {
                mixOut += v[i] * m.modules[i].outMix;
            }

            if (age > 30.0 || (!held && age > 0.1 && std::fabs(mixOut) < 1e-5))
            {
                active = false;
            }

            return mixOut;
        }

    private:
        double dt = 1.0 / 48000.0;
        ExciterParams exciter;
        double velocity = 1.0;
        double strikeForce = 0.0;
    };

    class Engine
    {
    public:
        void prepare(double sr, int /*samplesPerBlock*/)
        {
            sampleRate = sr;
            room.prepare(sr);
            smoothGain = 1.0;
            peak = 0.0;
        }

        void updateModel(const Model &m)
        {
            model = m;
            room.applyConfig(m.room);
        }

        void noteOn(int note, float velocity)
        {
            int chosen = 0;
            for (int i = 0; i < MAX_VOICES; ++i)
            {
                if (!voices[i].active)
                {
                    chosen = i;
                    break;
                }
                if (voices[i].age > voices[chosen].age)
                    chosen = i;
            }
            voices[chosen].start(model, note, (double)velocity, sampleRate);
        }

        // CORRECTION : Le relâchement de note stoppe l'archet et déclenche l'étouffement
        void noteOff(int note)
        {
            for (int i = 0; i < MAX_VOICES; ++i)
            {
                if (voices[i].active && voices[i].note == note)
                {
                    voices[i].release();
                }
            }
        }

        void render(juce::AudioBuffer<float> &buffer)
        {
            auto *left = buffer.getWritePointer(0);
            auto *right = buffer.getNumChannels() > 1 ? buffer.getWritePointer(1) : nullptr;
            const int frames = buffer.getNumSamples();

            double level = std::pow(10.0, model.masterLevel / 20.0);
            double release = std::exp(-1.0 / (1.5 * sampleRate));
            const double gainAttack = 1.0 - std::exp(-1.0 / (0.015 * sampleRate));
            const double gainRelease = 1.0 - std::exp(-1.0 / (0.120 * sampleRate));

            for (int i = 0; i < frames; ++i)
            {
                double s = 0.0;
                for (auto &v : voices)
                {
                    if (v.active)
                        s += v.tick(model);
                }

                double l, r;
                room.process(s, l, r);

                double currentPeak = std::max(std::fabs(l), std::fabs(r));
                peak = std::max(currentPeak, peak * release);

                double targetGain = (peak > 0.4) ? (0.4 / peak) : 1.0;
                double coeff = (targetGain < smoothGain) ? gainAttack : gainRelease;
                smoothGain += coeff * (targetGain - smoothGain);

                left[i] = (float)std::tanh(l * smoothGain * level);
                if (right)
                    right[i] = (float)std::tanh(r * smoothGain * level);
            }
        }

    private:
        double sampleRate = 48000.0;
        Model model;
        ModularVoice voices[MAX_VOICES];
        RoomDSP room;
        double peak = 0.0;
        double smoothGain = 1.0;
    };

} // namespace instrument