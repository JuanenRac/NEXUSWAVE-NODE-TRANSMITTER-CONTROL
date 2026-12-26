// NEXUSWAVE-NODE-TRANSMITTER-CONTROL - what this node says to the server and to its panel while the chip has no adapter.
// Copyright (C) 2026 JuanenRac (Electro Hobby 3D) <electrohobby3d@gmail.com>. GPL-3.0-or-later.
//
// No protocol of a transmitter is implemented (transmitter_adapter.hpp), so the node cannot switch one on or off and
// must not answer as if it had: both orders are refused. The readings and the power setpoint exist only as a simulation,
// off at every start and switched on from the serial port (`sim normal`) or the web panel; everything it gives is marked
// as simulated. The node may also keep a power timetable of its own in reserve (off as delivered): the server rules
// while it is there, and only when it has been gone for a set time does the timetable move that setpoint, bound by the
// same rules as an order. Nothing here switches RF on.

#pragma once

#include <array>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <ctime>
#include <functional>
#include <mutex>
#include <string>
#include <utility>
#include <vector>

#include "base/node_link.hpp"
#include "transmitter_readings.hpp"

namespace nexuswave {

constexpr const char* kPowerOrder = "transmitter.power.set";
constexpr const char* kFrequencyOrder = "transmitter.frequency.set";
// A time of day before 2024 means that no time server has set the clock.
constexpr std::int64_t kClockSetAfter = 1704067200;
// The link is asked about once a second: quieter than this, it is taken as down.
constexpr std::uint64_t kLinkQuietSeconds = 5;

class TransmitterLinkApp : public NodeWithout {
public:
    // limits_text: the content of config/readings.conf. seconds: a counter of seconds (the steady clock when empty).
    // utc: seconds since 1970 for the timetable (the clock of the system when empty).
    explicit TransmitterLinkApp(const std::string& limits_text = {}, std::function<std::uint64_t()> seconds = {},
                                std::function<std::int64_t()> utc = {})
        : NodeWithout("no_transmitter_adapter"), seconds_(std::move(seconds)), utc_(std::move(utc)) {
        limits_ok_ = parse_tx_limits(limits_text, limits_, limits_error_);
    }

    void use_settings(const Settings& settings) override {
        const std::lock_guard<std::mutex> lock(mutex_);
        power_control_ = settings.power_control == "1";
        max_power_w_ = std::strtod(settings.max_power_w.c_str(), nullptr);
        schedule_ = settings.power_schedule == "1";
        slots_.clear();
        parse_power_slots(settings.power_slots, slots_);
        offset_min_ = 0;
        parse_utc_offset(settings.power_utc_offset_min, offset_min_);
        applied_ = -1;
        fallback_silent_ = settings.power_fallback == "silent";
        fallback_delay_s_ = std::strtoull(settings.power_fallback_delay_s.c_str(), nullptr, 10);
        link_seen_ = order_seen_ = second();  // at start the server has the whole delay to show up
    }

    // To be called about once a second by the platform, with or without a server: the timetable in reserve works then.
    void tick() {
        const std::lock_guard<std::mutex> lock(mutex_);
        step();
    }

    std::vector<std::string> capabilities() override {
        const std::lock_guard<std::mutex> lock(mutex_);
        return power_control_ ? std::vector<std::string>{kPowerOrder, kFrequencyOrder} : std::vector<std::string>{};
    }

    bool handle(const NodeOrder& order, std::vector<NodeAnswer>& answers) override {
        heard_order();  // an order only comes from the server
        if (order.name == "transmitter.start" || order.name == "transmitter.stop") {
            answers = {{"nack", "no_transmitter_adapter"}};
            return true;
        }
        if (order.name == kFrequencyOrder) {
            answers = frequency_answers(order.arguments);
            return true;
        }
        if (order.name != kPowerOrder) return false;
        double wanted = 0.0;
        if (!power_of(order.arguments, wanted)) {
            answers = {{"nack", "invalid_power"}};
            return true;
        }
        const std::lock_guard<std::mutex> lock(mutex_);
        step();
        if (const char* refusal = refusal_of(wanted)) {
            answers = {{"nack", refusal}};
            return true;
        }
        // The maximum of the node wins over whatever was asked.
        const bool limited = wanted > max_power_w_;
        setpoint_w_ = limited ? max_power_w_ : wanted;
        answers = {{"ack", ""}, {"done", limited ? "limited_to_node_maximum" : "simulated"}};
        return true;
    }

    std::vector<std::string> health_messages() override {
        std::vector<std::string> out = NodeWithout::health_messages();
        const std::lock_guard<std::mutex> lock(mutex_);
        if (scenario_ != SimScenario::kOff) out.push_back("simulated_readings");
        return out;
    }

