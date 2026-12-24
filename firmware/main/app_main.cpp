// NEXUSWAVE-NODE-TRANSMITTER-CONTROL - firmware entry point: the common base only; the node's own function is not on the chip yet.
// Copyright (C) 2026 JuanenRac (Electro Hobby 3D) <electrohobby3d@gmail.com>. GPL-3.0-or-later.

#include "nexuswave_platform.hpp"
#include "transmitter_link_app.hpp"

extern "C" void app_main(void) {
    static nexuswave::TransmitterLinkApp node;
    nexuswave::esp::start_node("nexuswave-node-transmitter-control", nexuswave::Settings{}, &node);
}
