// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (C) 2026 Anthony Charretier
#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <thread>
#include <atomic>
#include <mutex>
#include <map>
#include <unordered_map>
#include <string>
#include "grm.hpp"
#include "Mailbox.hpp"
#include "GrmlParser.hpp"
#include "GrmlEnvironment.hpp"
#include "AgnosticEngine.hpp"

namespace grm
{
	class DynamicSolverThread
	{
	public:
		DynamicSolverThread(grmg::Mailbox<DynamicGraphModel>& box)
			: mailbox(box), shouldStop(false)
		{
			worker = std::thread(&DynamicSolverThread::run, this);
		}

		~DynamicSolverThread()
		{
			shouldStop.store(true);
			if (worker.joinable())
				worker.join();
		}

		void setSampleRate(double sr) { sampleRate.store(sr); }

		void updateProgram(const grml::Program& prog)
		{
			std::lock_guard<std::mutex> lock(syncMutex);
			pendingProgram = prog;
			hasNewProgram = true;
		}

		void updateNodeValue(const std::string& nodeName, float value)
		{
			std::lock_guard<std::mutex> lock(syncMutex);
			nodeValues[nodeName] = value;
			hasNewValues = true;
		}

	private:
		void run()
		{
			grml::Program activeProgram;
			std::unordered_map<std::string, float> currentValues;

			while (!shouldStop.load())
			{
				mailbox.collect();

				bool needSolve = false;
				{
					std::lock_guard<std::mutex> lock(syncMutex);
					if (hasNewProgram)
					{
						activeProgram = pendingProgram;
						hasNewProgram = false;
						needSolve = true;
					}
					if (hasNewValues)
					{
						currentValues = nodeValues;
						hasNewValues = false;
						needSolve = true;
					}
				}

				if (needSolve && !activeProgram.nodes.empty())
				{
					auto* model = solveAgnostically(activeProgram, currentValues);
					if (model)
						mailbox.post(model);
				}

				std::this_thread::sleep_for(std::chrono::milliseconds(10));
			}
		}

		DynamicGraphModel* solveAgnostically(const grml::Program& prog, const std::unordered_map<std::string, float>& vals)
		{
			grm::Network net;

			for (const auto& pair : prog.nodes)
			{
				double guess = (pair.second.initialValue != 0.0) ? pair.second.initialValue : 1.0;
				net.add_node(pair.first, guess, pair.second.isSigned, pair.second.isFixed);
			}

			std::map<std::string, grm::Measurement> measurements;
			for (const auto& kv : vals)
			{
				if (prog.nodes.find(kv.first) != prog.nodes.end())
				{
					measurements[kv.first] = grm::Measurement{ static_cast<double>(kv.second), 1e-7 };
				}
			}

			for (const auto& obs : prog.observations)
			{
				if (measurements.find(obs.first) == measurements.end() && prog.nodes.find(obs.first) != prog.nodes.end())
				{
					measurements[obs.first] = grm::Measurement{ obs.second, 1e-7 };
				}
			}

			grm::Result result;
			bool solveSuccess = false;
			try
			{
				result = net.solve(measurements);
				solveSuccess = result.converged;
			}
			catch (...)
			{
				solveSuccess = false;
			}

			auto* model = new DynamicGraphModel();

			for (const auto& pair : prog.nodes)
			{
				auto it = result.by_name.find(pair.first);
				if (solveSuccess && it != result.by_name.end())
				{
					model->solvedConstants[pair.first] = it->second;
				}
				else
				{
					auto valIt = vals.find(pair.first);
					if (valIt != vals.end())
						model->solvedConstants[pair.first] = valIt->second;
					else
						model->solvedConstants[pair.first] = pair.second.initialValue;
				}
			}

			model->stateVariables.clear();
			for (const auto& pair : prog.nodes)
			{
				if (pair.second.kind == grml::NodeKind::Var)
				{
					model->stateVariables.insert(pair.first);
				}
			}
			for (const auto& rel : prog.compiledRelations)
			{
				model->stateVariables.insert(rel.targetNode);
			}
			for (const auto& su : prog.compiledStateUpdates)
			{
				model->stateVariables.insert(su.targetNode);
			}

			model->rails = prog.rails;
			model->outLeft = prog.outLeftNode.empty() ? "out" : prog.outLeftNode;
			model->outRight = prog.outRightNode.empty() ? "out_r" : prog.outRightNode;
			model->generalOutputs = prog.outputs;
			model->relations = prog.compiledRelations;
			model->stateUpdates = prog.compiledStateUpdates;

			return model;
		}

		grmg::Mailbox<DynamicGraphModel>& mailbox;
		std::atomic<bool> shouldStop;
		std::atomic<double> sampleRate{ 48000.0 };
		std::thread worker;

		std::mutex syncMutex;
		grml::Program pendingProgram;
		bool hasNewProgram = false;

		std::unordered_map<std::string, float> nodeValues;
		bool hasNewValues = false;
	};
} // namespace grm