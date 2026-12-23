// NEXUSWAVE-NODE-TRANSMITTER-CONTROL - a made-up transmitter and four simulated control paths, with faults.
// Copyright (C) 2026 JuanenRac (Electro Hobby 3D) <electrohobby3d@gmail.com>. GPL-3.0-or-later.
//
// SIMULATION ONLY. The frames, object names and requests below are invented for the tests: they are not the protocol of
// any manufacturer, and they open no port, socket or relay. Nothing here transmits.

#pragma once

#include <cstddef>
#include <cstdio>
#include <optional>
#include <string>

#include "transmitter_adapter.hpp"

namespace nexuswave {

// The transmitter at the other end of the path. It counts the orders that reach it.
struct SimulatedTransmitter {
    bool on = false;
    bool faulted = false;
    bool local = false;          // its own switch is on "local": remote orders do nothing
    bool ignores_orders = false;  // takes them and does nothing
    int starts = 0;
    int stops = 0;

    void command(Command order) {
        if (order == Command::kStart) {
            ++starts;
        } else {
            ++stops;
        }
        if (local || ignores_orders) {
            return;
        }
        if (order == Command::kStop) {
            on = false;
        } else if (!faulted) {
            on = true;
        }
    }

    Report status() const {
        if (faulted) {
            return Report::kFault;
        }
        return on ? Report::kOn : Report::kOff;
    }
};

// Faults of a path with messages (serial, SNMP, HTTP).
enum class LinkFault {
    kNone,
    kNoReply,    // nothing arrives in either direction
    kReplyLost,  // orders arrive, answers do not
    kGarbled,    // orders arrive, answers are damaged
    kRefused     // the far end rejects the node
};

// Dry contacts: two pulse outputs and status inputs. "On" and "off" are separate contacts, so a cut cable or a stuck
// contact reads as unknown instead of off. A relay gives no answer: send() cannot know that a wire is broken.
class SimulatedContactsAdapter : public TransmitterAdapter {
public:
    explicit SimulatedContactsAdapter(SimulatedTransmitter& transmitter) : transmitter_(transmitter) {}

    bool cable_cut = false;         // every input reads open
    bool on_stuck_closed = false;   // the "on" contact is welded
    bool outputs_broken = false;    // the pulses do not arrive

    const char* path() const override { return "dry-contacts"; }

    bool send(Command command) override {
        if (!outputs_broken) {
            transmitter_.command(command);
        }
        return true;
    }

    Reading read() override {
        const bool on = !cable_cut && (on_stuck_closed || transmitter_.on);
        const bool off = !cable_cut && !transmitter_.on;
        const bool fault = !cable_cut && transmitter_.faulted;
        Reading reading;
        reading.remote_allowed = !cable_cut && !transmitter_.local;
        if (fault) {
            reading.report = Report::kFault;
        } else if (on != off) {
            reading.report = on ? Report::kOn : Report::kOff;
        }
        return reading;
    }

private:
    SimulatedTransmitter& transmitter_;
};

// Serial line with invented frames "<body>*HH", HH being the XOR of the body in hexadecimal.
class SimulatedSerialAdapter : public TransmitterAdapter {
public:
    explicit SimulatedSerialAdapter(SimulatedTransmitter& transmitter) : transmitter_(transmitter) {}

    LinkFault link = LinkFault::kNone;

    static std::string frame(const std::string& body) {
        unsigned checksum = 0;
        for (const char c : body) {
            checksum ^= static_cast<unsigned char>(c);
        }
        char tail[4] = {};
        std::snprintf(tail, sizeof(tail), "*%02X", checksum & 0xFFU);
        return body + tail;
    }

    // The body of a whole, undamaged frame; nothing otherwise.
    static std::optional<std::string> body_of(const std::string& text) {
        if (text.size() < 4) {
            return std::nullopt;
        }
        const std::string body = text.substr(0, text.size() - 3);
        if (frame(body) != text) {
            return std::nullopt;
        }
        return body;
    }

    const char* path() const override { return "serial"; }

    bool send(Command command) override {
        const auto reply = exchange(frame(command == Command::kStart ? "SIM,START" : "SIM,STOP"));
        return body_of(reply) == std::optional<std::string>("SIM,OK");
    }

    Reading read() override {
        const auto body = body_of(exchange(frame("SIM,STATE?")));
        Reading reading;
        if (!body) {
            return reading;
        }
        for (const Report report : {Report::kOff, Report::kOn, Report::kFault}) {
            for (const bool remote : {false, true}) {
                if (*body == state_body(report, remote)) {
                    reading.report = report;
                    reading.remote_allowed = remote;
                }
            }
        }
        return reading;
    }

private:
    static std::string state_body(Report report, bool remote) {
        const char* name = report == Report::kOn ? "ON" : report == Report::kFault ? "FAULT" : "OFF";
        return std::string("SIM,STATE,") + name + (remote ? ",REMOTE" : ",LOCAL");
    }

