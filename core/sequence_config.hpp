// NEXUSWAVE-NODE-TRANSMITTER-CONTROL - timings of the power sequence, read from a configuration file.
// Copyright (C) 2026 JuanenRac (Electro Hobby 3D) <electrohobby3d@gmail.com>. GPL-3.0-or-later.

#pragma once

#include <cctype>
#include <cerrno>
#include <cstdint>
#include <cstdlib>
#include <string>

namespace nexuswave {

// All times are plain numbers of milliseconds; nothing here talks to a device.
struct SequenceConfig {
    std::uint32_t cooling_lead_ms = 0;      // cooling runs this long before the supply is switched on
    std::uint32_t supply_settle_ms = 0;     // supply must be on this long before the drive is switched on
    std::uint32_t supply_hold_ms = 0;       // after the drive is off, the supply stays on this long
    std::uint32_t cooling_overrun_ms = 0;   // after the drive is off, the cooling keeps running this long
    std::uint32_t restart_lockout_ms = 0;   // minimum time between the drive going off and a new start
};

namespace detail {

inline std::string trim_text(const std::string& text) {
    std::size_t begin = 0;
    std::size_t end = text.size();
    while (begin < end && std::isspace(static_cast<unsigned char>(text[begin])) != 0) {
        ++begin;
    }
    while (end > begin && std::isspace(static_cast<unsigned char>(text[end - 1])) != 0) {
        --end;
    }
    return text.substr(begin, end - begin);
}

// Digits only: no sign, no spaces, no fraction, and the value must fit in 32 bits.
inline bool parse_milliseconds(const std::string& text, std::uint32_t& out) {
    if (text.empty() || text.size() > 10) {
        return false;
    }
    for (char c : text) {
        if (c < '0' || c > '9') {
            return false;
        }
    }
    const unsigned long long value = std::strtoull(text.c_str(), nullptr, 10);
    if (value > 0xFFFFFFFFULL) {
        return false;
    }
    out = static_cast<std::uint32_t>(value);
    return true;
}

}  // namespace detail

// Reads the "key = value" lines. There are no hidden defaults: every key must be present, an unknown or repeated key is
// an error, and the cooling must outlast the supply hold. On failure `error` says why and `out` is left unchanged.
inline bool parse_sequence_config(const std::string& text, SequenceConfig& out, std::string& error) {
    static const char* const kKeys[] = {"cooling_lead_ms", "supply_settle_ms", "supply_hold_ms", "cooling_overrun_ms",
                                        "restart_lockout_ms"};
    constexpr int kCount = 5;
    std::uint32_t values[kCount] = {};
    bool seen[kCount] = {};

    std::size_t position = 0;
    int line_number = 0;
    while (position <= text.size()) {
        std::size_t newline = text.find('\n', position);
        if (newline == std::string::npos) {
            newline = text.size();
        }
        const std::string line = detail::trim_text(text.substr(position, newline - position));
        position = newline + 1;
        ++line_number;
        if (line.empty() || line[0] == '#') {
            continue;
        }
        const std::size_t equals = line.find('=');
        if (equals == std::string::npos) {
            error = "line " + std::to_string(line_number) + ": expected key = value";
            return false;
        }
        const std::string key = detail::trim_text(line.substr(0, equals));
        const std::string value_text = detail::trim_text(line.substr(equals + 1));
        int index = -1;
        for (int i = 0; i < kCount; ++i) {
            if (key == kKeys[i]) {
                index = i;
            }
        }
        if (index < 0) {
            error = "line " + std::to_string(line_number) + ": unknown key " + key;
            return false;
        }
        if (seen[index]) {
            error = "line " + std::to_string(line_number) + ": repeated key " + key;
            return false;
        }
        if (!detail::parse_milliseconds(value_text, values[index])) {
            error = "line " + std::to_string(line_number) + ": " + key + " is not a whole number of milliseconds";
            return false;
        }
        seen[index] = true;
    }
    for (int i = 0; i < kCount; ++i) {
        if (!seen[i]) {
            error = std::string("missing key ") + kKeys[i];
            return false;
        }
    }
    if (values[3] < values[2]) {
        error = "cooling_overrun_ms must not be shorter than supply_hold_ms";
        return false;
    }
    out.cooling_lead_ms = values[0];
    out.supply_settle_ms = values[1];
    out.supply_hold_ms = values[2];
    out.cooling_overrun_ms = values[3];
    out.restart_lockout_ms = values[4];
    error.clear();
    return true;
}

}  // namespace nexuswave
