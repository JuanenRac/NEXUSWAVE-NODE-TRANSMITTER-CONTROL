// NEXUSWAVE-NODE-TRANSMITTER-CONTROL - firmware entry point: the common base only; the node's own function is not on the chip yet.
// Copyright (C) 2026 JuanenRac (Electro Hobby 3D) <electrohobby3d@gmail.com>. GPL-3.0-or-later.

#include <string>

#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

#include "console.hpp"
#include "nexuswave_platform.hpp"
#include "transmitter_link_app.hpp"

extern const char kReadingsConf[] asm("_binary_readings_conf_start");

extern "C" void app_main(void) {
    static nexuswave::TransmitterLinkApp node(kReadingsConf);
    // The timetable in reserve has to work with no server at all, so it is not left to the link to drive it.
    xTaskCreate(
        [](void* self) {
            for (;;) {
                vTaskDelay(pdMS_TO_TICKS(1000));
                static_cast<nexuswave::TransmitterLinkApp*>(self)->tick();
            }
        },
        "power-timetable", 6144, &node, 2, nullptr);
    nexuswave::node_commands() = [](const std::string& line, std::string& answer) { return node.command(line, answer); };
    nexuswave::esp::start_node("nexuswave-node-transmitter-control", nexuswave::Settings{}, &node);
}
