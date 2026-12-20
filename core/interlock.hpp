// NEXUSWAVE-NODE-TRANSMITTER-CONTROL - state machine that refuses unsafe orders.
// Copyright (C) 2026 JuanenRac (Electro Hobby 3D) <electrohobby3d@gmail.com>. GPL-3.0-or-later.

#pragma once

namespace nexuswave {

enum class TxState { kOff, kEnabled, kFault };

struct Interlocks {
    bool chain_closed = false;  // external physical interlock chain
    bool telemetry_fresh = false;
    bool alarm_active = false;
    bool ok() const { return chain_closed && telemetry_fresh && !alarm_active; }
};

// Software never replaces the physical protection: it only refuses to ask for power when something is not right.
class TransmitterControl {
public:
    bool request_enable(bool authorised, const Interlocks& interlocks) {
        if (state_ != TxState::kOff || !authorised || !interlocks.ok()) {
            return false;
        }
        state_ = TxState::kEnabled;
        return true;
    }

    void supervise(const Interlocks& interlocks) {
        if (state_ == TxState::kEnabled && !interlocks.ok()) {
            state_ = TxState::kFault;
        }
    }

    void disable() {
        if (state_ == TxState::kEnabled) {
            state_ = TxState::kOff;
        }
    }

    bool reset_fault(bool authorised, const Interlocks& interlocks) {
        if (state_ != TxState::kFault || !authorised || !interlocks.ok()) {
            return false;
        }
        state_ = TxState::kOff;
        return true;
    }

    TxState state() const { return state_; }

private:
    TxState state_ = TxState::kOff;
};

}  // namespace nexuswave
