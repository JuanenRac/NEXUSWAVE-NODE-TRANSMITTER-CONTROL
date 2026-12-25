// NEXUSWAVE-NODE-TRANSMITTER-CONTROL - host test: the chip refuses the orders of a transmitter it cannot reach.
// Copyright (C) 2026 JuanenRac (Electro Hobby 3D) <electrohobby3d@gmail.com>. GPL-3.0-or-later.

#include <cstdio>
#include <string>
#include <vector>

#include "../core/transmitter_link_app.hpp"

using namespace nexuswave;

struct Recorder : LinkClient {
    std::vector<std::string> sent;
    bool publish(const std::string&, const std::string& payload, int, bool) override {
        sent.push_back(payload);
        return true;
    }
};

static const char* const kLimits =
    "forward_power_w.alarm_low=200\nforward_power_w.warn_low=270\nforward_power_w.warn_high=330\nforward_power_w.alarm_high=360\n"
    "reflected_power_w.alarm_low=0\nreflected_power_w.warn_low=0\nreflected_power_w.warn_high=15\nreflected_power_w.alarm_high=30\n"
    "swr.alarm_low=1\nswr.warn_low=1\nswr.warn_high=1.5\nswr.alarm_high=2\n"
    "pa_temperature_c.alarm_low=-20\npa_temperature_c.warn_low=0\npa_temperature_c.warn_high=70\npa_temperature_c.alarm_high=80\n"
    "exhaust_temperature_c.alarm_low=-20\nexhaust_temperature_c.warn_low=0\nexhaust_temperature_c.warn_high=50\n"
    "exhaust_temperature_c.alarm_high=60\n"
    "supply_voltage_v.alarm_low=44\nsupply_voltage_v.warn_low=46\nsupply_voltage_v.warn_high=50\nsupply_voltage_v.alarm_high=52\n"
    "drain_current_a.alarm_low=0\ndrain_current_a.warn_low=0\ndrain_current_a.warn_high=11\ndrain_current_a.alarm_high=13\n"
    "consumption_w.alarm_low=0\nconsumption_w.warn_low=0\nconsumption_w.warn_high=580\nconsumption_w.alarm_high=650\n";

static std::vector<std::string> ask(TransmitterLinkApp& app, const std::string& arguments) {
    Json parsed;
    NodeOrder order{"r", kPowerOrder, 2000, parse_json(arguments, parsed) ? &parsed : nullptr};
    std::vector<NodeAnswer> answers;
    std::vector<std::string> out;
    if (app.handle(order, answers)) {
        for (const NodeAnswer& answer : answers) out.push_back(answer.result + ":" + answer.reason);
    }
    return out;
}

static double metric(TransmitterLinkApp& app, const std::string& name) {
    NodeReadings found;
    if (!app.readings(found) || !found.simulated) return -1.0;
    for (const auto& item : found.metrics) {
        if (item.first == name) return item.second;
    }
    return -1.0;
}

