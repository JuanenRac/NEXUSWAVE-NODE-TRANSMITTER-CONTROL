// NEXUSWAVE-NODE-TRANSMITTER-CONTROL - SIMULATED readings of a transmitter and their limits.
// Copyright (C) 2026 JuanenRac (Electro Hobby 3D) <electrohobby3d@gmail.com>. GPL-3.0-or-later.
//
// Every value here is made up: nothing is measured, no adapter is read and no order is sent to anything.

#pragma once

#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <string>

#include "sequence_config.hpp"

namespace nexuswave {

enum class SimScenario { kOff, kNormal, kHighSwr, kHot, kSupplyLow, kTransmitterOff, kInterlockOpen, kMuted };

// Made-up figures of the simulated transmitter: the power it gives when none was ordered, and its frequency.
constexpr double kSimNominalPowerW = 300.0;
constexpr double kSimFrequencyMhz = 98.0;

constexpr std::size_t kTxReadings = 8;
constexpr const char* kTxReadingNames[kTxReadings] = {"forward_power_w",         "reflected_power_w", "swr",
                                                      "pa_temperature_c",        "exhaust_temperature_c",
                                                      "supply_voltage_v",        "drain_current_a",   "consumption_w"};

// NAN: not known (the standing wave ratio without forward power).
using TxSample = std::array<double, kTxReadings>;

inline double standing_wave_ratio(double forward_w, double reflected_w) {
    if (!(forward_w > 1.0) || !(reflected_w >= 0.0) || reflected_w >= forward_w) return NAN;
    const double gamma = std::sqrt(reflected_w / forward_w);
    return (1.0 + gamma) / (1.0 - gamma);
}

// The same scenario and second always give the same values: a small ripple around made-up figures.
// target_w: the power setpoint; forward and reflected power, current and consumption follow it.
inline TxSample simulate_transmitter(SimScenario scenario, std::uint64_t second, double target_w = kSimNominalPowerW) {
    const double ripple = static_cast<double>(static_cast<int>(second % 7) - 3) / 3.0;  // -1 to 1
    const bool on = scenario != SimScenario::kTransmitterOff && scenario != SimScenario::kOff &&
                    scenario != SimScenario::kInterlockOpen && scenario != SimScenario::kMuted;
    const double share = on ? target_w / kSimNominalPowerW : 0.0;
    const double forward = (300.0 + 3.0 * ripple) * share;
    const double reflected = (scenario == SimScenario::kHighSwr ? 82.0 + ripple : 3.0 + 0.3 * ripple) * share;
    const double supply = scenario == SimScenario::kSupplyLow ? 42.0 + 0.2 * ripple : 48.0 + 0.2 * ripple;
    const double current = (9.6 + 0.2 * ripple) * share;
    const double pa = scenario == SimScenario::kHot ? 88.0 + ripple : on ? 55.0 + ripple : 25.0 + ripple;
    const double exhaust = scenario == SimScenario::kHot ? 62.0 + ripple : on ? 40.0 + ripple : 24.0 + ripple;
    const double consumption = on ? supply * current + 40.0 : 25.0 + ripple;
    return {forward, reflected, standing_wave_ratio(forward, reflected), pa, exhaust, supply, current, consumption};
}

// Inside [warn_low, warn_high] a value is fine; beyond an alarm limit it is an alarm; between, a warning.
struct TxBand {
    double alarm_low = 0.0;
    double warn_low = 0.0;
    double warn_high = 0.0;
    double alarm_high = 0.0;
};

using TxLimits = std::array<TxBand, kTxReadings>;

enum class TxState { kOk, kWarn, kAlarm, kUnknown };

inline const char* tx_state_name(TxState state) {
    switch (state) {
        case TxState::kOk:
            return "ok";
        case TxState::kWarn:
            return "warn";
        case TxState::kAlarm:
            return "alarm";
        case TxState::kUnknown:
            return "unknown";
    }
    return "unknown";
}

inline TxState tx_evaluate(double value, const TxBand& band) {
    if (std::isnan(value)) return TxState::kUnknown;
    if (value < band.alarm_low || value > band.alarm_high) return TxState::kAlarm;
    return value < band.warn_low || value > band.warn_high ? TxState::kWarn : TxState::kOk;
}

// The limits of config/readings.conf are those of the nominal power: the forward power is judged against the setpoint, and
// the upper limits of current and consumption grow with a setpoint above the nominal one.
inline TxBand tx_scaled_band(std::size_t index, TxBand band, double target_w) {
    const double share = target_w / kSimNominalPowerW;
    const std::string name = kTxReadingNames[index];
    if (name == "forward_power_w") {
        band = TxBand{band.alarm_low * share, band.warn_low * share, band.warn_high * share, band.alarm_high * share};
    } else if ((name == "drain_current_a" || name == "consumption_w") && share > 1.0) {
        band.warn_high *= share;
        band.alarm_high *= share;
    }
    return band;
}

// Reads "<reading>.<limit> = value" lines (config/readings.conf). No hidden defaults: every key once, no unknown keys,
// every band in order. On failure `error` says why and `out` is left unchanged.
inline bool parse_tx_limits(const std::string& text, TxLimits& out, std::string& error) {
    static const char* const kLimits[4] = {"alarm_low", "warn_low", "warn_high", "alarm_high"};
    double values[kTxReadings][4] = {};
    bool seen[kTxReadings][4] = {};
    std::size_t position = 0;
    int line_number = 0;
    while (position <= text.size()) {
        std::size_t newline = text.find('\n', position);
        if (newline == std::string::npos) newline = text.size();
        const std::string line = detail::trim_text(text.substr(position, newline - position));
        position = newline + 1;
        ++line_number;
        if (line.empty() || line[0] == '#') continue;
        const std::size_t equals = line.find('=');
        const std::string key = equals == std::string::npos ? line : detail::trim_text(line.substr(0, equals));
        const std::string value = equals == std::string::npos ? std::string() : detail::trim_text(line.substr(equals + 1));
        char* end = nullptr;
        const double number = std::strtod(value.c_str(), &end);
        bool taken = false;
        for (std::size_t i = 0; i < kTxReadings && !taken; ++i) {
            for (std::size_t j = 0; j < 4; ++j) {
                if (key != std::string(kTxReadingNames[i]) + "." + kLimits[j]) continue;
                taken = !seen[i][j] && !value.empty() && *end == '\0' && std::isfinite(number);
                seen[i][j] = true;
                values[i][j] = number;
                break;
            }
        }
        if (!taken) {
            error = "line " + std::to_string(line_number) + ": not a limit, repeated or not a number";
            return false;
        }
    }
    TxLimits parsed;
    for (std::size_t i = 0; i < kTxReadings; ++i) {
        for (std::size_t j = 0; j < 4; ++j) {
            if (!seen[i][j]) {
                error = std::string("missing key ") + kTxReadingNames[i] + "." + kLimits[j];
                return false;
            }
        }
        parsed[i] = TxBand{values[i][0], values[i][1], values[i][2], values[i][3]};
        if (!(values[i][0] <= values[i][1] && values[i][1] <= values[i][2] && values[i][2] <= values[i][3])) {
            error = std::string(kTxReadingNames[i]) + ": limits are not in order";
            return false;
        }
    }
    out = parsed;
    error.clear();
    return true;
}

}  // namespace nexuswave