    std::vector<std::string> sim_modes() override {
        std::vector<std::string> out;
        for (const auto& item : words()) out.push_back(item.first);
        return out;
    }

    std::string sim_mode() override {
        const std::lock_guard<std::mutex> lock(mutex_);
        for (const auto& item : words()) {
            if (item.second == scenario_) return item.first;
        }
        return "off";
    }

    // Choosing a mode, the same one too, is the reset of a latched fault of the simulation.
    bool set_sim(const std::string& mode) override {
        for (const auto& item : words()) {
            if (mode != item.first) continue;
            if (item.second != SimScenario::kOff && !limits_ok_) return false;
            const std::lock_guard<std::mutex> lock(mutex_);
            scenario_ = item.second;
            latched_.fill(false);
            applied_ = -1;  // the timetable takes over again
            return true;
        }
        return false;
    }

    // "sim", "sim off|normal|swr|hot|supply|tx_off|interlock|mute" on the serial port. False when the line is not one of
    // them.
    bool command(const std::string& line, std::string& answer) {
        if (line != "sim" && line.rfind("sim ", 0) != 0) return false;
        const std::string word = line.size() > 4 ? line.substr(4) : std::string();
        if (set_sim(word)) {
            answer = word == "off" ? "simulated readings off" : "SIMULATED readings on: nothing is measured";
        } else if (!limits_ok_ && !word.empty()) {
            answer = "no simulation: " + limits_error_;
        } else {
            answer = "sim off | normal | swr | hot | supply | tx_off | interlock | mute (made-up readings, not kept after a restart)";
        }
        return true;
    }

    bool panel_view(PanelView& out) override {
        const std::lock_guard<std::mutex> lock(mutex_);
        // With the timetable in reserve switched on, who rules is shown with or without the simulation.
        if (scenario_ == SimScenario::kOff) {
            if (!schedule_) return false;
            step();
            reserve_view(out);
            return true;
        }
        const Snapshot now = step();
        out.simulated = true;
        for (std::size_t i = 0; i < kTxReadings; ++i) {
            out.readings.push_back({kTxReadingNames[i], text(now.sample[i]), state_of(i, now)});
        }
        out.readings.push_back({"frequency_mhz", frequency_text(frequency_mhz_), ""});
        out.readings.push_back({"power_setpoint_w", text(now.target_w), ""});
        out.readings.push_back({"power_max_w", max_power_w_ > 0.0 ? text(max_power_w_) : "-", ""});
        reserve_view(out);
        const bool open = scenario_ == SimScenario::kInterlockOpen;
        const bool muted = scenario_ == SimScenario::kMuted;
        out.readings.push_back({"interlock", open ? "open" : "closed", open ? "alarm" : "ok"});
        out.readings.push_back({"muted", muted ? "yes" : "no", muted ? "warn" : "ok"});
        out.readings.push_back({"fault", faulted() ? "yes" : "no", faulted() ? "alarm" : "ok"});
        return true;
    }

    bool readings(NodeReadings& out) override {
        const std::lock_guard<std::mutex> lock(mutex_);
        if (scenario_ == SimScenario::kOff) return false;
        const Snapshot now = step();
        out = NodeReadings{"transmitter.status", {}, true};
        for (std::size_t i = 0; i < kTxReadings; ++i) out.metrics.emplace_back(kTxReadingNames[i], now.sample[i]);
        out.metrics.emplace_back("frequency_mhz", frequency_mhz_);
        out.metrics.emplace_back("power_setpoint_w", now.target_w);
        out.metrics.emplace_back("power_max_w", max_power_w_);
        out.metrics.emplace_back("interlock_open", scenario_ == SimScenario::kInterlockOpen ? 1.0 : 0.0);
        out.metrics.emplace_back("muted", scenario_ == SimScenario::kMuted ? 1.0 : 0.0);
        out.metrics.emplace_back("fault_active", faulted() ? 1.0 : 0.0);
        return true;
    }