// The setpoint: off from the factory, never over the maximum of the node, and held back by a fault, the interlock or mute.
static int power_orders() {
    int failures = 0;
    const auto expect = [&failures](bool condition, int line) {
        if (!condition) {
            std::printf("FAIL line %d\n", line);
            ++failures;
        }
    };
    using Answers = std::vector<std::string>;
    TransmitterLinkApp app(kLimits, [] { return std::uint64_t{3}; });
    expect(ask(app, "{\"power_w\":100}") == Answers{"nack:power_control_off"}, __LINE__);
    expect(app.capabilities().empty() && app.sim_mode() == "off", __LINE__);
    Settings settings;
    settings.set("power_control", "1");
    app.use_settings(settings);
    expect(ask(app, "{\"power_w\":100}") == Answers{"nack:no_node_maximum"}, __LINE__);
    settings.set("max_power_w", "250");
    app.use_settings(settings);
    expect(app.capabilities() == Answers{kPowerOrder}, __LINE__);
    expect(ask(app, "{\"power_w\":100}") == Answers{"nack:no_transmitter_adapter"}, __LINE__);
    expect(app.set_sim("normal"), __LINE__);
    expect(metric(app, "power_setpoint_w") == 250.0 && metric(app, "power_max_w") == 250.0, __LINE__);
    expect(metric(app, "frequency_mhz") == kSimFrequencyMhz, __LINE__);
    expect(ask(app, "{\"power_w\":100}") == (Answers{"ack:", "done:simulated"}), __LINE__);
    expect(metric(app, "forward_power_w") == 100.0 && metric(app, "fault_active") == 0.0, __LINE__);
    expect(ask(app, "{\"power_w\":5000}") == (Answers{"ack:", "done:limited_to_node_maximum"}), __LINE__);
    expect(metric(app, "forward_power_w") == 250.0, __LINE__);
    expect(ask(app, "{\"power_w\":-1}") == Answers{"nack:invalid_power"}, __LINE__);
    expect(ask(app, "{\"power_w\":\"5\"}") == Answers{"nack:invalid_power"}, __LINE__);
    expect(ask(app, "{}") == Answers{"nack:invalid_power"}, __LINE__);
    expect(app.set_sim("mute"), __LINE__);
    expect(metric(app, "muted") == 1.0 && metric(app, "forward_power_w") == 0.0, __LINE__);
    expect(ask(app, "{\"power_w\":50}") == (Answers{"ack:", "done:simulated"}), __LINE__);
    expect(ask(app, "{\"power_w\":200}") == Answers{"nack:muted"}, __LINE__);
    expect(app.set_sim("interlock"), __LINE__);
    expect(metric(app, "interlock_open") == 1.0 && ask(app, "{\"power_w\":200}") == Answers{"nack:interlock_open"}, __LINE__);
    // Open interlock: a lower power and the one already set are refused too; only 0 W is taken.
    expect(ask(app, "{\"power_w\":50}") == Answers{"nack:interlock_open"}, __LINE__);
    expect(ask(app, "{\"power_w\":1}") == Answers{"nack:interlock_open"}, __LINE__);
    expect(metric(app, "forward_power_w") == 0.0, __LINE__);
    expect(ask(app, "{\"power_w\":0}") != Answers{"nack:interlock_open"}, __LINE__);
    expect(app.set_sim("normal") && ask(app, "{\"power_w\":50}") == (Answers{"ack:", "done:simulated"}), __LINE__);
    expect(app.set_sim("swr"), __LINE__);
    expect(metric(app, "fault_active") == 1.0 && ask(app, "{\"power_w\":200}") == Answers{"nack:fault"}, __LINE__);
    // Latched: taking the power away does not clear it, choosing a mode again does.
    expect(ask(app, "{\"power_w\":0}") == (Answers{"ack:", "done:simulated"}), __LINE__);
    expect(metric(app, "fault_active") == 1.0, __LINE__);
    expect(app.set_sim("normal") && metric(app, "fault_active") == 0.0, __LINE__);
    expect(!app.set_sim("on") && app.sim_modes().front() == "off", __LINE__);
    return failures;
}

static std::string shown(TransmitterLinkApp& app, const std::string& name) {
    PanelView view;
    app.panel_view(view);
    for (const PanelReading& reading : view.readings) {
        if (reading.name == name) return reading.value;
    }
    return "?";
}

