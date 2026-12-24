// NEXUSWAVE-NODE-TRANSMITTER-CONTROL - firmware entry point: the common base only; the node's own function is not on the chip yet.
// Copyright (C) 2026 JuanenRac (Electro Hobby 3D) <electrohobby3d@gmail.com>. GPL-3.0-or-later.

#include <string>

#include "console.hpp"
#include "nexuswave_platform.hpp"
#include "transmitter_link_app.hpp"

extern const char kReadingsConf[] asm("_binary_readings_conf_start");

extern "C" void app_main(void) {
    static nexuswave::TransmitterLinkApp node(kReadingsConf);
    nexuswave::node_commands() = [](const std::string& line, std::string& answer) { return node.command(line, answer); };
    nexuswave::esp::start_node("nexuswave-node-transmitter-control", nexuswave::Settings{}, &node);
}