    // One alarm for each reading; all of them inactive (cleared) while the simulation is off. A critical one is latched: it
    // stays until a simulation mode is chosen again, so that a lower power does not clear the fault by itself.
    // NodeLink asks for them on each connection and once a second while connected: that is how the node knows the link.
    std::vector<NodeAlarm> alarms() override {
        const std::lock_guard<std::mutex> lock(mutex_);
        link_seen_ = second();
        const Snapshot now = step();
        std::vector<NodeAlarm> out;
        for (std::size_t i = 0; i < kTxReadings; ++i) {
            const std::string state = scenario_ == SimScenario::kOff ? std::string() : state_of(i, now);
            const bool active = latched_[i] || state == "warn" || state == "alarm";
            out.push_back({std::string("sim_") + kTxReadingNames[i], latched_[i] || state == "alarm" ? "critical" : "warning",
                           std::string("Simulated: ") + kTxReadingNames[i] + (active ? " " + text(now.sample[i]) : ""), active});
        }
        return out;
    }

private:
    struct Snapshot {
        TxSample sample;
        double target_w = 0.0;
    };

    static const std::array<std::pair<const char*, SimScenario>, 8>& words() {
        static const std::array<std::pair<const char*, SimScenario>, 8> kWords = {{{"off", SimScenario::kOff},
                                                                                   {"normal", SimScenario::kNormal},
                                                                                   {"swr", SimScenario::kHighSwr},
                                                                                   {"hot", SimScenario::kHot},
                                                                                   {"supply", SimScenario::kSupplyLow},
                                                                                   {"tx_off", SimScenario::kTransmitterOff},
                                                                                   {"interlock", SimScenario::kInterlockOpen},
                                                                                   {"mute", SimScenario::kMuted}}};
        return kWords;
    }

    static bool power_of(const Json* arguments, double& out) {
        if (arguments == nullptr || arguments->members.size() != 1) return false;
        const Json* value = arguments->member("power_w");
        if (value == nullptr || value->type != Json::Type::kNumber) return false;
        out = std::strtod(value->text.c_str(), nullptr);
        return out >= 0.0 && out <= 100000.0;
    }

    // Two decimals: the other figures of the panel have one.
    static std::string frequency_text(double mhz) {
        char out[16];
        std::snprintf(out, sizeof(out), "%.2f", mhz);
        return out;
    }

    // The frequency of the simulated transmitter, kept until the node restarts. It never switches RF on.
    std::vector<NodeAnswer> frequency_answers(const Json* arguments) {
        const Json* value = arguments != nullptr && arguments->members.size() == 1 ? arguments->member("frequency_mhz") : nullptr;
        const double mhz = value != nullptr && value->type == Json::Type::kNumber ? std::strtod(value->text.c_str(), nullptr) : 0.0;
        if (!(mhz >= 87.5 && mhz <= 108.0)) return {{"nack", "invalid_frequency"}};
        const std::lock_guard<std::mutex> lock(mutex_);
        step();
        if (!power_control_) return {{"nack", "power_control_off"}};
        if (scenario_ == SimScenario::kOff) return {{"nack", "no_transmitter_adapter"}};
        if (faulted()) return {{"nack", "fault"}};
        frequency_mhz_ = mhz;
        return {{"ack", ""}, {"done", "simulated"}};
    }

    // The setpoint in use: what was ordered, or the nominal figure of the simulation; never over the maximum of the node.
    double target() const {
        const double wanted = setpoint_w_ >= 0.0 ? setpoint_w_ : kSimNominalPowerW;
        return max_power_w_ > 0.0 && wanted > max_power_w_ ? max_power_w_ : wanted;
    }

    bool faulted() const {
        for (const bool one : latched_) {
            if (one) return true;
        }
        return false;
    }

    // Why a power order is not taken, or nullptr. With the interlock open no power is taken at all, only 0 W, whatever the
    // server orders. Fault and mute come before the order too, and a lower power is taken with them.
    const char* refusal_of(double wanted) const {
        if (!power_control_) return "power_control_off";
        if (max_power_w_ <= 0.0) return "no_node_maximum";
        if (scenario_ == SimScenario::kOff) return "no_transmitter_adapter";
        if (wanted > 0.0 && scenario_ == SimScenario::kInterlockOpen) return "interlock_open";
        if (wanted <= target()) return nullptr;
        if (faulted()) return "fault";
        if (scenario_ == SimScenario::kMuted) return "muted";
        return nullptr;
    }

    // The step of the timetable for this moment: key tells one start of a step from the next, watts is within the maximum
    // of the node. False without a timetable or without the time of day. Before the first step of a day the last one of
    // the day before is still valid. Summer time is not applied by itself.
    bool scheduled(std::int64_t& key, double& watts) const {
        const std::int64_t utc = utc_ ? utc_() : static_cast<std::int64_t>(std::time(nullptr));
        if (slots_.empty() || utc <= kClockSetAfter) return false;
        const std::int64_t local_min = utc / 60 + offset_min_;
        std::int64_t day = local_min / 1440;
        const int minute = static_cast<int>(local_min % 1440);
        const PowerSlot* current = nullptr;
        for (const PowerSlot& slot : slots_) {
            if (slot.minute <= minute) current = &slot;
        }
        if (current == nullptr) {
            current = &slots_.back();
            --day;
        }
        key = day * 1440 + current->minute;
        watts = static_cast<double>(current->watts);
        if (max_power_w_ > 0.0 && watts > max_power_w_) watts = max_power_w_;
        return true;
    }

