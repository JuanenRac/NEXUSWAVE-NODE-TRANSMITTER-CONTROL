// NEXUSWAVE-NODE-TRANSMITTER-CONTROL - orders from the server: ACK or NACK at once, then done or failed.
// Copyright (C) 2026 JuanenRac (Electro Hobby 3D) <electrohobby3d@gmail.com>. GPL-3.0-or-later.
//
// Host logic only: it commands the simulated power sequence. Receiving from a broker is not part of it.

#pragma once

#include <array>
#include <cstdint>
#include <optional>
#include <string>

#include "power_sequence.hpp"

namespace nexuswave {

// The order of a node.command message. `expires_ms` is in milliseconds since the Unix epoch.
struct Order {
    std::string request_id;
    std::string name;
    std::uint64_t expires_ms = 0;
};

enum class Result { kAck, kNack, kDone, kFailed };

inline const char* result_name(Result result) {
    switch (result) {
        case Result::kAck:
            return "ack";
        case Result::kNack:
            return "nack";
        case Result::kDone:
            return "done";
        case Result::kFailed:
            return "failed";
    }
    return "failed";
}

struct Answer {
    std::string request_id;
    Result result = Result::kNack;
    std::string reason;  // empty: none
};

// Answers orders and carries them out on the power sequence. Switching RF on needs both the order and the local
// permission for remote control, which is off unless it is set; stopping is always taken.
class CommandHandler {
public:
    CommandHandler(PowerSequence& sequence, bool remote_control) : sequence_(sequence), remote_control_(remote_control) {}

    // `now_epoch_ms` judges the expiry, `ticks` drives the sequence. A repeated request is answered as before and is
    // not carried out again.
    Answer handle(const Order& order, std::uint64_t now_epoch_ms, std::uint32_t ticks, const Interlocks& interlocks) {
        if (order.request_id.empty()) {
            return Answer{order.request_id, Result::kNack, "no_request_id"};
        }
        for (const Answer& earlier : recent_) {
            if (earlier.request_id == order.request_id) {
                return earlier;
            }
        }
        const Answer answer = decide(order, now_epoch_ms, ticks, interlocks);
        recent_[next_] = answer;
        next_ = (next_ + 1) % recent_.size();
        return answer;
    }

    // The end of an order that was acknowledged, once, when the sequence gets there.
    std::optional<Answer> progress() {
        if (pending_.empty()) {
            return std::nullopt;
        }
        const SeqState state = sequence_.state();
        const bool starting = pending_name_ == "transmitter.start";
        std::optional<Answer> answer;
        if (state == (starting ? SeqState::kOn : SeqState::kOff)) {
            answer = Answer{pending_, Result::kDone, ""};
        } else if (state == SeqState::kFault) {
            answer = Answer{pending_, Result::kFailed, "fault"};
        } else if (starting && (state == SeqState::kStopping || state == SeqState::kOff)) {
            answer = Answer{pending_, Result::kFailed, "stopped"};
        }
        if (answer) {
            pending_.clear();
        }
        return answer;
    }

private:
    Answer decide(const Order& order, std::uint64_t now_epoch_ms, std::uint32_t ticks, const Interlocks& interlocks) {
        const std::string& id = order.request_id;
        if (now_epoch_ms >= order.expires_ms) {
            return Answer{id, Result::kNack, "expired"};
        }
        if (order.name == "identify") {
            return Answer{id, Result::kDone, ""};
        }
        if (order.name == "restart") {
            // Restarting with the transmitter on would drop it without its ordered shutdown.
            return sequence_.state() == SeqState::kOff ? Answer{id, Result::kAck, ""}
                                                       : Answer{id, Result::kNack, "transmitter_not_off"};
        }
        if (order.name == "transmitter.start") {
            if (!remote_control_) {
                return Answer{id, Result::kNack, "remote_control_off"};
            }
            if (!sequence_.request_start(true, interlocks, ticks)) {
                return Answer{id, Result::kNack, "refused"};
            }
            return started(order);
        }
        if (order.name == "transmitter.stop") {
            if (sequence_.state() == SeqState::kOff) {
                return Answer{id, Result::kDone, "already_off"};
            }
            if (!sequence_.request_stop(ticks)) {
                return Answer{id, Result::kNack, "refused"};
            }
            return started(order);
        }
        return Answer{id, Result::kNack, "unknown_order"};
    }

    Answer started(const Order& order) {
        pending_ = order.request_id;
        pending_name_ = order.name;
        return Answer{order.request_id, Result::kAck, ""};
    }

    PowerSequence& sequence_;
    bool remote_control_;
    std::array<Answer, 16> recent_{};
    std::size_t next_ = 0;
    std::string pending_;
    std::string pending_name_;
};

// The node.command.result message. Node ids, request ids of the server and the reasons above hold nothing to escape;
// a request id that does is refused with an empty string.
inline std::string result_message(const std::string& node_id, const Answer& answer, std::uint64_t timestamp_ms) {
    for (const char c : answer.request_id + node_id + answer.reason) {
        if (c == '"' || c == '\\' || static_cast<unsigned char>(c) < 0x20) {
            return "";
        }
    }
    const std::string reason = answer.reason.empty() ? "" : ",\"reason\":\"" + answer.reason + "\"";
    return "{\"schema_version\":\"0.0.1\",\"msg_type\":\"node.command.result\",\"msg_id\":\"" + answer.request_id + "-" +
           result_name(answer.result) + "\",\"timestamp_ms\":" + std::to_string(timestamp_ms) + ",\"source\":\"" +
           node_id + "\",\"correlation_id\":\"" + answer.request_id + "\",\"result\":\"" + result_name(answer.result) +
           "\",\"payload\":{\"request_id\":\"" + answer.request_id + "\"" + reason + "}}";
}

}  // namespace nexuswave
