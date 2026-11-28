// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (C) 2026 Anthony Charretier
#pragma once

#include <string>
#include <vector>
#include <unordered_map>
#include <cmath>
#include <algorithm>
#include <juce_audio_basics/juce_audio_basics.h>
#include "GrmlEnvironment.hpp"
#include "RoomDSP.hpp"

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
			sampleRate = sr;
			runtimeEnv.clear();
			targetEnv.clear();
			nextStatesBuffer.clear();
			roomDSP.prepare(sr);
			roomConfigured = false;
		}

		void updateModel(const DynamicGraphModel& model)
		{
			activeModel = model;
			nextStatesBuffer.resize(activeModel.stateUpdates.size());

			for (const auto& kv : activeModel.solvedConstants)
			{
				targetEnv[kv.first] = kv.second;
				if (!runtimeEnv.count(kv.first))
					runtimeEnv[kv.first] = kv.second;
			}
			updateRoomConfigIfNeeded();
		}

		void updateTelemetry() noexcept
		{
			if (telemetryMutex.try_lock())
			{
				cachedRuntimeEnv = runtimeEnv;
				telemetryMutex.unlock();
			}
		}

		bool getTelemetry(std::unordered_map<std::string, double>& dest)
		{
			if (telemetryMutex.try_lock())
			{
				dest = cachedRuntimeEnv;
				telemetryMutex.unlock();
				return true;
			}
			return false;
		}

		void setInput(const std::string& nodeName, double value)
		{
			runtimeEnv[nodeName] = value;
			targetEnv[nodeName] = value;
		}

		inline void process(float& outL, float& outR) noexcept
		{
			for (auto& kv : targetEnv)
			{
				const std::string& name = kv.first;

				bool isFastTrigger = (name == "gate" || name == "velocity" || name == "note" ||
					name == "pitchbend" || name == "modwheel");

				if (!isFastTrigger && activeModel.stateVariables.find(name) == activeModel.stateVariables.end())
				{
					runtimeEnv[name] += 0.05 * (kv.second - runtimeEnv[name]);
				}
			}

			for (const auto& rel : activeModel.relations)
			{
				double val = rel.expression.eval(runtimeEnv);
				auto rIt = activeModel.rails.find(rel.targetNode);
				if (rIt != activeModel.rails.end())
					val = std::clamp(val, -rIt->second, rIt->second);

				runtimeEnv[rel.targetNode] = val;
			}

			double l = 0.0, r = 0.0;
			auto itL = runtimeEnv.find(activeModel.outLeft);
			if (itL != runtimeEnv.end()) l = itL->second;

			auto itR = runtimeEnv.find(activeModel.outRight);
			if (itR != runtimeEnv.end()) r = itR->second;
			else r = l;

			for (const auto& outNode : activeModel.generalOutputs)
			{
				if (outNode != "out" && outNode != "out_r")
				{
					auto oIt = runtimeEnv.find(outNode);
					if (oIt != runtimeEnv.end())
					{
						l += oIt->second;
						r += oIt->second;
					}
				}
			}

			double wetL = 0.0, wetR = 0.0;
			roomDSP.process(0.5 * (l + r), wetL, wetR);

			outL = static_cast<float>(std::tanh(wetL));
			outR = static_cast<float>(std::tanh(wetR));

			for (size_t i = 0; i < activeModel.stateUpdates.size(); ++i)
			{
				const auto& su = activeModel.stateUpdates[i];
				double nextVal = su.expression.eval(runtimeEnv);
				auto rIt = activeModel.rails.find(su.targetNode);
				if (rIt != activeModel.rails.end())
					nextVal = std::clamp(nextVal, -rIt->second, rIt->second);

				nextStatesBuffer[i] = { su.targetNode, nextVal };
			}

			for (const auto& ns : nextStatesBuffer)
			{
				runtimeEnv[ns.first] = ns.second;
			}

			updateTelemetry();
		}

		void render(juce::AudioBuffer<float>& buffer, int startSample, int numSamples)
		{
			auto* channelL = buffer.getWritePointer(0);
			auto* channelR = buffer.getNumChannels() > 1 ? buffer.getWritePointer(1) : channelL;

			for (int i = startSample; i < startSample + numSamples; ++i)
			{
				float l = 0.0f, r = 0.0f;
				process(l, r);
				channelL[i] += l;
				channelR[i] += r;
			}
		}

		void render(juce::AudioBuffer<float>& buffer)
		{
			render(buffer, 0, buffer.getNumSamples());
		}

	private:
		void updateRoomConfigIfNeeded()
		{
			double roomSize = targetEnv.count("room") ? targetEnv["room"] : 8.0;
			double absorption = targetEnv.count("absorption") ? targetEnv["absorption"] : 0.2;
			double distance = targetEnv.count("distance") ? targetEnv["distance"] : 2.0;
			double temp = targetEnv.count("temperature") ? targetEnv["temperature"] : 20.0;

			if (roomConfigured &&
				std::abs(roomSize - lastRoom) < 0.05 &&
				std::abs(absorption - lastAbs) < 0.02 &&
				std::abs(distance - lastDist) < 0.05 &&
				std::abs(temp - lastTemp) < 0.2)
			{
				return;
			}

			lastRoom = roomSize; lastAbs = absorption; lastDist = distance; lastTemp = temp;
			roomConfigured = true;

			grmg::RoomConfig cfg;
			double c = 331.3 * std::sqrt(1.0 + temp / 273.15);
			double V = roomSize * (0.75 * roomSize) * std::max(2.4, 0.35 * roomSize);
			double S = 2.0 * (roomSize * (0.75 * roomSize) + roomSize * 2.4 + (0.75 * roomSize) * 2.4);
			double rt60 = 0.161 * V / (S * std::clamp(absorption, 0.01, 1.0));
			double mfp = 4.0 * V / S;

			const double spread[4] = { 1.0, 1.31, 1.71, 2.13 };
			for (int i = 0; i < 4; ++i)
			{
				cfg.line_lens[i] = std::max(17, (int)(mfp / c * sampleRate * spread[i])) | 1;
				cfg.g[i] = std::pow(10.0, -3.0 * cfg.line_lens[i] / (rt60 * sampleRate));
			}

			cfg.ddelay = std::max(1, (int)(distance / c * sampleRate));
			cfg.direct_gain = 1.0 / std::max(0.1, distance);
			cfg.wet = std::clamp(1.0 / std::sqrt(V / rt60 + 1e-4), 0.05, 0.7);
			cfg.air_a = std::exp(-2.0 * 3.14159 * (1e5 / std::max(0.5, distance)) / sampleRate);

			roomDSP.applyConfig(cfg);
		}

		double sampleRate = 48000.0;
		DynamicGraphModel activeModel;
		std::unordered_map<std::string, double> runtimeEnv;
		std::unordered_map<std::string, double> targetEnv;
		std::vector<std::pair<std::string, double>> nextStatesBuffer;
		grmg::RoomDSP roomDSP;
		std::mutex telemetryMutex;
		std::unordered_map<std::string, double> cachedRuntimeEnv;
		bool roomConfigured = false;
		double lastRoom = -1.0, lastAbs = -1.0, lastDist = -1.0, lastTemp = -1.0;
	};
} // namespace grm