    std::string exchange(const std::string& request) {
        if (link == LinkFault::kNoReply) {
            return "";
        }
        std::string reply;
        const auto body = body_of(request);
        if (link == LinkFault::kRefused || !body) {
            reply = frame("SIM,ERR");
        } else if (*body == "SIM,STATE?") {
            reply = frame(state_body(transmitter_.status(), !transmitter_.local));
        } else {
            transmitter_.command(*body == "SIM,START" ? Command::kStart : Command::kStop);
            reply = frame("SIM,OK");
        }
        if (link == LinkFault::kReplyLost) {
            return "";
        }
        if (link == LinkFault::kGarbled) {
            reply[reply.size() / 2] ^= 0x01;
        }
        return reply;
    }

    SimulatedTransmitter& transmitter_;
};

// SNMP-like get and set of numbered values. The object names are invented; there is no real MIB or OID here.
class SimulatedSnmpAdapter : public TransmitterAdapter {
public:
    explicit SimulatedSnmpAdapter(SimulatedTransmitter& transmitter) : transmitter_(transmitter) {}

    LinkFault link = LinkFault::kNone;

    const char* path() const override { return "snmp"; }

    bool send(Command command) override { return set("sim.txCommand", command == Command::kStart ? 1 : 0); }

    Reading read() override {
        const auto state = get("sim.txState");
        const auto remote = get("sim.txRemote");
        Reading reading;
        if (!state || !remote || *remote < 0 || *remote > 1) {
            return reading;
        }
        if (*state == 1) {
            reading.report = Report::kOff;
        } else if (*state == 2) {
            reading.report = Report::kOn;
        } else if (*state == 3) {
            reading.report = Report::kFault;
        }
        reading.remote_allowed = reading.report != Report::kUnknown && *remote == 1;
        return reading;
    }

private:
    bool set(const std::string& name, int value) {
        if (link == LinkFault::kNoReply || link == LinkFault::kRefused || name != "sim.txCommand") {
            return false;
        }
        transmitter_.command(value == 1 ? Command::kStart : Command::kStop);
        return link == LinkFault::kNone;
    }

    std::optional<int> get(const std::string& name) const {
        if (link == LinkFault::kNoReply || link == LinkFault::kReplyLost || link == LinkFault::kRefused) {
            return std::nullopt;
        }
        if (link == LinkFault::kGarbled) {
            return 255;
        }
        if (name == "sim.txRemote") {
            return transmitter_.local ? 0 : 1;
        }
        const Report status = transmitter_.status();
        return status == Report::kFault ? 3 : status == Report::kOn ? 2 : 1;
    }

    SimulatedTransmitter& transmitter_;
};

// HTTP-like requests with invented paths and bodies; no socket is opened.
class SimulatedHttpAdapter : public TransmitterAdapter {
public:
    struct Response {
        int status = 0;  // 0: no answer in time
        std::string body;
    };

    explicit SimulatedHttpAdapter(SimulatedTransmitter& transmitter) : transmitter_(transmitter) {}

    LinkFault link = LinkFault::kNone;

    const char* path() const override { return "http"; }

    bool send(Command command) override {
        return request("POST", "/sim/order", command == Command::kStart ? "start" : "stop").status == 200;
    }

    Reading read() override {
        const Response response = request("GET", "/sim/status", "");
        Reading reading;
        if (response.status != 200) {
            return reading;
        }
        static const struct {
            const char* body;
            Report report;
            bool remote;
        } kBodies[] = {{"state=off;remote=yes", Report::kOff, true},    {"state=off;remote=no", Report::kOff, false},
                       {"state=on;remote=yes", Report::kOn, true},      {"state=on;remote=no", Report::kOn, false},
                       {"state=fault;remote=yes", Report::kFault, true}, {"state=fault;remote=no", Report::kFault, false}};
        for (const auto& known : kBodies) {
            if (response.body == known.body) {
                reading.report = known.report;
                reading.remote_allowed = known.remote;
            }
        }
        return reading;
    }

private:
    Response request(const std::string& method, const std::string& target, const std::string& body) {
        if (link == LinkFault::kNoReply) {
            return Response{};
        }
        if (link == LinkFault::kRefused) {
            return Response{401, ""};
        }
        Response response{404, ""};
        if (method == "POST" && target == "/sim/order") {
            transmitter_.command(body == "start" ? Command::kStart : Command::kStop);
            response = Response{200, ""};
        } else if (method == "GET" && target == "/sim/status") {
            const Report status = transmitter_.status();
            const char* name = status == Report::kFault ? "fault" : status == Report::kOn ? "on" : "off";
            response = Response{200, std::string("state=") + name + ";remote=" + (transmitter_.local ? "no" : "yes")};
        }
        if (link == LinkFault::kReplyLost) {
            return Response{};
        }
        if (link == LinkFault::kGarbled) {
            // A server error page, or half a body.
            return method == "POST" ? Response{500, "error"} : Response{200, response.body.substr(0, 7)};
        }
        return response;
    }

    SimulatedTransmitter& transmitter_;
};

}  // namespace nexuswave
