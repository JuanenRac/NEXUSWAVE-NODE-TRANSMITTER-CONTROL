// NEXUSWAVE-NODE-TRANSMITTER-CONTROL - what a control path to a third-party transmitter has to offer.
// Copyright (C) 2026 JuanenRac (Electro Hobby 3D) <electrohobby3d@gmail.com>. GPL-3.0-or-later.
//
// No protocol of any manufacturer is implemented. A real transmitter needs an adapter written from its own
// documentation; until then only the simulated ones of simulated_adapters.hpp exist.

#pragma once

namespace nexuswave {

// What the transmitter says about itself. Anything doubtful is kUnknown, never "off".
enum class Report { kUnknown, kOff, kOn, kFault };

enum class Command { kStart, kStop };

struct Reading {
    Report report = Report::kUnknown;
    bool remote_allowed = false;  // the transmitter's own local/remote selection; false when unknown
};

// One control path. Calls must not block: a real adapter gives its last answer and reports kUnknown once it is old.
class TransmitterAdapter {
public:
    virtual ~TransmitterAdapter() = default;

    virtual const char* path() const = 0;

    // True when the path took the order. It does not mean the transmitter acted: only read() tells that. False does
    // not mean the order was not carried out either (the answer may be what got lost).
    virtual bool send(Command command) = 0;

    virtual Reading read() = 0;
};

}  // namespace nexuswave
