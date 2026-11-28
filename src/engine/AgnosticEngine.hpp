// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (C) 2026 Anthony Charretier
#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>
#include <exception>
#include <mutex>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>
#include <juce_audio_basics/juce_audio_basics.h>
#include "EngineDiagnostics.hpp"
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
		EngineDiagnostics diagnostics;

		void prepare(double sr)
		{
			try
			{
				sampleRate = (sr > 0.0 && std::isfinite(sr)) ? std::clamp(sr, 8000.0, 384000.0) : 48000.0;
				diagnostics.lastSampleRate.store(sampleRate, std::memory_order_relaxed);
				grml::roomUnitState().ensurePrepared(sampleRate);
				slots.clear();
				targetSlots.clear();
				slotIndexByName.clear();
				smoothBindings.clear();
				compiledRelations.clear();
				compiledStateUpdates.clear();
				outputSlots.clear();
				nextStateValues.clear();
				midiSlotBindings.clear();
				hasActiveModel = false;
				outLeftSlot = -1;
				outRightSlot = -1;
				hasOutRight = false;
				telemetryCounter = 0;
				diagnostics.slotCount.store(0, std::memory_order_relaxed);
			}
			catch (...)
			{
				diagnostics.recordException(101);
			}
		}

		void updateModel(const DynamicGraphModel& model)
		{
			try
			{
				if (hasActiveModel && !hasModelChanged(activeModel, model))
				{
					syncMidiSlots();
					return;
				}

				diagnostics.updateModelCallCount.fetch_add(1, std::memory_order_relaxed);

				std::vector<double> prevSlots = slots;
				std::unordered_map<std::string, int> prevIndices = slotIndexByName;

				activeModel = model;
				hasActiveModel = true;
				slots.clear();
				targetSlots.clear();
				slotIndexByName.clear();
				smoothBindings.clear();
				compiledRelations.clear();
				compiledStateUpdates.clear();
				outputSlots.clear();
				nextStateValues.clear();
				midiSlotBindings.clear();
				outLeftSlot = -1;
				outRightSlot = -1;
				hasOutRight = false;

				auto ensureSlot = [&](const std::string& name, double initVal) -> int
					{
						auto it = slotIndexByName.find(name);
						if (it != slotIndexByName.end())
							return it->second;

						const int idx = static_cast<int>(slots.size());
						double val = std::isfinite(initVal) ? initVal : 0.0;
						auto prevIt = prevIndices.find(name);
						if (prevIt != prevIndices.end() && prevIt->second >= 0 &&
							prevIt->second < static_cast<int>(prevSlots.size()))
						{
							const double carried = prevSlots[static_cast<size_t>(prevIt->second)];
							if (std::isfinite(carried))
								val = carried;
						}
						slots.push_back(val);
						targetSlots.push_back(val);
						slotIndexByName.emplace(name, idx);
						return idx;
					};

				for (const auto& kv : activeModel.solvedConstants)
				{
					ensureSlot(kv.first, kv.second);
				}
				for (const auto& rel : activeModel.relations)
				{
					ensureSlot(rel.targetNode, 0.0);
				}
				for (const auto& su : activeModel.stateUpdates)
				{
					ensureSlot(su.targetNode, 0.0);
				}

				outLeftSlot = ensureSlot(activeModel.outLeft, 0.0);
				hasOutRight = !activeModel.outRight.empty() && (activeModel.outRight != activeModel.outLeft);
				outRightSlot = hasOutRight ? ensureSlot(activeModel.outRight, 0.0) : outLeftSlot;

				for (const auto& outName : activeModel.generalOutputs)
				{
					if (outName != activeModel.outLeft && outName != activeModel.outRight)
					{
						outputSlots.push_back(ensureSlot(outName, 0.0));
					}
				}

				int missingMask = 0;
				const char* coreMidiNames[5] = { "gate", "velocity", "note", "pitch", "freq" };
				for (int m = 0; m < 5; ++m)
				{
					if (slotIndexByName.find(coreMidiNames[m]) == slotIndexByName.end())
						missingMask |= (1 << m);
				}
				diagnostics.missingMidiSlotsMask.store(missingMask, std::memory_order_relaxed);
				diagnostics.slotCount.store(static_cast<int>(slots.size()), std::memory_order_relaxed);

				for (size_t i = 0; i < kMidiParamCount; ++i)
				{
					auto mIt = slotIndexByName.find(kMidiParamNames[i]);
					if (mIt != slotIndexByName.end())
					{
						midiSlotBindings.push_back({ static_cast<int>(i), mIt->second });
					}
				}

				syncMidiSlots();

				for (const auto& kv : activeModel.solvedConstants)
				{
					const std::string& name = kv.first;
					if (isMidiParamName(name))
						continue;
					if (activeModel.stateVariables.find(name) != activeModel.stateVariables.end())
						continue;

					const int idx = ensureSlot(name, kv.second);
					const double safeInit = std::isfinite(kv.second) ? kv.second : 0.0;
					targetSlots[static_cast<size_t>(idx)] = safeInit;
					smoothBindings.push_back({ idx, safeInit });
				}

				syncMidiSlots();

				compiledRelations.reserve(activeModel.relations.size());
				for (const auto& rel : activeModel.relations)
				{
					CompiledAssignment ca;
					ca.targetSlot = ensureSlot(rel.targetNode, 0.0);
					ca.code = compileExpr(rel.expression, ensureSlot);
					auto rIt = activeModel.rails.find(rel.targetNode);
					if (rIt != activeModel.rails.end() && std::isfinite(rIt->second) && rIt->second > 0.0)
					{
						ca.hasRail = true;
						ca.railLimit = rIt->second;
					}
					compiledRelations.push_back(std::move(ca));
				}

				compiledStateUpdates.reserve(activeModel.stateUpdates.size());
				nextStateValues.assign(activeModel.stateUpdates.size(), 0.0);
				for (const auto& su : activeModel.stateUpdates)
				{
					CompiledAssignment ca;
					ca.targetSlot = ensureSlot(su.targetNode, 0.0);
					ca.code = compileExpr(su.expression, ensureSlot);
					auto rIt = activeModel.rails.find(su.targetNode);
					if (rIt != activeModel.rails.end() && std::isfinite(rIt->second) && rIt->second > 0.0)
					{
						ca.hasRail = true;
						ca.railLimit = rIt->second;
					}
					compiledStateUpdates.push_back(std::move(ca));
				}

				syncMidiSlots();
				updateTelemetry();
			}
			catch (...)
			{
				diagnostics.recordException(201);
			}
		}

		void updateTelemetry() noexcept
		{
			try
			{
				if (telemetryMutex.try_lock())
				{
					cachedRuntimeEnv.clear();
					cachedRuntimeEnv.reserve(slotIndexByName.size() + 24);
					for (const auto& kv : slotIndexByName)
					{
						if (kv.second >= 0 && kv.second < static_cast<int>(slots.size()))
							cachedRuntimeEnv[kv.first] = slots[static_cast<size_t>(kv.second)];
					}
					diagnostics.exportToTelemetry(cachedRuntimeEnv);
					telemetryMutex.unlock();
				}
			}
			catch (...)
			{
				diagnostics.recordException(301);
			}
		}

		bool getTelemetry(std::unordered_map<std::string, double>& dest)
		{
			try
			{
				if (telemetryMutex.try_lock())
				{
					dest = cachedRuntimeEnv;
					telemetryMutex.unlock();
					return true;
				}
			}
			catch (...)
			{
				diagnostics.recordException(302);
			}
			return false;
		}

		void setInput(const std::string& nodeName, double value)
		{
			try
			{
				const double safeVal = std::isfinite(value) ? value : 0.0;
				const int midiIdx = findMidiParamIndex(nodeName);
				if (midiIdx >= 0)
				{
					midiCacheValues[static_cast<size_t>(midiIdx)] = safeVal;
					midiCacheActive[static_cast<size_t>(midiIdx)] = true;
				}

				auto it = slotIndexByName.find(nodeName);
				if (it == slotIndexByName.end())
				{
					if (midiIdx < 0)
						diagnostics.recordSetInputMiss();
					return;
				}

				const int idx = it->second;
				if (idx < 0 || idx >= static_cast<int>(slots.size()))
				{
					diagnostics.recordSetInputMiss();
					return;
				}

				slots[static_cast<size_t>(idx)] = safeVal;
				if (idx < static_cast<int>(targetSlots.size()))
					targetSlots[static_cast<size_t>(idx)] = safeVal;

				for (auto& sb : smoothBindings)
				{
					if (sb.slot == idx)
						sb.target = safeVal;
				}
			}
			catch (...)
			{
				diagnostics.recordException(401);
			}
		}

		inline void process(float& outL, float& outR) noexcept
		{
			try
			{
				const int numSlots = static_cast<int>(slots.size());
				if (numSlots <= 0)
				{
					outL = 0.0f;
					outR = 0.0f;
					return;
				}

				syncMidiSlots();

				for (auto& sb : smoothBindings)
				{
					if (sb.slot < 0 || sb.slot >= numSlots)
						continue;
					const double tgt = (sb.slot < static_cast<int>(targetSlots.size()))
						? targetSlots[static_cast<size_t>(sb.slot)]
						: sb.target;
					double& cur = slots[static_cast<size_t>(sb.slot)];
					const double diff = tgt - cur;
					if (std::abs(diff) > 1e-9)
						cur += 0.05 * diff;
					else
						cur = tgt;
				}

				for (const auto& rel : compiledRelations)
				{
					if (rel.targetSlot < 0 || rel.targetSlot >= numSlots)
						continue;
					double val = evalCode(rel.code, slots);
					if (rel.hasRail)
						val = std::clamp(val, -rel.railLimit, rel.railLimit);
					slots[static_cast<size_t>(rel.targetSlot)] = val;
				}

				double l = (outLeftSlot >= 0 && outLeftSlot < numSlots)
					? slots[static_cast<size_t>(outLeftSlot)]
					: 0.0;
				double r = hasOutRight
					? ((outRightSlot >= 0 && outRightSlot < numSlots)
						? slots[static_cast<size_t>(outRightSlot)]
						: 0.0)
					: l;

				for (int extraSlot : outputSlots)
				{
					if (extraSlot >= 0 && extraSlot < numSlots)
					{
						const double extra = slots[static_cast<size_t>(extraSlot)];
						l += extra;
						r += extra;
					}
				}

				outL = static_cast<float>(l);
				outR = static_cast<float>(r);

				const size_t numUpdates = compiledStateUpdates.size();
				for (size_t i = 0; i < numUpdates; ++i)
				{
					const auto& su = compiledStateUpdates[i];
					if (su.targetSlot < 0 || su.targetSlot >= numSlots)
						continue;
					double nextVal = evalCode(su.code, slots);
					if (su.hasRail)
						nextVal = std::clamp(nextVal, -su.railLimit, su.railLimit);
					nextStateValues[i] = nextVal;
				}

				for (size_t i = 0; i < numUpdates; ++i)
				{
					const int tgtSlot = compiledStateUpdates[i].targetSlot;
					if (tgtSlot >= 0 && tgtSlot < numSlots)
						slots[static_cast<size_t>(tgtSlot)] = nextStateValues[i];
				}
			}
			catch (...)
			{
				diagnostics.recordException(501);
				outL = 0.0f;
				outR = 0.0f;
			}
		}

		void render(juce::AudioBuffer<float>& buffer, int startSample, int numSamples)
		{
			try
			{
				diagnostics.renderCallCount.fetch_add(1, std::memory_order_relaxed);

				const int totalSamples = buffer.getNumSamples();
				const int numChannels = buffer.getNumChannels();
				if (totalSamples <= 0 || numChannels <= 0 || numSamples <= 0)
					return;

				const int safeStart = std::clamp(startSample, 0, totalSamples);
				const int safeEnd = std::clamp(safeStart + numSamples, safeStart, totalSamples);
				const int count = safeEnd - safeStart;
				if (count <= 0)
					return;

				auto* channelL = buffer.getWritePointer(0);
				auto* channelR = (numChannels > 1) ? buffer.getWritePointer(1) : channelL;
				if (channelL == nullptr || channelR == nullptr)
					return;

				for (int i = safeStart; i < safeEnd; ++i)
				{
					float l = 0.0f;
					float r = 0.0f;
					process(l, r);
					channelL[i] += l;
					channelR[i] += r;
				}

				bool bad = false;
				for (int i = safeStart; i < safeEnd; ++i)
				{
					const float vL = channelL[i];
					const float vR = channelR[i];
					bad |= !std::isfinite(vL) || !std::isfinite(vR) ||
						std::abs(vL) > 1e6f || std::abs(vR) > 1e6f;
				}
				if (bad)
				{
					diagnostics.recordBadBlock();
					for (int i = safeStart; i < safeEnd; ++i)
					{
						channelL[i] = 0.0f;
						channelR[i] = 0.0f;
					}
					std::fill(slots.begin(), slots.end(), 0.0);
					for (const auto& sb : smoothBindings)
					{
						if (sb.slot >= 0 && sb.slot < static_cast<int>(slots.size()))
						{
							const double tgt = (sb.slot < static_cast<int>(targetSlots.size()))
								? targetSlots[static_cast<size_t>(sb.slot)]
								: sb.target;
							slots[static_cast<size_t>(sb.slot)] = std::isfinite(tgt) ? tgt : 0.0;
						}
					}
					syncMidiSlots();
					grml::roomUnitState().ensurePrepared(sampleRate);
				}

				telemetryCounter += count;
				if (telemetryCounter >= 256)
				{
					telemetryCounter = 0;
					updateTelemetry();
				}
			}
			catch (...)
			{
				diagnostics.recordException(601);
			}
		}

		void render(juce::AudioBuffer<float>& buffer)
		{
			render(buffer, 0, buffer.getNumSamples());
		}

	private:
		static constexpr size_t kMidiParamCount = 7;
		static constexpr std::array<const char*, kMidiParamCount> kMidiParamNames = {
			"gate", "velocity", "note", "pitch", "freq", "pitchbend", "modwheel" };

		struct SmoothBinding
		{
			int slot = -1;
			double target = 0.0;
		};

		struct MidiSlotBinding
		{
			int midiIdx = -1;
			int slot = -1;
		};

		struct Instr
		{
			grml::OpType op = grml::OpType::Value;
			double imm = 0.0;
			int slot = -1;
		};

		struct CompiledAssignment
		{
			int targetSlot = -1;
			std::vector<Instr> code;
			bool hasRail = false;
			double railLimit = 0.0;
		};

		static int findMidiParamIndex(const std::string& name) noexcept
		{
			for (size_t i = 0; i < kMidiParamCount; ++i)
			{
				if (name == kMidiParamNames[i])
					return static_cast<int>(i);
			}
			return -1;
		}

		static bool isMidiParamName(const std::string& name) noexcept
		{
			return findMidiParamIndex(name) >= 0;
		}

		inline void syncMidiSlots() noexcept
		{
			const int numSlots = static_cast<int>(slots.size());
			for (const auto& mb : midiSlotBindings)
			{
				if (mb.midiIdx < 0 || mb.midiIdx >= static_cast<int>(kMidiParamCount))
					continue;
				if (!midiCacheActive[static_cast<size_t>(mb.midiIdx)])
					continue;
				if (mb.slot < 0 || mb.slot >= numSlots)
					continue;
				const double cachedVal = midiCacheValues[static_cast<size_t>(mb.midiIdx)];
				slots[static_cast<size_t>(mb.slot)] = cachedVal;
				if (mb.slot < static_cast<int>(targetSlots.size()))
					targetSlots[static_cast<size_t>(mb.slot)] = cachedVal;
			}
		}

		static bool hasModelChanged(const DynamicGraphModel& prev, const DynamicGraphModel& next) noexcept
		{
			if (prev.outLeft != next.outLeft || prev.outRight != next.outRight)
				return true;
			if (prev.generalOutputs != next.generalOutputs)
				return true;
			if (prev.stateVariables != next.stateVariables)
				return true;
			if (prev.solvedConstants.size() != next.solvedConstants.size())
				return true;
			if (prev.rails.size() != next.rails.size())
				return true;
			if (prev.relations.size() != next.relations.size() ||
				prev.stateUpdates.size() != next.stateUpdates.size())
				return true;

			for (const auto& kv : next.solvedConstants)
			{
				auto it = prev.solvedConstants.find(kv.first);
				if (it == prev.solvedConstants.end())
					return true;
				if (std::abs(it->second - kv.second) > 1e-12)
					return true;
			}

			for (const auto& kv : next.rails)
			{
				auto it = prev.rails.find(kv.first);
				if (it == prev.rails.end())
					return true;
				if (std::abs(it->second - kv.second) > 1e-12)
					return true;
			}

			for (size_t i = 0; i < next.relations.size(); ++i)
			{
				if (prev.relations[i].targetNode != next.relations[i].targetNode)
					return true;
			}

			for (size_t i = 0; i < next.stateUpdates.size(); ++i)
			{
				if (prev.stateUpdates[i].targetNode != next.stateUpdates[i].targetNode)
					return true;
			}

			return false;
		}

		template <typename EnsureFn>
		static std::vector<Instr> compileExpr(const grml::ExprNode& node, EnsureFn&& ensureSlot)
		{
			std::vector<Instr> out;
			auto emit = [&](auto& self, const grml::ExprNode& n) -> void
				{
					for (const auto& ch : n.children)
					{
						self(self, ch);
					}
					Instr ins;
					ins.op = n.op;
					ins.imm = n.constantValue;
					ins.slot = (n.op == grml::OpType::NodeRead) ? ensureSlot(n.nodeName, 0.0) : -1;
					out.push_back(ins);
				};
			emit(emit, node);
			return out;
		}

		inline double evalCode(const std::vector<Instr>& code, const std::vector<double>& s) const noexcept
		{
			constexpr int kStackCap = 128;
			double stack[kStackCap];
			int sp = 0;
			const int numSlots = static_cast<int>(s.size());

			auto pop = [&]() noexcept -> double
				{
					return (sp > 0) ? stack[--sp] : 0.0;
				};
			auto push = [&](double v) noexcept
				{
					if (sp < kStackCap)
						stack[sp++] = v;
				};

			for (const auto& ins : code)
			{
				switch (ins.op)
				{
				case grml::OpType::Value:
					push(ins.imm);
					break;
				case grml::OpType::NodeRead:
					push((ins.slot >= 0 && ins.slot < numSlots)
						? s[static_cast<size_t>(ins.slot)]
						: 0.0);
					break;
				case grml::OpType::Neg:
					push(-pop());
					break;
				case grml::OpType::Add:
				{
					const double b = pop();
					const double a = pop();
					push(a + b);
					break;
				}
				case grml::OpType::Sub:
				{
					const double b = pop();
					const double a = pop();
					push(a - b);
					break;
				}
				case grml::OpType::Mul:
				{
					const double b = pop();
					const double a = pop();
					push(a * b);
					break;
				}
				case grml::OpType::Div:
				{
					const double b = pop();
					const double a = pop();
					push((std::abs(b) > 1e-12) ? (a / b) : 0.0);
					break;
				}
				case grml::OpType::Pow:
				{
					const double e = pop();
					const double base = pop();
					if (base < 0.0 && std::floor(e) != e)
						push(0.0);
					else
						push(std::pow(base, e));
					break;
				}
				case grml::OpType::Sin:
					push(std::sin(pop()));
					break;
				case grml::OpType::Cos:
					push(std::cos(pop()));
					break;
				case grml::OpType::Exp:
					push(std::exp(std::clamp(pop(), -50.0, 50.0)));
					break;
				case grml::OpType::Sqrt:
					push(std::sqrt(std::max(0.0, pop())));
					break;
				case grml::OpType::Tanh:
					push(std::tanh(pop()));
					break;
				case grml::OpType::Abs:
					push(std::abs(pop()));
					break;
				case grml::OpType::DbToLin:
					push(grml::dsp::dbToLinear(pop()));
					break;
				case grml::OpType::SoundSpeed:
					push(grml::dsp::soundSpeed(pop()));
					break;
				case grml::OpType::SoftClip:
					push(grml::dsp::softClip(pop()));
					break;
				case grml::OpType::RisingEdge:
				{
					const double prev = pop();
					const double cur = pop();
					push(grml::dsp::risingEdge(cur, prev));
					break;
				}
				case grml::OpType::Slew:
				{
					const double dt = pop();
					const double rate = pop();
					const double tgt = pop();
					const double cur = pop();
					push(grml::dsp::slewStep(cur, tgt, rate, dt));
					break;
				}
				case grml::OpType::GeomSize:
				{
					const double cP = pop();
					const double bP = pop();
					const double aP = pop();
					const double f0 = pop();
					const double kind = pop();
					push(grml::dsp::geomSize(kind, f0, aP, bP, cP));
					break;
				}
				case grml::OpType::GeomFreq:
				{
					const double p2 = pop();
					const double p1 = pop();
					const double modeIdx = pop();
					const double f0 = pop();
					const double kind = pop();
					push(grml::dsp::geomFreq(kind, f0, modeIdx, p1, p2));
					break;
				}
				case grml::OpType::GeomShape:
				{
					const double p1 = pop();
					const double xPos = pop();
					const double modeIdx = pop();
					const double kind = pop();
					push(grml::dsp::geomShape(kind, modeIdx, xPos, p1));
					break;
				}
				case grml::OpType::ModalStep:
				{
					const double dt = pop();
					const double mass = pop();
					const double decay = pop();
					const double freq = pop();
					const double force = pop();
					const double xPrev = pop();
					const double xCur = pop();
					push(grml::dsp::modalStep(xCur, xPrev, force, freq, decay, mass, dt));
					break;
				}
				case grml::OpType::HertzForce:
				{
					const double dt = pop();
					const double expP = pop();
					const double stiffK = pop();
					const double hMass = pop();
					const double compG = pop();
					const double surfPos = pop();
					const double hVel = pop();
					const double hPos = pop();
					push(grml::dsp::hertzForce(hPos, hVel, surfPos, compG, hMass, stiffK, expP, dt));
					break;
				}
				case grml::OpType::BowFriction:
				{
					const double sharp = pop();
					const double muPeak = pop();
					const double normF = pop();
					const double relVel = pop();
					const double bowSpd = pop();
					push(grml::dsp::bowFriction(bowSpd, relVel, normF, muPeak, sharp));
					break;
				}
				case grml::OpType::ModeActive:
				{
					const double count = pop();
					const double idx = pop();
					push(grml::dsp::modeActive(idx, count));
					break;
				}
				case grml::OpType::AxisScale:
				{
					const double sz = pop();
					const double sy = pop();
					const double sx = pop();
					const double axis = pop();
					push(grml::dsp::axisScale(axis, sx, sy, sz));
					break;
				}
				case grml::OpType::DeformRatio:
				{
					const double bend = pop();
					const double twist = pop();
					const double stretch = pop();
					const double axis = pop();
					const double modeIdx = pop();
					const double baseRatio = pop();
					push(grml::dsp::deformRatio(baseRatio, modeIdx, axis, stretch, twist, bend));
					break;
				}
				case grml::OpType::DeformCoord:
				{
					const double warp = pop();
					const double stretch = pop();
					const double axis = pop();
					const double secCoord = pop();
					const double coord = pop();
					push(grml::dsp::deformCoord(coord, secCoord, axis, stretch, warp));
					break;
				}
				case grml::OpType::RoomL:
				{
					const double tempC = pop();
					const double dist = pop();
					const double absCoeff = pop();
					const double rSize = pop();
					const double sig = pop();
					auto& unit = grml::roomUnitState();
					unit.stepStereo(sig, rSize, absCoeff, dist, tempC, sampleRate);
					push(unit.outL);
					break;
				}
				case grml::OpType::RoomR:
					push(grml::roomUnitState().outR);
					break;
				}
			}

			return (sp > 0) ? stack[0] : 0.0;
		}

		double sampleRate = 48000.0;
		int telemetryCounter = 0;
		bool hasActiveModel = false;
		int outLeftSlot = -1;
		int outRightSlot = -1;
		bool hasOutRight = false;

		std::array<double, kMidiParamCount> midiCacheValues{};
		std::array<bool, kMidiParamCount> midiCacheActive{};
		std::vector<MidiSlotBinding> midiSlotBindings;

		DynamicGraphModel activeModel;
		std::vector<double> slots;
		std::vector<double> targetSlots;
		std::unordered_map<std::string, int> slotIndexByName;
		std::vector<SmoothBinding> smoothBindings;
		std::vector<CompiledAssignment> compiledRelations;
		std::vector<CompiledAssignment> compiledStateUpdates;
		std::vector<int> outputSlots;
		std::vector<double> nextStateValues;

		std::mutex telemetryMutex;
		std::unordered_map<std::string, double> cachedRuntimeEnv;
	};
} // namespace grm