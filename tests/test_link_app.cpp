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
    std::printf("%s\n", failures == 0 ? "PASS" : "FAIL");
    return failures == 0 ? 0 : 1;
}