// The own timetable of the node: off as delivered, bound by the maximum and by the same rules as an order.
static int power_timetable() {
    int failures = 0;
    const auto expect = [&failures](bool condition, int line) {
        if (!condition) {
            std::printf("FAIL line %d\n", line);
            ++failures;
        }
    };
    const std::int64_t midnight = 1767225600;  // 00:00 UTC of one day
    std::int64_t now = 0;                      // not set yet
    TransmitterLinkApp app(kLimits, [] { return std::uint64_t{3}; }, [&now] { return now; });
    Settings settings;
    settings.set("power_control", "1");
    settings.set("max_power_w", "300");
    settings.set("power_slots", "07:00=280,23:00=100");
    app.use_settings(settings);
    app.set_sim("normal");
    now = midnight + 8 * 3600;
    expect(metric(app, "power_setpoint_w") == 300.0 && shown(app, "power_schedule") == "?", __LINE__);  // switched off
    settings.set("power_schedule", "1");
    app.use_settings(settings);
    now = 100;
    expect(metric(app, "power_setpoint_w") == 300.0 && shown(app, "power_schedule") == "no_time", __LINE__);
    now = midnight + 8 * 3600;
    expect(metric(app, "power_setpoint_w") == 280.0 && shown(app, "power_schedule") == "following", __LINE__);
    // An order of the server stays until the next step begins.
    expect(ask(app, "{\"power_w\":150}") == (std::vector<std::string>{"ack:", "done:simulated"}), __LINE__);
    now += 3600;
    expect(metric(app, "power_setpoint_w") == 150.0, __LINE__);
    now = midnight + 23 * 3600;
    expect(metric(app, "power_setpoint_w") == 100.0, __LINE__);
    // Before the first step of the next day the last one is still valid; it is not taken twice.
    ask(app, "{\"power_w\":50}");
    now = midnight + 86400 + 3600;
    expect(metric(app, "power_setpoint_w") == 50.0 && shown(app, "scheduled_power_w") == "100.0", __LINE__);
    // Muted: the raise waits and is taken when it may.
    app.set_sim("mute");
    now = midnight + 86400 + 1 * 3600;
    expect(metric(app, "power_setpoint_w") == 50.0 && shown(app, "power_schedule") == "waiting", __LINE__);
    app.set_sim("interlock");
    now = midnight + 86400 + 8 * 3600;
    expect(metric(app, "power_setpoint_w") == 50.0, __LINE__);
    app.set_sim("normal");
    expect(metric(app, "power_setpoint_w") == 280.0, __LINE__);
    // The maximum of the node wins, and the local time is the one of the offset.
    settings.set("max_power_w", "200");
    settings.set("power_utc_offset_min", "60");
    app.use_settings(settings);
    now = midnight + 6 * 3600;  // 07:00 local
    expect(metric(app, "power_setpoint_w") == 200.0, __LINE__);
    settings.set("power_control", "0");
    settings.set("max_power_w", "300");
    app.use_settings(settings);
    now = midnight + 22 * 3600;  // 23:00 local
    expect(metric(app, "power_setpoint_w") == 200.0 && shown(app, "power_schedule") == "waiting", __LINE__);
    return failures;
}

int main() {
    TransmitterLinkApp app;
    Recorder client;
    NodeLink link("tx-1", client, app);
    int failures = 0;
    for (const std::string name : {"transmitter.start", "transmitter.stop"}) {
        client.sent.clear();
        const std::string order = "{\"schema_version\":\"0.0.1\",\"msg_type\":\"node.command\",\"source\":\"nexuswave-server\","
                                  "\"destination\":\"tx-1\",\"payload\":{\"request_id\":\"" + name +
                                  "\",\"name\":\"" + name + "\",\"expires_ms\":2000}}";
        const OrderOutcome outcome = link.on_message("nexuswave/tx-1/node/command", order, false, 1, 1000);
        if (outcome != OrderOutcome::kRefused || client.sent.size() != 1 ||
            client.sent[0].find("no_transmitter_adapter") == std::string::npos) {
            std::printf("FAIL %s\n", name.c_str());
            ++failures;
        }
    }
    if (app.health_messages() != std::vector<std::string>{"no_transmitter_adapter"}) ++failures;
    failures += power_orders();
    failures += power_timetable();
    std::printf("%s\n", failures == 0 ? "PASS" : "FAIL");
    return failures == 0 ? 0 : 1;
}
