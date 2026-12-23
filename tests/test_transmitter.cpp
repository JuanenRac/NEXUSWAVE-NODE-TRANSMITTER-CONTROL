// NEXUSWAVE-NODE-TRANSMITTER-CONTROL - tests of the transmitter supervisor with injected faults, simulation only.
// Copyright (C) 2026 JuanenRac (Electro Hobby 3D) <electrohobby3d@gmail.com>. GPL-3.0-or-later.

#include <cstdint>
#include <cstdio>
#include <fstream>
#include <functional>
#include <sstream>
#include <string>

#include "../core/simulated_adapters.hpp"
#include "../core/transmitter_supervisor.hpp"

static int failures = 0;
#define CHECK(condition) \
    do { \
        if (!(condition)) { \
            std::printf("FAIL line %d: %s\n", __LINE__, #condition); \
            ++failures; \
        } \
    } while (false)

using namespace nexuswave;

static const Interlocks kGood{true, true, false};
static const Interlocks kOpen{false, true, false};
// remote_start, confirm, start, stop, link
static const TransmitterSettings kSettings{true, 100, 200, 200, 50};

// One supervisor on one simulated path, with the clock starting at `now`.
template <typename Adapter>
struct Bench {
    SimulatedTransmitter transmitter;
    Adapter adapter{transmitter};
    TransmitterSupervisor supervisor;
    std::uint32_t now;

    explicit Bench(const TransmitterSettings& settings = kSettings, std::uint32_t start = 0)
        : supervisor(adapter, settings), now(start) {}

    void run(std::uint32_t milliseconds, const Interlocks& interlocks = kGood) {
        for (std::uint32_t elapsed = 0; elapsed < milliseconds; elapsed += 10) {
            now += 10;
            supervisor.tick(now, interlocks);
        }
    }

    Refusal start() {
        const StartRequest request = supervisor.request_start(true, kGood, now);
        if (request.refusal != Refusal::kNone) {
            return request.refusal;
        }
        return supervisor.confirm_start(request.code, true, kGood, now);
    }

    void started() {
        run(10);
        CHECK(start() == Refusal::kNone);
        run(10);
        CHECK(supervisor.state() == SupState::kOn);
    }
};

// Behaviour that does not depend on the control path.
template <typename Adapter>
static void common_tests() {
    {
        Bench<Adapter> bench;
        CHECK(bench.supervisor.state() == SupState::kUnknown);
        CHECK(bench.start() == Refusal::kNotOff);  // nothing is known yet
        bench.run(1000);
        CHECK(bench.supervisor.state() == SupState::kOff);
        CHECK(bench.transmitter.starts == 0 && bench.transmitter.stops == 0);
    }
    {
        Bench<Adapter> bench;
        bench.started();
        CHECK(bench.transmitter.starts == 1);
        CHECK(bench.supervisor.stop(bench.now) == Refusal::kNone);
        bench.run(10);
        CHECK(bench.supervisor.state() == SupState::kOff);
    }
    {  // remote start is off unless set
        Bench<Adapter> bench{TransmitterSettings{false, 100, 200, 200, 50}};
        bench.run(10);
        CHECK(bench.start() == Refusal::kRemoteStartOff);
        CHECK(bench.supervisor.confirm_start(1, true, kGood, bench.now) == Refusal::kNoConfirmationPending);
        CHECK(bench.transmitter.starts == 0);
    }
    {  // confirmation: needed, single use, limited in time
        Bench<Adapter> bench;
        bench.run(10);
        CHECK(bench.supervisor.confirm_start(1, true, kGood, bench.now) == Refusal::kNoConfirmationPending);
        CHECK(bench.supervisor.request_start(false, kGood, bench.now).refusal == Refusal::kNotAuthorised);
        CHECK(bench.supervisor.request_start(true, kOpen, bench.now).refusal == Refusal::kInterlocks);
        StartRequest request = bench.supervisor.request_start(true, kGood, bench.now);
        bench.run(20);
        CHECK(bench.transmitter.starts == 0);
        CHECK(bench.supervisor.confirm_start(request.code + 1, true, kGood, bench.now) == Refusal::kWrongCode);
        CHECK(bench.supervisor.confirm_start(request.code, true, kGood, bench.now) == Refusal::kNoConfirmationPending);
        request = bench.supervisor.request_start(true, kGood, bench.now);
        CHECK(bench.supervisor.confirm_start(request.code, true, kGood, bench.now + 100) == Refusal::kExpired);
        request = bench.supervisor.request_start(true, kGood, bench.now);
        CHECK(bench.supervisor.confirm_start(request.code, false, kGood, bench.now) == Refusal::kNotAuthorised);
        request = bench.supervisor.request_start(true, kGood, bench.now);
        CHECK(bench.supervisor.confirm_start(request.code, true, kOpen, bench.now) == Refusal::kInterlocks);
        request = bench.supervisor.request_start(true, kGood, bench.now);
        CHECK(bench.supervisor.stop(bench.now) == Refusal::kNone);  // a stop withdraws the request
        CHECK(bench.supervisor.confirm_start(request.code, true, kGood, bench.now) == Refusal::kNoConfirmationPending);
        request = bench.supervisor.request_start(true, kGood, bench.now);
        bench.run(10, kOpen);  // so does an open interlock
        CHECK(!bench.supervisor.confirmation_pending());
        CHECK(bench.transmitter.starts == 0);
    }
    {  // local mode
        Bench<Adapter> bench;
        bench.transmitter.local = true;
        bench.run(10);
        CHECK(bench.start() == Refusal::kLocalMode);
        CHECK(bench.transmitter.starts == 0);
    }
    {  // the start is not confirmed: stop, latch, and no second try
        Bench<Adapter> bench;
        bench.transmitter.ignores_orders = true;
        bench.run(10);
        CHECK(bench.start() == Refusal::kNone);
        bench.run(190);
        CHECK(bench.supervisor.state() == SupState::kStarting);
        bench.run(10);
        CHECK(bench.supervisor.state() == SupState::kFault);
        CHECK(bench.supervisor.fault() == FaultReason::kStartNotConfirmed);
        CHECK(bench.transmitter.stops == 1);
        bench.transmitter.ignores_orders = false;
        bench.run(1000);
        CHECK(bench.transmitter.starts == 1);
        CHECK(!bench.transmitter.on);
        CHECK(bench.start() == Refusal::kNotOff);
        CHECK(bench.supervisor.reset_fault(false, kGood, bench.now) == Refusal::kNotAuthorised);
        CHECK(bench.supervisor.reset_fault(true, kOpen, bench.now) == Refusal::kInterlocks);
        CHECK(bench.supervisor.reset_fault(true, kGood, bench.now) == Refusal::kNone);
        CHECK(bench.supervisor.reset_fault(true, kGood, bench.now) == Refusal::kNoFault);
        bench.run(1000);
        CHECK(bench.transmitter.starts == 1);  // a reset starts nothing
    }
    {  // the stop is not confirmed: it is repeated, then latched
        Bench<Adapter> bench;
        bench.started();
        bench.transmitter.ignores_orders = true;
        bench.supervisor.stop(bench.now);
        bench.run(200);
        CHECK(bench.supervisor.fault() == FaultReason::kStopNotConfirmed);
        CHECK(bench.transmitter.stops > 2);
        CHECK(bench.supervisor.reset_fault(true, kGood, bench.now) == Refusal::kNotOff);
        bench.transmitter.ignores_orders = false;
        bench.run(10);  // the fault keeps asking for the stop
        CHECK(!bench.transmitter.on);
        CHECK(bench.supervisor.state() == SupState::kFault);
    }
    {  // open interlock while on
        Bench<Adapter> bench;
        bench.started();
        bench.run(10, kOpen);
        CHECK(bench.supervisor.fault() == FaultReason::kInterlockOpen);
        CHECK(!bench.transmitter.on);
        bench.run(1000);
        CHECK(bench.transmitter.starts == 1 && !bench.transmitter.on);
    }
    {  // fault of the transmitter, while off and while on
        Bench<Adapter> bench;
        bench.started();
        bench.transmitter.faulted = true;
        bench.run(10);
        CHECK(bench.supervisor.fault() == FaultReason::kReportedFault);
        Bench<Adapter> idle;
        idle.transmitter.faulted = true;
        idle.run(10);
        CHECK(idle.supervisor.state() == SupState::kFault);
    }
    {  // switched off and on by other means: shown, never undone by starting it
        Bench<Adapter> bench;
        bench.started();
        bench.transmitter.on = false;
        bench.run(1000);
        CHECK(bench.supervisor.state() == SupState::kOff);
        CHECK(bench.transmitter.starts == 1);
        bench.transmitter.on = true;
        bench.run(10);
        CHECK(bench.supervisor.state() == SupState::kOn);
    }
    {  // a restarted node finds the transmitter as it is and sends nothing
        Bench<Adapter> bench;
        bench.transmitter.on = true;
        bench.run(100);
        CHECK(bench.supervisor.state() == SupState::kOn);
        CHECK(bench.transmitter.starts == 0 && bench.transmitter.stops == 0);
    }
    {  // the counter wraps around in the middle of a start time limit
        Bench<Adapter> bench{kSettings, 0xFFFFFF9CU};
        bench.transmitter.ignores_orders = true;
        bench.run(10);
        CHECK(bench.start() == Refusal::kNone);
        bench.run(190);
        CHECK(bench.supervisor.state() == SupState::kStarting);
        bench.run(10);
        CHECK(bench.supervisor.state() == SupState::kFault);
    }
}

// Faults of the paths that carry messages.
template <typename Adapter>
static void message_link_tests() {
    for (const LinkFault fault :
         {LinkFault::kNoReply, LinkFault::kReplyLost, LinkFault::kGarbled, LinkFault::kRefused}) {
        {  // before any order: unknown, and no start
            Bench<Adapter> bench;
            bench.adapter.link = fault;
            bench.run(100);
            CHECK(bench.supervisor.state() == SupState::kUnknown);
            CHECK(bench.start() == Refusal::kNotOff);
            CHECK(bench.transmitter.starts == 0);
        }
        {  // while on: tolerated up to the link time limit, then stopped and latched
            Bench<Adapter> bench;
            bench.started();
            bench.adapter.link = fault;
            bench.run(40);
            CHECK(bench.supervisor.state() == SupState::kOn);
            bench.run(10);
            CHECK(bench.supervisor.fault() == FaultReason::kLinkLost);
            bench.adapter.link = LinkFault::kNone;
            bench.run(1000);
            CHECK(!bench.transmitter.on);
            CHECK(bench.transmitter.starts == 1);
        }
        {  // while off: unknown, and back to off with no order
            Bench<Adapter> bench;
            bench.run(10);
            bench.adapter.link = fault;
            bench.run(100);
            CHECK(bench.supervisor.state() == SupState::kUnknown);
            bench.adapter.link = LinkFault::kNone;
            bench.run(10);
            CHECK(bench.supervisor.state() == SupState::kOff);
            CHECK(bench.transmitter.starts == 0);
        }
        {  // the link fails between the request and the confirmation
            Bench<Adapter> bench;
            bench.run(10);
            const StartRequest request = bench.supervisor.request_start(true, kGood, bench.now);
            bench.adapter.link = fault;
            CHECK(bench.supervisor.confirm_start(request.code, true, kGood, bench.now) == Refusal::kNotOff);
            CHECK(bench.transmitter.starts == 0);
        }
    }
}

// An adapter whose answer to the start order is lost although the order arrives.
class LostStartAnswer : public SimulatedSerialAdapter {
public:
    using SimulatedSerialAdapter::SimulatedSerialAdapter;
    bool send(Command command) override {
        const bool taken = SimulatedSerialAdapter::send(command);
        return command == Command::kStart ? false : taken;
    }
};

static void test_lost_answer_to_a_start() {
    Bench<LostStartAnswer> bench;
    bench.run(10);
    CHECK(bench.start() == Refusal::kNotSent);
    CHECK(bench.supervisor.fault() == FaultReason::kOrderNotSent);
    bench.run(1000);
    CHECK(!bench.transmitter.on);
    CHECK(bench.transmitter.starts == 1);
}

static void test_contact_faults() {
    {
        Bench<SimulatedContactsAdapter> bench;
        bench.adapter.cable_cut = true;
        bench.run(100);
        CHECK(bench.supervisor.state() == SupState::kUnknown);  // a cut cable is not "off"
    }
    {
        Bench<SimulatedContactsAdapter> bench;
        bench.adapter.on_stuck_closed = true;
        bench.run(100);
        CHECK(bench.supervisor.state() == SupState::kUnknown);
        CHECK(bench.start() == Refusal::kNotOff);
    }
    {
        Bench<SimulatedContactsAdapter> bench;
        bench.run(10);
        bench.adapter.outputs_broken = true;
        CHECK(bench.start() == Refusal::kNone);  // a relay cannot tell
        bench.run(200);
        CHECK(bench.supervisor.fault() == FaultReason::kStartNotConfirmed);
        CHECK(bench.transmitter.starts == 0);
    }
    {
        Bench<SimulatedContactsAdapter> bench;
        bench.started();
        bench.adapter.cable_cut = true;
        bench.run(50);
        CHECK(bench.supervisor.fault() == FaultReason::kLinkLost);
        CHECK(!bench.transmitter.on);
    }
}

static void test_serial_frames() {
    const std::string good = SimulatedSerialAdapter::frame("SIM,OK");
    CHECK(SimulatedSerialAdapter::body_of(good) == std::optional<std::string>("SIM,OK"));
    CHECK(!SimulatedSerialAdapter::body_of(good.substr(0, good.size() - 1)));
    CHECK(!SimulatedSerialAdapter::body_of("SIM,OK*00"));
    CHECK(!SimulatedSerialAdapter::body_of(""));
}

// Random orders and faults with a fixed seed. Whatever happens, a start order reaches the transmitter only through a
// confirmation that was accepted, and never with remote start off.
static void test_random_faults(bool remote_start) {
    std::uint32_t seed = 12345;
    const auto random = [&seed](std::uint32_t limit) {
        seed = seed * 1103515245U + 12345U;
        return (seed >> 16) % limit;
    };
    Bench<SimulatedHttpAdapter> bench{TransmitterSettings{remote_start, 100, 200, 200, 50}};
    int confirmations = 0;
    std::uint32_t code = 0;
    for (int step = 0; step < 50000; ++step) {
        const Interlocks& interlocks = random(20) == 0 ? kOpen : kGood;
        switch (random(16)) {
            case 0:
                bench.adapter.link = random(2) == 0 ? static_cast<LinkFault>(random(5)) : LinkFault::kNone;
                break;
            case 1:
                bench.transmitter.faulted = random(4) == 0;
                break;
            case 2:
                bench.transmitter.local = random(4) == 0;
                break;
            case 3:
                bench.transmitter.ignores_orders = random(3) == 0;
                break;
            case 4:
            case 5:
                code = bench.supervisor.request_start(true, interlocks, bench.now).code;
                break;
            case 6:
            case 7: {
                const Refusal answer = bench.supervisor.confirm_start(code, true, interlocks, bench.now);
                if (answer == Refusal::kNone || answer == Refusal::kNotSent) {
                    ++confirmations;
                }
                break;
            }
            case 8:
                if (random(4) == 0) {
                    bench.supervisor.stop(bench.now);
                }
                break;
            case 9:
                bench.supervisor.reset_fault(true, interlocks, bench.now);
                break;
            default:
                break;
        }
        bench.now += 10;
        bench.supervisor.tick(bench.now, interlocks);
        CHECK(bench.transmitter.starts <= confirmations);
        if (failures != 0) {
            return;
        }
    }
    CHECK(remote_start ? bench.transmitter.starts > 0 : bench.transmitter.starts == 0);
}

static void test_settings() {
    std::ifstream file(std::string(NEXUSWAVE_CONFIG_DIR) + "/transmitter.conf");
    std::stringstream text;
    text << file.rdbuf();
    TransmitterSettings settings;
    std::string error;
    CHECK(parse_transmitter_settings(text.str(), settings, error));
    CHECK(!settings.remote_start);  // shipped off
    CHECK(settings.confirm_timeout_ms > 0 && settings.link_timeout_ms > 0);
    CHECK(!TransmitterSettings{}.remote_start);

    const std::string times = "confirm_timeout_ms=1\nstart_timeout_ms=2\nstop_timeout_ms=3\nlink_timeout_ms=4\n";
    CHECK(parse_transmitter_settings("remote_start = on\n" + times, settings, error));
    CHECK(settings.remote_start && settings.link_timeout_ms == 4);
    const std::string bad[] = {times,
                               "remote_start=yes\n" + times,
                               "remote_start=off\nremote_start=off\n" + times,
                               "remote_start=off\nauto_start=on\n" + times,
                               "remote_start=off\nnonsense\n" + times,
                               "remote_start=off\nconfirm_timeout_ms=0\n"};
    for (const std::string& document : bad) {
        CHECK(!parse_transmitter_settings(document, settings, error));
        CHECK(!error.empty());
    }
    CHECK(settings.remote_start);  // a refused file changes nothing
}

int main() {
    common_tests<SimulatedContactsAdapter>();
    common_tests<SimulatedSerialAdapter>();
    common_tests<SimulatedSnmpAdapter>();
    common_tests<SimulatedHttpAdapter>();
    message_link_tests<SimulatedSerialAdapter>();
    message_link_tests<SimulatedSnmpAdapter>();
    message_link_tests<SimulatedHttpAdapter>();
    test_lost_answer_to_a_start();
    test_contact_faults();
    test_serial_frames();
    test_random_faults(true);
    test_random_faults(false);
    test_settings();
    std::printf("%d failure(s)\n", failures);
    return failures == 0 ? 0 : 1;
}
