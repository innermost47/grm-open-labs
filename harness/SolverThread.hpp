// SPDX - License - Identifier : AGPL - 3.0 - or -later
// Copyright(C) 2026 Anthony Charretier
#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include <thread>
#include <atomic>
#include <chrono>
#include <cmath>
#include <vector>
#include "Mailbox.hpp"
#include "InstrumentContract.hpp"
#include "models/parameters.hpp"
#include "models/model.hpp"
#include "core/networks.hpp"

class SolverThread
{
public:
    SolverThread(juce::AudioProcessorValueTreeState &apvts, grmg::Mailbox<poc::Model> &box)
        : tree(apvts), mailbox(box), shouldStop(false)
    {
        worker = std::thread(&SolverThread::run, this);
    }

    ~SolverThread()
    {
        shouldStop.store(true);
        if (worker.joinable())
            worker.join();
    }

    void setSampleRate(double sr) { sampleRate.store(sr); }

private:
    void run()
    {
        std::vector<float> lastValues(poc::get_model_parameters().size(), -9999.0f);
        poc::Model *currentModel = nullptr;

        while (!shouldStop.load())
        {
            mailbox.collect();

            bool changed = false;
            grm::Settings settings;
            const auto &defs = poc::get_model_parameters();

            for (size_t i = 0; i < defs.size(); ++i)
            {
                float val = *tree.getRawParameterValue(defs[i].id);
                if (std::abs(val - lastValues[i]) > 1e-5f)
                {
                    changed = true;
                    lastValues[i] = val;
                }
                settings.values[defs[i].id] = val;
            }

            if (changed || currentModel == nullptr)
            {
                auto *newModel = new poc::Model();
                poc::solve_network(settings, sampleRate.load(), *newModel);

                currentModel = newModel;
                mailbox.post(newModel);
            }

            std::this_thread::sleep_for(std::chrono::milliseconds(25));
        }
    }

    juce::AudioProcessorValueTreeState &tree;
    grmg::Mailbox<poc::Model> &mailbox;
    std::atomic<bool> shouldStop;
    std::atomic<double> sampleRate{44100.0};
    std::thread worker;
};