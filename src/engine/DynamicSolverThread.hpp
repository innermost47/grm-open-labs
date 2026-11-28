// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (C) 2026 Anthony Charretier
#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <algorithm>
#include <atomic>
#include <cmath>
#include <map>
#include <mutex>
#include <string>
#include <thread>
#include <unordered_map>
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

		void setSampleRate(double sr)
		{
			const double safeSr = (std::isfinite(sr) && sr > 0.0) ? std::clamp(sr, 8000.0, 384000.0) : 48000.0;
			sampleRate.store(safeSr);
		}

		void updateProgram(const grml::Program& prog)
		{
			std::lock_guard<std::mutex> lock(syncMutex);
			pendingProgram = prog;
			hasNewProgram = true;
		}

		void updateNodeValue(const std::string& nodeName, float value)
		{
			const float safeVal = std::isfinite(value) ? value : 0.0f;
			std::lock_guard<std::mutex> lock(syncMutex);
			auto it = nodeValues.find(nodeName);
			if (it == nodeValues.end() || std::abs(it->second - safeVal) > 1e-6f)
			{
				nodeValues[nodeName] = safeVal;
				hasNewValues = true;
			}
		}

	private:
		static double sanitizeGuessForNode(double rawInitial, bool isLinear) noexcept
		{
			if (!std::isfinite(rawInitial))
				return isLinear ? 0.0 : 1.0;

			if (isLinear)
				return rawInitial;

			return (rawInitial > 0.0) ? rawInitial : 1.0;
		}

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
					try
					{
						auto* model = solveAgnostically(activeProgram, currentValues);
						if (model != nullptr)
							mailbox.post(model);
					}
					catch (...)
					{
						// Keep running safely without crashing the solver thread
					}
				}

				std::this_thread::sleep_for(std::chrono::milliseconds(10));
			}
		}

		DynamicGraphModel* solveAgnostically(const grml::Program& prog, const std::unordered_map<std::string, float>& vals)
		{
			grm::Network net;

			for (const auto& pair : prog.nodes)
			{
				const bool isLinear = pair.second.isSigned;
				const double guess = sanitizeGuessForNode(pair.second.initialValue, isLinear);
				net.add_node(pair.first, guess, isLinear, pair.second.isFixed);
			}

			std::map<std::string, grm::Measurement> measurements;
			for (const auto& kv : vals)
			{
				if (prog.nodes.find(kv.first) != prog.nodes.end() && std::isfinite(kv.second))
				{
					measurements[kv.first] = grm::Measurement{ static_cast<double>(kv.second), 1e-7 };
				}
			}

			for (const auto& obs : prog.observations)
			{
				if (measurements.find(obs.first) == measurements.end() &&
					prog.nodes.find(obs.first) != prog.nodes.end() &&
					std::isfinite(obs.second))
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
				if (solveSuccess && it != result.by_name.end() && std::isfinite(it->second))
				{
					model->solvedConstants[pair.first] = it->second;
				}
				else
				{
					auto valIt = vals.find(pair.first);
					if (valIt != vals.end() && std::isfinite(valIt->second))
						model->solvedConstants[pair.first] = static_cast<double>(valIt->second);
					else
						model->solvedConstants[pair.first] = std::isfinite(pair.second.initialValue) ? pair.second.initialValue : 0.0;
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