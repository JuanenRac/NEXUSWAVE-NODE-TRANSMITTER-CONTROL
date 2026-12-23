// NEXUSWAVE-NODE-TRANSMITTER-CONTROL - state model and safe orders for a third-party transmitter.
// Copyright (C) 2026 JuanenRac (Electro Hobby 3D) <electrohobby3d@gmail.com>. GPL-3.0-or-later.
//
// A start order leaves this file in one place only, confirm_start(). Nothing is remembered that could switch a
// transmitter on again after a fault, a lost link or a restart of the node. Physical protections stay the authority.

#pragma once

#include <cstdint>

#include "interlock.hpp"
#include "transmitter_adapter.hpp"
#include "transmitter_settings.hpp"

namespace nexuswave {

enum class SupState { kUnknown, kOff, kStarting, kOn, kStopping, kFault };

enum class FaultReason {
    kNone,
    kStartNotConfirmed,
    kStopNotConfirmed,
    kReportedFault,
    kInterlockOpen,
    kLinkLost,
    kOrderNotSent
};

enum class Refusal {
    kNone,
    kRemoteStartOff,
    kNotAuthorised,
    kInterlocks,
    kNotOff,
    kLocalMode,
    kNoConfirmationPending,
    kWrongCode,
    kExpired,
    kNotSent,
    kNoFault
};

struct StartRequest {
    Refusal refusal = Refusal::kNone;
    std::uint32_t code = 0;  // to be given back to confirm_start(); it prevents mistakes, it is not a credential
};

// Times are milliseconds from a free-running counter; differences use unsigned arithmetic, so wrap-around is harmless.
class TransmitterSupervisor {
public:
    TransmitterSupervisor(TransmitterAdapter& adapter, const TransmitterSettings& settings)
        : adapter_(adapter), settings_(settings) {}

    // First step of a start: nothing is sent.
    StartRequest request_start(bool authorised, const Interlocks& interlocks, std::uint32_t now) {
        const Reading reading = observe(now);
        const Refusal refusal = may_start(authorised, interlocks, reading);
        if (refusal != Refusal::kNone) {
            pending_ = false;
            return StartRequest{refusal, 0};
        }
        if (++code_ == 0) {
            ++code_;
        }
        pending_ = true;
        t_request_ = now;
        return StartRequest{Refusal::kNone, code_};
    }

    // Second step: everything is checked again and the order is sent once. Any answer uses the request up.
    Refusal confirm_start(std::uint32_t code, bool authorised, const Interlocks& interlocks, std::uint32_t now) {
        const Reading reading = observe(now);
        if (!pending_) {
            return Refusal::kNoConfirmationPending;
        }
        pending_ = false;
        if (now - t_request_ >= settings_.confirm_timeout_ms) {
            return Refusal::kExpired;
        }
        if (code != code_) {
            return Refusal::kWrongCode;
        }
        const Refusal refusal = may_start(authorised, interlocks, reading);
        if (refusal != Refusal::kNone) {
            return refusal;
        }
        state_ = SupState::kStarting;
        t_order_ = now;
        if (!adapter_.send(Command::kStart)) {
            // It may have arrived all the same: ask for a stop and latch.
            trip(FaultReason::kOrderNotSent);
            return Refusal::kNotSent;
        }
        return Refusal::kNone;
    }

    // Always taken and always sent, without confirmation, whatever the state.
    Refusal stop(std::uint32_t now) {
        observe(now);
        pending_ = false;
        if (state_ == SupState::kUnknown || state_ == SupState::kStarting || state_ == SupState::kOn) {
            state_ = SupState::kStopping;
            t_order_ = now;
        }
        return adapter_.send(Command::kStop) ? Refusal::kNone : Refusal::kNotSent;
    }

    // Leaves the fault only with authority, good interlocks and a transmitter that says it is off.
    Refusal reset_fault(bool authorised, const Interlocks& interlocks, std::uint32_t now) {
        const Reading reading = observe(now);
        if (state_ != SupState::kFault) {
            return Refusal::kNoFault;
        }
        if (!authorised) {
            return Refusal::kNotAuthorised;
        }
        if (!interlocks.ok()) {
            return Refusal::kInterlocks;
        }
        if (reading.report != Report::kOff) {
            return Refusal::kNotOff;
        }
        state_ = SupState::kOff;
        fault_ = FaultReason::kNone;
        return Refusal::kNone;
    }