    void heard_order() {
        const std::lock_guard<std::mutex> lock(mutex_);
        link_seen_ = order_seen_ = second();
    }

    // Seconds since the server was last there, by the criterion of the settings.
    std::uint64_t server_quiet_s() const {
        const std::uint64_t now = second();
        const std::uint64_t seen = fallback_silent_ ? order_seen_ : link_seen_;
        return now > seen ? now - seen : 0;
    }

    bool node_rules() const { return schedule_ && server_quiet_s() >= fallback_delay_s_; }

    // Who decides the power now, and what the timetable in reserve is doing. The caller holds the lock.
    void reserve_view(PanelView& out) const {
        if (!schedule_) return;
        const bool own = node_rules();
        const char* who = own ? "node" : !fallback_silent_ && server_quiet_s() > kLinkQuietSeconds ? "server_waiting" : "server";
        out.readings.push_back({"power_authority", who, std::string(who) == "server" ? "ok" : "warn"});
        std::int64_t key = 0;
        double watts = 0.0;
        const bool known = scheduled(key, watts);
        const char* word = !own                                                       ? "standby"
                           : !power_control_ || max_power_w_ <= 0.0 || slots_.empty() ? "waiting"
                           : !known                                                   ? "no_time"
                           : applied_ != key                                          ? "waiting"
                                                                                      : "following";
        const bool fine = std::string(word) == "following" || std::string(word) == "standby";
        out.readings.push_back({"power_schedule", word, fine ? "ok" : "warn"});
        out.readings.push_back({"scheduled_power_w", known ? text(watts) : "-", ""});
    }

    // Takes a step of the timetable once, when it begins. A step the node may not take (a fault, the interlock, mute) is
    // tried again until it can. While the server rules, the timetable does nothing and forgets what it took, so that the
    // step of that moment is taken as soon as the node is on its own again.
    void follow() {
        if (!node_rules()) {
            applied_ = -1;
            return;
        }
        std::int64_t key = 0;
        double watts = 0.0;
        if (!schedule_ || !scheduled(key, watts) || key == applied_ || refusal_of(watts) != nullptr) return;
        setpoint_w_ = watts;
        applied_ = key;
    }

    // The values of this second, and the critical ones latched. The caller holds the lock.
    Snapshot step() {
        follow();
        Snapshot now;
        now.target_w = target();
        now.sample = simulate_transmitter(scenario_, second(), now.target_w);
        if (scenario_ != SimScenario::kOff) {
            for (std::size_t i = 0; i < kTxReadings; ++i) {
                if (state_of(i, now) == "alarm") latched_[i] = true;
            }
        }
        return now;
    }

    std::uint64_t second() const {
        if (seconds_) return seconds_();
        return static_cast<std::uint64_t>(
            std::chrono::duration_cast<std::chrono::seconds>(std::chrono::steady_clock::now().time_since_epoch()).count());
    }

    // With the transmitter off there is no power or current to judge.
    std::string state_of(std::size_t index, const Snapshot& now) const {
        const std::string name = kTxReadingNames[index];
        const bool silent = scenario_ == SimScenario::kTransmitterOff || scenario_ == SimScenario::kInterlockOpen ||
                            scenario_ == SimScenario::kMuted;
        if (silent && (name == "forward_power_w" || name == "swr" || name == "drain_current_a")) return {};
        return tx_state_name(tx_evaluate(now.sample[index], tx_scaled_band(index, limits_[index], now.target_w)));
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
    std::array<bool, kTxReadings> latched_{};
    bool power_control_ = false;
    double max_power_w_ = 0.0;
    std::function<std::int64_t()> utc_;
    bool schedule_ = false;
    std::vector<PowerSlot> slots_;
    int offset_min_ = 0;
    std::int64_t applied_ = -1;  // the step of the timetable already taken
    bool fallback_silent_ = false;
    std::uint64_t fallback_delay_s_ = 300;
    std::uint64_t link_seen_ = 0;   // second() when the link with the broker was last seen up
    std::uint64_t order_seen_ = 0;  // second() of the last order of the server
    double setpoint_w_ = -1.0;  // none ordered
    double frequency_mhz_ = kSimFrequencyMhz;
};

}  // namespace nexuswave
