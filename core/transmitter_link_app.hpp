// NEXUSWAVE-NODE-TRANSMITTER-CONTROL - what this node says to the orders of the server while the chip has no adapter.
// Copyright (C) 2026 JuanenRac (Electro Hobby 3D) <electrohobby3d@gmail.com>. GPL-3.0-or-later.
//
// No protocol of a transmitter is implemented (transmitter_adapter.hpp), so the node cannot switch one on or off and
// must not answer as if it had: both orders are refused. Nothing here switches RF on.

#pragma once

#include <string>
#include <vector>

#include "base/node_link.hpp"

namespace nexuswave {

class TransmitterLinkApp : public NodeWithout {
public:
    TransmitterLinkApp() : NodeWithout("no_transmitter_adapter") {}

    bool handle(const NodeOrder& order, std::vector<NodeAnswer>& answers) override {
        if (order.name != "transmitter.start" && order.name != "transmitter.stop") return false;
        answers = {{"nack", "no_transmitter_adapter"}};
        return true;
    }
};

}  // namespace nexuswave
