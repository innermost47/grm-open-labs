// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (C) 2026 Anthony Charretier
#pragma once

#include <string>
#include <vector>
#include <unordered_map>
#include <unordered_set>
#include <mutex>
#include <cmath>
#include <algorithm>
#include <juce_audio_basics/juce_audio_basics.h>
#include "GrmlEnvironment.hpp"

namespace grm
{
	struct DynamicGraphModel
	{
		std::unordered_map<std::string, double> solvedConstants;
		std::unordered_set<std::string> stateVariables;
		std::vector<grml::Assignment> relations;
		std::vector<grml::Assignment> stateUpdates;
		std::unordered_map<std::string, double> rails;
		std::string outLeft = "out";
		std::string outRight = "out_r";
		std::vector<std::string> generalOutputs;
	};

	class AgnosticEngine
	{
	public:
		void prepare(double sr)
		{
			sampleRate = (sr > 0.0) ? sr : 48000.0;
			runtimeEnv.clear();
			targetEnv.clear();
			nextStatesBuffer.clear();
		}

		void updateModel(const DynamicGraphModel &model)
		{
			activeModel = model;
			nextStatesBuffer.resize(activeModel.stateUpdates.size());

			for (const auto &kv : activeModel.solvedConstants)
			{
				const std::string &name = kv.first;
				bool isMidiInput = (name == "gate" || name == "velocity" || name == "note" ||
									name == "pitch" || name == "freq" || name == "pitchbend" || name == "modwheel");
				if (isMidiInput)
					continue;

				targetEnv[name] = kv.second;
				if (runtimeEnv.find(name) == runtimeEnv.end())
					runtimeEnv[name] = kv.second;
			}
		}

		void updateTelemetry() noexcept
		{
			if (telemetryMutex.try_lock())
			{
				cachedRuntimeEnv = runtimeEnv;
				telemetryMutex.unlock();
			}
		}

		bool getTelemetry(std::unordered_map<std::string, double> &dest)
		{
			if (telemetryMutex.try_lock())
			{
				dest = cachedRuntimeEnv;
				telemetryMutex.unlock();
				return true;
			}
			return false;
		}

		void setInput(const std::string &nodeName, double value)
		{
			runtimeEnv[nodeName] = value;
			targetEnv[nodeName] = value;
		}

		inline void process(float &outL, float &outR) noexcept
		{
			for (const auto &kv : targetEnv)
			{
				const std::string &name = kv.first;
				bool isMidiInput = (name == "gate" || name == "velocity" || name == "note" ||
									name == "pitch" || name == "freq" || name == "pitchbend" || name == "modwheel");

				if (!isMidiInput && activeModel.stateVariables.find(name) == activeModel.stateVariables.end())
				{
					double &cur = runtimeEnv[name];
					cur += 0.05 * (kv.second - cur);
				}
			}

			for (const auto &rel : activeModel.relations)
			{
				double val = rel.expression.eval(runtimeEnv);
				if (!std::isfinite(val))
					val = 0.0;

				auto rIt = activeModel.rails.find(rel.targetNode);
				if (rIt != activeModel.rails.end())
					val = std::clamp(val, -rIt->second, rIt->second);

				runtimeEnv[rel.targetNode] = val;
			}

			double l = 0.0;
			double r = 0.0;

			auto itL = runtimeEnv.find(activeModel.outLeft);
			if (itL != runtimeEnv.end() && std::isfinite(itL->second))
				l = itL->second;

			auto itR = runtimeEnv.find(activeModel.outRight);
			if (itR != runtimeEnv.end() && std::isfinite(itR->second))
				r = itR->second;
			else
				r = l;

			for (const auto &outNode : activeModel.generalOutputs)
			{
				if (outNode != activeModel.outLeft && outNode != activeModel.outRight)
				{
					auto oIt = runtimeEnv.find(outNode);
					if (oIt != runtimeEnv.end() && std::isfinite(oIt->second))
					{
						l += oIt->second;
						r += oIt->second;
					}
				}
			}

			outL = static_cast<float>(std::tanh(l));
			outR = static_cast<float>(std::tanh(r));

			for (size_t i = 0; i < activeModel.stateUpdates.size(); ++i)
			{
				const auto &su = activeModel.stateUpdates[i];
				double nextVal = su.expression.eval(runtimeEnv);
				if (!std::isfinite(nextVal))
					nextVal = 0.0;

				auto rIt = activeModel.rails.find(su.targetNode);
				if (rIt != activeModel.rails.end())
					nextVal = std::clamp(nextVal, -rIt->second, rIt->second);

				nextStatesBuffer[i] = {su.targetNode, nextVal};
			}

			for (const auto &ns : nextStatesBuffer)
			{
				runtimeEnv[ns.first] = ns.second;
			}

			updateTelemetry();
		}

		void render(juce::AudioBuffer<float> &buffer, int startSample, int numSamples)
		{
			auto *channelL = buffer.getWritePointer(0);
			auto *channelR = buffer.getNumChannels() > 1 ? buffer.getWritePointer(1) : channelL;

			for (int i = startSample; i < startSample + numSamples; ++i)
			{
				float l = 0.0f;
				float r = 0.0f;
				process(l, r);
				channelL[i] += l;
				channelR[i] += r;
			}
		}

		void render(juce::AudioBuffer<float> &buffer)
		{
			render(buffer, 0, buffer.getNumSamples());
		}

	private:
		double sampleRate = 48000.0;
		DynamicGraphModel activeModel;
		std::unordered_map<std::string, double> runtimeEnv;
		std::unordered_map<std::string, double> targetEnv;
		std::vector<std::pair<std::string, double>> nextStatesBuffer;
		std::mutex telemetryMutex;
		std::unordered_map<std::string, double> cachedRuntimeEnv;
	};
} // namespace grm