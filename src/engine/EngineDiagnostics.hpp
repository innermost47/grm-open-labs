// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (C) 2026 Anthony Charretier
#pragma once

#include <atomic>
#include <cstdint>
#include <exception>
#include <string>
#include <unordered_map>

namespace grm
{
    struct EngineDiagnostics
    {
        std::atomic<uint64_t> midiNoteOnCount{0};
        std::atomic<uint64_t> midiNoteOffCount{0};
        std::atomic<uint64_t> setInputMissCount{0};
        std::atomic<uint64_t> badBlockCount{0};
        std::atomic<uint64_t> caughtExceptionCount{0};
        std::atomic<uint64_t> renderCallCount{0};
        std::atomic<uint64_t> updateModelCallCount{0};
        std::atomic<int> lastNote{0};
        std::atomic<int> lastMidiMsgType{0};
        std::atomic<int> slotCount{0};
        std::atomic<int> missingMidiSlotsMask{0};
        std::atomic<int> lastErrorCode{0};
        std::atomic<double> lastGate{0.0};
        std::atomic<double> lastPitch{0.0};
        std::atomic<double> lastVelocity{0.0};
        std::atomic<double> lastSampleRate{48000.0};

        void recordNoteOn(int note, double pitch, double velocity) noexcept
        {
            midiNoteOnCount.fetch_add(1, std::memory_order_relaxed);
            lastMidiMsgType.store(1, std::memory_order_relaxed);
            lastNote.store(note, std::memory_order_relaxed);
            lastGate.store(1.0, std::memory_order_relaxed);
            lastPitch.store(pitch, std::memory_order_relaxed);
            lastVelocity.store(velocity, std::memory_order_relaxed);
        }

        void recordNoteOff(int note) noexcept
        {
            midiNoteOffCount.fetch_add(1, std::memory_order_relaxed);
            lastMidiMsgType.store(2, std::memory_order_relaxed);
            lastNote.store(note, std::memory_order_relaxed);
            lastGate.store(0.0, std::memory_order_relaxed);
        }

        void recordSetInputMiss() noexcept
        {
            setInputMissCount.fetch_add(1, std::memory_order_relaxed);
        }

        void recordBadBlock() noexcept
        {
            badBlockCount.fetch_add(1, std::memory_order_relaxed);
        }

        void recordException(int errorCode) noexcept
        {
            caughtExceptionCount.fetch_add(1, std::memory_order_relaxed);
            lastErrorCode.store(errorCode, std::memory_order_relaxed);
        }

        void exportToTelemetry(std::unordered_map<std::string, double> &dest) const
        {
            dest["diag_midi_note_on_count"] = static_cast<double>(midiNoteOnCount.load(std::memory_order_relaxed));
            dest["diag_midi_note_off_count"] = static_cast<double>(midiNoteOffCount.load(std::memory_order_relaxed));
            dest["diag_set_input_miss_count"] = static_cast<double>(setInputMissCount.load(std::memory_order_relaxed));
            dest["diag_bad_block_count"] = static_cast<double>(badBlockCount.load(std::memory_order_relaxed));
            dest["diag_caught_exception_count"] = static_cast<double>(caughtExceptionCount.load(std::memory_order_relaxed));
            dest["diag_render_call_count"] = static_cast<double>(renderCallCount.load(std::memory_order_relaxed));
            dest["diag_update_model_call_count"] = static_cast<double>(updateModelCallCount.load(std::memory_order_relaxed));
            dest["diag_last_note"] = static_cast<double>(lastNote.load(std::memory_order_relaxed));
            dest["diag_last_midi_msg_type"] = static_cast<double>(lastMidiMsgType.load(std::memory_order_relaxed));
            dest["diag_slot_count"] = static_cast<double>(slotCount.load(std::memory_order_relaxed));
            dest["diag_missing_midi_slots_mask"] = static_cast<double>(missingMidiSlotsMask.load(std::memory_order_relaxed));
            dest["diag_last_error_code"] = static_cast<double>(lastErrorCode.load(std::memory_order_relaxed));
            dest["diag_last_gate"] = lastGate.load(std::memory_order_relaxed);
            dest["diag_last_pitch"] = lastPitch.load(std::memory_order_relaxed);
            dest["diag_last_velocity"] = lastVelocity.load(std::memory_order_relaxed);
            dest["diag_sample_rate"] = lastSampleRate.load(std::memory_order_relaxed);
        }
    };
} // namespace grm