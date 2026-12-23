// NEXUSWAVE-NODE-TRANSMITTER-CONTROL - settings of the transmitter supervisor, read from a configuration file.
// Copyright (C) 2026 JuanenRac (Electro Hobby 3D) <electrohobby3d@gmail.com>. GPL-3.0-or-later.

#pragma once

#include <cstddef>
#include <cstdint>
#include <string>

#include "sequence_config.hpp"

namespace nexuswave {

struct TransmitterSettings {
    bool remote_start = false;             // off unless the file says "on"
    std::uint32_t confirm_timeout_ms = 0;  // time to confirm a start request
    std::uint32_t start_timeout_ms = 0;    // time for the transmitter to report on
    std::uint32_t stop_timeout_ms = 0;     // time for the transmitter to report off
    std::uint32_t link_timeout_ms = 0;     // without a usable reading for this long, the link is lost
};

// Same rules as the sequence file: every key once, no unknown keys, no hidden defaults; the times are whole numbers of
// milliseconds above zero. On failure `error` says why and `out` is left unchanged.
inline bool parse_transmitter_settings(const std::string& text, TransmitterSettings& out, std::string& error) {
    static const char* const kKeys[] = {"remote_start", "confirm_timeout_ms", "start_timeout_ms", "stop_timeout_ms",
                                        "link_timeout_ms"};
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
        const std::string where = "line " + std::to_string(line_number) + ": ";
        const std::size_t equals = line.find('=');
        if (equals == std::string::npos) {
            error = where + "expected key = value";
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
            error = where + "unknown key " + key;
            return false;
        }
        if (seen[index]) {
            error = where + "repeated key " + key;
            return false;
        }
        if (index == 0) {
            if (value_text != "on" && value_text != "off") {
                error = where + "remote_start must be on or off";
                return false;
            }
            values[0] = value_text == "on" ? 1 : 0;
        } else if (!detail::parse_milliseconds(value_text, values[index]) || values[index] == 0) {
            error = where + key + " is not a whole number of milliseconds above zero";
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
    out.remote_start = values[0] == 1;
    out.confirm_timeout_ms = values[1];
    out.start_timeout_ms = values[2];
    out.stop_timeout_ms = values[3];
    out.link_timeout_ms = values[4];
    error.clear();
    return true;
}

}  // namespace nexuswave
