// NEXUSWAVE-NODE-TRANSMITTER-CONTROL - tests of the core.
// Copyright (C) 2026 JuanenRac (Electro Hobby 3D) <electrohobby3d@gmail.com>. GPL-3.0-or-later.

#include <cstdio>

#include "../core/interlock.hpp"

static int failures = 0;
#define CHECK(condition) \
    do { \
        if (!(condition)) { \
            std::printf("FAIL line %d: %s\n", __LINE__, #condition); \
            ++failures; \
        } \
    } while (false)

int main() {
    using nexuswave::Interlocks;
    using nexuswave::TxState;
    const Interlocks good{true, true, false};
    const Interlocks open_chain{false, true, false};
    nexuswave::TransmitterControl control;
    CHECK(!control.request_enable(false, good));
    CHECK(!control.request_enable(true, open_chain));
    CHECK(control.request_enable(true, good));
    control.supervise(open_chain);
    CHECK(control.state() == TxState::kFault);
    CHECK(!control.request_enable(true, good));
    CHECK(!control.reset_fault(true, open_chain));
    CHECK(control.reset_fault(true, good));
    CHECK(control.state() == TxState::kOff);
    std::printf("%d failure(s)\n", failures);
    return failures == 0 ? 0 : 1;
}
