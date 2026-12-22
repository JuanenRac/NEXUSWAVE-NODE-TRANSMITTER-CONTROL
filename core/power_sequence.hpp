// NEXUSWAVE-NODE-TRANSMITTER-CONTROL - power sequence with inhibit, interlocks and an ordered shutdown.
// Copyright (C) 2026 JuanenRac (Electro Hobby 3D) <electrohobby3d@gmail.com>. GPL-3.0-or-later.
//
// Numbers only: the outputs are commanded flags for a simulation, nothing here drives a device. The physical
// protection remains the authority; this software only refuses to ask for power when something is not right.

#pragma once

#include <cstdint>

#include "interlock.hpp"
#include "sequence_config.hpp"

namespace nexuswave {

enum class SeqState { kOff, kStarting, kOn, kStopping, kFault };

// What the sequence commands. Start order: cooling, supply, drive. Stop order: drive, supply, cooling.
struct Outputs {
    bool cooling = false;
    bool supply = false;
    bool drive = false;
};

// Times are milliseconds from a free-running counter; differences are taken with unsigned arithmetic, so a counter
// that wraps around does not upset the sequence.
class PowerSequence {
public:
    explicit PowerSequence(const SequenceConfig& config) : config_(config) {}

    // While inhibited no start is accepted, and a running sequence is stopped in order.
    void set_inhibit(bool inhibited) { inhibit_ = inhibited; }
    bool inhibited() const { return inhibit_; }

    bool request_start(bool authorised, const Interlocks& interlocks, std::uint32_t now) {
        if (state_ != SeqState::kOff || inhibit_ || !authorised || !interlocks.ok()) {
            return false;
        }
        if (drive_was_on_ && now - t_drive_off_ < config_.restart_lockout_ms) {
            return false;
        }
        state_ = SeqState::kStarting;
        outputs_.cooling = true;
        t_cooling_on_ = now;
        return true;
    }

    // An operator stop: drive off first, then the supply, then the cooling, each after its configured delay.
    bool request_stop(std::uint32_t now) {
        if (state_ != SeqState::kStarting && state_ != SeqState::kOn) {
            return false;
        }
        begin_stop(now);
        return true;
    }

    // Only after the cooling has finished, with authority and good interlocks.
    bool reset_fault(bool authorised, const Interlocks& interlocks) {
        if (state_ != SeqState::kFault || !authorised || !interlocks.ok() || outputs_.cooling) {
            return false;
        }
        state_ = SeqState::kOff;
        return true;
    }

    void tick(std::uint32_t now, const Interlocks& interlocks) {
        switch (state_) {
            case SeqState::kOff:
                break;
            case SeqState::kStarting:
                if (!interlocks.ok()) {
                    trip(now);
                } else if (inhibit_) {
                    begin_stop(now);
                } else {
                    advance_start(now);
                }
                break;
            case SeqState::kOn:
                if (!interlocks.ok()) {
                    trip(now);
                } else if (inhibit_) {
                    begin_stop(now);
                }
                break;
            case SeqState::kStopping:
                advance_stop(now, interlocks);
                break;
            case SeqState::kFault:
                if (outputs_.cooling && now - t_fault_ >= config_.cooling_overrun_ms) {
                    outputs_.cooling = false;
                }
                break;
        }
    }

    SeqState state() const { return state_; }
    const Outputs& outputs() const { return outputs_; }

private:
    void advance_start(std::uint32_t now) {
        if (!outputs_.supply && now - t_cooling_on_ >= config_.cooling_lead_ms) {
            outputs_.supply = true;
            t_supply_on_ = now;
        }
        if (outputs_.supply && now - t_supply_on_ >= config_.supply_settle_ms) {
            outputs_.drive = true;
            state_ = SeqState::kOn;
        }
    }

    void drop_drive(std::uint32_t now) {
        if (outputs_.drive) {
            outputs_.drive = false;
            drive_was_on_ = true;
            t_drive_off_ = now;
        }
    }

    // An open interlock cuts the drive and the supply at once; only the cooling is left to run on.
    void trip(std::uint32_t now) {
        drop_drive(now);
        outputs_.supply = false;
        state_ = SeqState::kFault;
        t_fault_ = now;
    }

    void begin_stop(std::uint32_t now) {
        drop_drive(now);
        state_ = SeqState::kStopping;
        t_stop_ = now;
    }

    void advance_stop(std::uint32_t now, const Interlocks& interlocks) {
        if (outputs_.supply && (!interlocks.ok() || now - t_stop_ >= config_.supply_hold_ms)) {
            outputs_.supply = false;
        }
        if (outputs_.cooling && now - t_stop_ >= config_.cooling_overrun_ms) {
            outputs_.cooling = false;
        }
        if (!outputs_.cooling && !outputs_.supply && !outputs_.drive) {
            state_ = SeqState::kOff;
        }
    }

    SequenceConfig config_;
    SeqState state_ = SeqState::kOff;
    Outputs outputs_;
    bool inhibit_ = false;
    bool drive_was_on_ = false;
    std::uint32_t t_cooling_on_ = 0;
    std::uint32_t t_supply_on_ = 0;
    std::uint32_t t_drive_off_ = 0;
    std::uint32_t t_stop_ = 0;
    std::uint32_t t_fault_ = 0;
};

}  // namespace nexuswave