    // To be called regularly. It reads the transmitter and sends nothing but stops.
    void tick(std::uint32_t now, const Interlocks& interlocks) {
        const Reading reading = observe(now);
        const Report report = reading.report;
        const bool lost = !seen_ || now - t_seen_ >= settings_.link_timeout_ms;
        if (pending_ && (state_ != SupState::kOff || report != Report::kOff || !interlocks.ok())) {
            pending_ = false;
        }
        switch (state_) {
            case SupState::kUnknown:
                if (report == Report::kOff) {
                    state_ = SupState::kOff;
                } else if (report == Report::kOn) {
                    state_ = SupState::kOn;
                } else if (report == Report::kFault) {
                    trip(FaultReason::kReportedFault);
                }
                break;
            case SupState::kOff:
                if (report == Report::kFault) {
                    trip(FaultReason::kReportedFault);
                } else if (report == Report::kOn) {
                    state_ = SupState::kOn;  // switched on by other means: shown, and supervised from now on
                } else if (lost) {
                    state_ = SupState::kUnknown;
                }
                break;
            case SupState::kStarting:
                if (report == Report::kFault) {
                    trip(FaultReason::kReportedFault);
                } else if (!interlocks.ok()) {
                    trip(FaultReason::kInterlockOpen);
                } else if (lost) {
                    trip(FaultReason::kLinkLost);
                } else if (report == Report::kOn) {
                    state_ = SupState::kOn;
                } else if (now - t_order_ >= settings_.start_timeout_ms) {
                    trip(FaultReason::kStartNotConfirmed);
                }
                break;
            case SupState::kOn:
                if (report == Report::kFault) {
                    trip(FaultReason::kReportedFault);
                } else if (!interlocks.ok()) {
                    trip(FaultReason::kInterlockOpen);
                } else if (lost) {
                    trip(FaultReason::kLinkLost);
                } else if (report == Report::kOff) {
                    state_ = SupState::kOff;  // went off by itself: it stays off
                }
                break;
            case SupState::kStopping:
                if (report == Report::kOff) {
                    state_ = SupState::kOff;
                } else if (report == Report::kFault) {
                    trip(FaultReason::kReportedFault);
                } else if (now - t_order_ >= settings_.stop_timeout_ms) {
                    trip(FaultReason::kStopNotConfirmed);
                } else {
                    adapter_.send(Command::kStop);
                }
                break;
            case SupState::kFault:
                if (report == Report::kOn) {
                    adapter_.send(Command::kStop);
                }
                break;
        }
    }

    SupState state() const { return state_; }
    FaultReason fault() const { return fault_; }
    bool confirmation_pending() const { return pending_; }

private:
    Reading observe(std::uint32_t now) {
        const Reading reading = adapter_.read();
        if (reading.report != Report::kUnknown) {
            seen_ = true;
            t_seen_ = now;
        }
        return reading;
    }

    Refusal may_start(bool authorised, const Interlocks& interlocks, const Reading& reading) const {
        if (!settings_.remote_start) {
            return Refusal::kRemoteStartOff;
        }
        if (!authorised) {
            return Refusal::kNotAuthorised;
        }
        if (!interlocks.ok()) {
            return Refusal::kInterlocks;
        }
        if (state_ != SupState::kOff || reading.report != Report::kOff) {
            return Refusal::kNotOff;
        }
        if (!reading.remote_allowed) {
            return Refusal::kLocalMode;
        }
        return Refusal::kNone;
    }

    void trip(FaultReason reason) {
        state_ = SupState::kFault;
        fault_ = reason;
        pending_ = false;
        adapter_.send(Command::kStop);
    }

    TransmitterAdapter& adapter_;
    TransmitterSettings settings_;
    SupState state_ = SupState::kUnknown;
    FaultReason fault_ = FaultReason::kNone;
    bool pending_ = false;
    bool seen_ = false;
    std::uint32_t code_ = 0;
    std::uint32_t t_request_ = 0;
    std::uint32_t t_order_ = 0;
    std::uint32_t t_seen_ = 0;
};

}  // namespace nexuswave
