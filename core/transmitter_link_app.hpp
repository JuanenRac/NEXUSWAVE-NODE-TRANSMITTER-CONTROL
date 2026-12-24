// NEXUSWAVE-NODE-TRANSMITTER-CONTROL - what this node says to the server and to its panel while the chip has no adapter.
// Copyright (C) 2026 JuanenRac (Electro Hobby 3D) <electrohobby3d@gmail.com>. GPL-3.0-or-later.
//
// No protocol of a transmitter is implemented (transmitter_adapter.hpp), so the node cannot switch one on or off and
// must not answer as if it had: both orders are refused. The readings exist only as a simulation, off at every start and
// switched on from the serial port (`sim normal`); they are marked as simulated wherever they go. Nothing here switches
// RF on.

#pragma once

#include <chrono>
#include <cstdio>
#include <functional>
#include <mutex>
#include <string>
#include <utility>
#include <vector>

#include "base/node_link.hpp"
#include "transmitter_readings.hpp"

namespace nexuswave {

class TransmitterLinkApp : public NodeWithout {
public:
    // limits_text: the content of config/readings.conf. seconds: a counter of seconds (the steady clock when empty).
    explicit TransmitterLinkApp(const std::string& limits_text = {}, std::function<std::uint64_t()> seconds = {})
        : NodeWithout("no_transmitter_adapter"), seconds_(std::move(seconds)) {
        limits_ok_ = parse_tx_limits(limits_text, limits_, limits_error_);
    }

    bool handle(const NodeOrder& order, std::vector<NodeAnswer>& answers) override {
        if (order.name != "transmitter.start" && order.name != "transmitter.stop") return false;
        answers = {{"nack", "no_transmitter_adapter"}};
        return true;
    }

    std::vector<std::string> health_messages() override {
        std::vector<std::string> out = NodeWithout::health_messages();
        if (scenario() != SimScenario::kOff) out.push_back("simulated_readings");
        return out;
    }

    // "sim", "sim off|normal|swr|hot|supply|tx_off" on the serial port. False when the line is not one of them.
    bool command(const std::string& line, std::string& answer) {
        if (line != "sim" && line.rfind("sim ", 0) != 0) return false;
        const std::string word = line.size() > 4 ? line.substr(4) : std::string();
        static const std::pair<const char*, SimScenario> kWords[] = {
            {"off", SimScenario::kOff},     {"normal", SimScenario::kNormal},    {"swr", SimScenario::kHighSwr},
            {"hot", SimScenario::kHot},     {"supply", SimScenario::kSupplyLow}, {"tx_off", SimScenario::kTransmitterOff}};
        for (const auto& item : kWords) {
            if (word != item.first) continue;
            if (item.second != SimScenario::kOff && !limits_ok_) {
                answer = "no simulation: " + limits_error_;
                return true;
            }
            const std::lock_guard<std::mutex> lock(mutex_);
            scenario_ = item.second;
            answer = item.second == SimScenario::kOff ? "simulated readings off" : "SIMULATED readings on: nothing is measured";
            return true;
        }
        answer = "sim off | normal | swr | hot | supply | tx_off (made-up readings, not kept after a restart)";
        return true;
    }

    bool panel_view(PanelView& out) override {
        const SimScenario now = scenario();
        if (now == SimScenario::kOff) return false;
        const TxSample sample = simulate_transmitter(now, second());
        out.simulated = true;
        for (std::size_t i = 0; i < kTxReadings; ++i) {
            out.readings.push_back({kTxReadingNames[i], text(sample[i]), state_of(now, i, sample[i])});
        }
        return true;
    }

    bool readings(NodeReadings& out) override {
        const SimScenario now = scenario();
        if (now == SimScenario::kOff) return false;
        const TxSample sample = simulate_transmitter(now, second());
        out = NodeReadings{"transmitter.status", {}, true};
        for (std::size_t i = 0; i < kTxReadings; ++i) out.metrics.emplace_back(kTxReadingNames[i], sample[i]);
        return true;
    }

    // One alarm for each reading; all of them inactive (cleared) while the simulation is off.
    std::vector<NodeAlarm> alarms() override {
        const SimScenario now = scenario();
        const TxSample sample = simulate_transmitter(now, second());
        std::vector<NodeAlarm> out;
        for (std::size_t i = 0; i < kTxReadings; ++i) {
            const std::string state = now == SimScenario::kOff ? std::string() : state_of(now, i, sample[i]);
            const bool active = state == "warn" || state == "alarm";
            out.push_back({std::string("sim_") + kTxReadingNames[i], state == "alarm" ? "critical" : "warning",
                           std::string("Simulated: ") + kTxReadingNames[i] + (active ? " " + text(sample[i]) : ""), active});
        }
        return out;
    }

private:
    SimScenario scenario() {
        const std::lock_guard<std::mutex> lock(mutex_);
        return scenario_;
    }

    std::uint64_t second() const {
        if (seconds_) return seconds_();
        return static_cast<std::uint64_t>(
            std::chrono::duration_cast<std::chrono::seconds>(std::chrono::steady_clock::now().time_since_epoch()).count());
    }

    // With the transmitter off there is no power or current to judge.
    std::string state_of(SimScenario now, std::size_t index, double value) const {
        const std::string name = kTxReadingNames[index];
        if (now == SimScenario::kTransmitterOff &&
            (name == "forward_power_w" || name == "swr" || name == "drain_current_a")) {
            return {};
        }
        return tx_state_name(tx_evaluate(value, limits_[index]));
    }

    static std::string text(double value) {
        if (std::isnan(value)) return "-";
        char out[32];
        std::snprintf(out, sizeof out, "%.1f", value);
        return out;
    }

    std::function<std::uint64_t()> seconds_;
    TxLimits limits_{};
    std::string limits_error_;
    bool limits_ok_ = false;
    std::mutex mutex_;
    SimScenario scenario_ = SimScenario::kOff;
};

}  // namespace nexuswave
