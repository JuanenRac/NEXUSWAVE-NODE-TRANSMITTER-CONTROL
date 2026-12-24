// NEXUSWAVE-NODE-TRANSMITTER-CONTROL - host tests of the simulated readings, their limits and alarms.
// Copyright (C) 2026 JuanenRac (Electro Hobby 3D) <electrohobby3d@gmail.com>. GPL-3.0-or-later.

#include <cstdio>
#include <fstream>
#include <sstream>
#include <string>

#include "../core/transmitter_link_app.hpp"

using namespace nexuswave;

static int failures = 0;
#define CHECK(x)                                             \
    do {                                                     \
        if (!(x)) {                                          \
            std::printf("FAIL line %d: %s\n", __LINE__, #x); \
            ++failures;                                      \
        }                                                    \
    } while (false)

static std::string file(const char* name) {
    std::ifstream in(std::string(NEXUSWAVE_CONFIG_DIR) + "/" + name);
    std::stringstream out;
    out << in.rdbuf();
    return out.str();
}

static int active(TransmitterLinkApp& app, const std::string& code, const std::string& severity) {
    for (const NodeAlarm& alarm : app.alarms()) {
        if (alarm.code == code) return alarm.active && alarm.severity == severity ? 1 : 0;
    }
    return -1;
}

int main() {
    const std::string text = file("readings.conf");
    TxLimits limits;
    std::string error;
    CHECK(parse_tx_limits(text, limits, error));
    CHECK(!parse_tx_limits("", limits, error));
    CHECK(!parse_tx_limits(text + "swr.alarm_low = 1\n", limits, error));
    CHECK(!parse_tx_limits(text + "unknown = 1\n", limits, error));
    CHECK(std::isnan(standing_wave_ratio(0.0, 0.0)) && std::isnan(standing_wave_ratio(10.0, 10.0)));
    CHECK(standing_wave_ratio(100.0, 0.0) == 1.0 && std::fabs(standing_wave_ratio(100.0, 25.0) - 3.0) < 1e-9);

    std::uint64_t now = 0;
    TransmitterLinkApp app(text, [&now] { return now; });
    PanelView view;
    NodeReadings found;
    CHECK(!app.panel_view(view) && !app.readings(found));  // off at start
    CHECK(active(app, "sim_swr", "critical") == 0);

    std::string answer;
    CHECK(!app.command("show", answer));
    CHECK(app.command("sim bogus", answer) && answer.rfind("sim off", 0) == 0);
    CHECK(app.command("sim normal", answer));
    CHECK(app.panel_view(view) && view.simulated && view.readings.size() == kTxReadings + 6);
    for (now = 0; now < 7; ++now) {
        for (const NodeAlarm& alarm : app.alarms()) CHECK(!alarm.active);
    }
    CHECK(app.readings(found) && found.simulated && found.type == "transmitter.status" && found.metrics.size() == kTxReadings + 6);
    CHECK(app.health_messages().size() == 2);

    CHECK(app.command("sim swr", answer));
    CHECK(active(app, "sim_swr", "critical") == 1 && active(app, "sim_reflected_power_w", "critical") == 1);
    CHECK(app.command("sim hot", answer) && active(app, "sim_pa_temperature_c", "critical") == 1);
    CHECK(app.command("sim supply", answer) && active(app, "sim_supply_voltage_v", "critical") == 1);
    CHECK(app.command("sim tx_off", answer));
    for (const NodeAlarm& alarm : app.alarms()) CHECK(!alarm.active);

    // No order of the server switches anything on, simulated or not.
    std::vector<NodeAnswer> answers;
    CHECK(app.handle({"r1", "transmitter.start", 0, nullptr}, answers) && answers[0].result == "nack");
    CHECK(app.command("sim off", answer) && !app.panel_view(view));

    TransmitterLinkApp unconfigured;
    CHECK(unconfigured.command("sim normal", answer) && answer.rfind("no simulation", 0) == 0);
    CHECK(!unconfigured.panel_view(view));
    if (failures == 0) std::printf("readings tests passed\n");
    return failures == 0 ? 0 : 1;
}
