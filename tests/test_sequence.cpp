// NEXUSWAVE-NODE-TRANSMITTER-CONTROL - tests of the power sequence and its configuration.
// Copyright (C) 2026 JuanenRac (Electro Hobby 3D) <electrohobby3d@gmail.com>. GPL-3.0-or-later.

#include <cstdint>
#include <cstdio>
#include <fstream>
#include <sstream>
#include <string>

#include "../core/power_sequence.hpp"

#ifndef NEXUSWAVE_CONFIG_DIR
#error "NEXUSWAVE_CONFIG_DIR must point to the config directory"
#endif

static int failures = 0;
#define CHECK(condition) \
    do { \
        if (!(condition)) { \
            std::printf("FAIL line %d: %s\n", __LINE__, #condition); \
            ++failures; \
        } \
    } while (false)

using nexuswave::Interlocks;
using nexuswave::PowerSequence;
using nexuswave::SeqState;
using nexuswave::SequenceConfig;

namespace {

// The same numbers as config/sequence.conf, written out by hand so that the shipped file is checked against them.
const char* const kGoodText =
    "cooling_lead_ms = 5000\nsupply_settle_ms = 3000\nsupply_hold_ms = 1000\ncooling_overrun_ms = 10000\n"
    "restart_lockout_ms = 30000\n";

const Interlocks kGood{true, true, false};
const Interlocks kOpenChain{false, true, false};

SequenceConfig config() {
    SequenceConfig parsed;
    std::string error;
    const bool ok = nexuswave::parse_sequence_config(kGoodText, parsed, error);
    CHECK(ok);
    return parsed;
}

// Brings a sequence to the "on" state: start at 0, supply at 5000, drive at 8000.
void bring_on(PowerSequence& seq) {
    CHECK(seq.request_start(true, kGood, 0));
    seq.tick(5000, kGood);
    seq.tick(8000, kGood);
    CHECK(seq.state() == SeqState::kOn);
}

}  // namespace

static void test_normal_start_and_ordered_stop() {
    PowerSequence seq(config());
    CHECK(seq.state() == SeqState::kOff);
    CHECK(seq.request_start(true, kGood, 0));
    CHECK(seq.state() == SeqState::kStarting);
    CHECK(seq.outputs().cooling && !seq.outputs().supply && !seq.outputs().drive);

    seq.tick(4999, kGood);
    CHECK(!seq.outputs().supply);
    seq.tick(5000, kGood);  // cooling has run 5000 ms
    CHECK(seq.outputs().supply && !seq.outputs().drive);
    CHECK(seq.state() == SeqState::kStarting);
    seq.tick(7999, kGood);
    CHECK(!seq.outputs().drive);
    seq.tick(8000, kGood);  // supply has been on 3000 ms
    CHECK(seq.outputs().drive);
    CHECK(seq.state() == SeqState::kOn);

    CHECK(!seq.request_start(true, kGood, 8100));  // already running
    CHECK(seq.request_stop(9000));
    CHECK(seq.state() == SeqState::kStopping);
    CHECK(!seq.outputs().drive);                     // the drive goes first
    CHECK(seq.outputs().supply && seq.outputs().cooling);
    seq.tick(9999, kGood);
    CHECK(seq.outputs().supply);
    seq.tick(10000, kGood);                          // 1000 ms after the stop
    CHECK(!seq.outputs().supply && seq.outputs().cooling);
    seq.tick(18999, kGood);
    CHECK(seq.outputs().cooling);
    seq.tick(19000, kGood);                          // 10000 ms after the stop
    CHECK(!seq.outputs().cooling);
    CHECK(seq.state() == SeqState::kOff);

    // The restart lockout counts from the moment the drive went off (9000).
    CHECK(!seq.request_start(true, kGood, 38999));
    CHECK(seq.request_start(true, kGood, 39000));
    CHECK(seq.state() == SeqState::kStarting);
}

static void test_refused_starts() {
    PowerSequence seq(config());
    CHECK(!seq.request_start(false, kGood, 0));                          // not authorised
    CHECK(!seq.request_start(true, kOpenChain, 0));                      // chain open
    CHECK(!seq.request_start(true, Interlocks{true, false, false}, 0));  // telemetry stale
    CHECK(!seq.request_start(true, Interlocks{true, true, true}, 0));    // alarm active
    CHECK(seq.state() == SeqState::kOff);
    CHECK(!seq.outputs().cooling && !seq.outputs().supply && !seq.outputs().drive);
    CHECK(!seq.request_stop(0));                                         // nothing to stop
    seq.tick(100000, kGood);
    CHECK(seq.state() == SeqState::kOff);
}

static void test_trip_while_on() {
    PowerSequence seq(config());
    bring_on(seq);
    seq.tick(8500, kOpenChain);
    CHECK(seq.state() == SeqState::kFault);
    CHECK(!seq.outputs().drive && !seq.outputs().supply);  // both cut at once
    CHECK(seq.outputs().cooling);                           // cooling runs on
    CHECK(!seq.request_start(true, kGood, 8600));           // a fault needs a reset first
    CHECK(!seq.reset_fault(true, kGood));                   // not while the cooling still runs
    seq.tick(18499, kGood);
    CHECK(seq.outputs().cooling);
    seq.tick(18500, kGood);                                 // 10000 ms after the fault
    CHECK(!seq.outputs().cooling);
    CHECK(seq.state() == SeqState::kFault);                 // still latched
    CHECK(!seq.reset_fault(false, kGood));                  // needs authority
    CHECK(!seq.reset_fault(true, kOpenChain));              // and a good chain
    CHECK(seq.reset_fault(true, kGood));
    CHECK(seq.state() == SeqState::kOff);
    CHECK(!seq.request_start(true, kGood, 38499));          // 8500 + 30000 - 1
    CHECK(seq.request_start(true, kGood, 38500));
}

static void test_trip_while_starting() {
    PowerSequence seq(config());
    CHECK(seq.request_start(true, kGood, 0));
    seq.tick(5000, kGood);
    CHECK(seq.outputs().supply);
    seq.tick(6000, kOpenChain);
    CHECK(seq.state() == SeqState::kFault);
    CHECK(!seq.outputs().supply && !seq.outputs().drive);
    seq.tick(16000, kGood);
    CHECK(!seq.outputs().cooling);
    CHECK(seq.reset_fault(true, kGood));
    // The drive never came on, so there is no restart lockout.
    CHECK(seq.request_start(true, kGood, 16000));
}

static void test_inhibit() {
    PowerSequence seq(config());
    seq.set_inhibit(true);
    CHECK(seq.inhibited());
    CHECK(!seq.request_start(true, kGood, 0));
    seq.set_inhibit(false);
    bring_on(seq);

    // Inhibiting a running transmitter stops it in order, without a fault.
    seq.set_inhibit(true);
    seq.tick(8500, kGood);
    CHECK(seq.state() == SeqState::kStopping);
    CHECK(!seq.outputs().drive && seq.outputs().supply && seq.outputs().cooling);
    seq.tick(9500, kGood);
    CHECK(!seq.outputs().supply);
    seq.tick(18500, kGood);
    CHECK(seq.state() == SeqState::kOff);
    CHECK(!seq.request_start(true, kGood, 40000));  // still inhibited
    seq.set_inhibit(false);
    CHECK(!seq.request_start(true, kGood, 38499));  // lockout from 8500
    CHECK(seq.request_start(true, kGood, 40000));   // 31500 ms after the drive went off

    // Inhibit while still starting: stopped in order, and with no drive there is no lockout.
    PowerSequence early(config());
    CHECK(early.request_start(true, kGood, 0));
    early.tick(5000, kGood);
    early.set_inhibit(true);
    early.tick(6000, kGood);
    CHECK(early.state() == SeqState::kStopping);
    early.tick(7000, kGood);
    CHECK(!early.outputs().supply && early.outputs().cooling);
    early.tick(16000, kGood);
    CHECK(early.state() == SeqState::kOff);
    early.set_inhibit(false);
    CHECK(early.request_start(true, kGood, 16000));
}

static void test_open_chain_while_stopping() {
    PowerSequence seq(config());
    bring_on(seq);
    CHECK(seq.request_stop(9000));
    seq.tick(9200, kOpenChain);  // the supply does not wait for its hold time
    CHECK(!seq.outputs().supply);
    CHECK(seq.outputs().cooling);
    CHECK(seq.state() == SeqState::kStopping);
    seq.tick(19000, kOpenChain);
    CHECK(seq.state() == SeqState::kOff);
}

static void test_counter_wraparound() {
    PowerSequence seq(config());
    const std::uint32_t start = 0xFFFFFF00U;  // 256 ms before the counter wraps
    CHECK(seq.request_start(true, kGood, start));
    seq.tick(4743, kGood);                    // 256 + 4743 = 4999 ms later
    CHECK(!seq.outputs().supply);
    seq.tick(4744, kGood);                    // 5000 ms later
    CHECK(seq.outputs().supply);
}

static void test_config_parser() {
    SequenceConfig parsed;
    std::string error;
    CHECK(nexuswave::parse_sequence_config(kGoodText, parsed, error));
    CHECK(parsed.cooling_lead_ms == 5000U);
    CHECK(parsed.supply_settle_ms == 3000U);
    CHECK(parsed.supply_hold_ms == 1000U);
    CHECK(parsed.cooling_overrun_ms == 10000U);
    CHECK(parsed.restart_lockout_ms == 30000U);

    const std::string with_comments = std::string("# comment\n\n  ") + kGoodText + "   \n# end";
    CHECK(nexuswave::parse_sequence_config(with_comments, parsed, error));

    std::string missing = kGoodText;
    missing.erase(missing.find("restart_lockout_ms"));
    CHECK(!nexuswave::parse_sequence_config(missing, parsed, error));
    CHECK(error == "missing key restart_lockout_ms");

    CHECK(!nexuswave::parse_sequence_config(std::string(kGoodText) + "other = 1\n", parsed, error));
    CHECK(error == "line 6: unknown key other");
    CHECK(!nexuswave::parse_sequence_config(std::string(kGoodText) + "supply_hold_ms = 1\n", parsed, error));
    CHECK(error == "line 6: repeated key supply_hold_ms");
    CHECK(!nexuswave::parse_sequence_config(std::string(kGoodText) + "junk\n", parsed, error));
    CHECK(error == "line 6: expected key = value");

    std::string negative = kGoodText;
    negative.replace(negative.find("5000"), 4, "-500");
    CHECK(!nexuswave::parse_sequence_config(negative, parsed, error));
    CHECK(error == "line 1: cooling_lead_ms is not a whole number of milliseconds");
    std::string fraction = kGoodText;
    fraction.replace(fraction.find("3000"), 4, "3.5");
    CHECK(!nexuswave::parse_sequence_config(fraction, parsed, error));
    CHECK(error == "line 2: supply_settle_ms is not a whole number of milliseconds");
    std::string too_big = kGoodText;
    too_big.replace(too_big.find("30000"), 5, "4294967296");
    CHECK(!nexuswave::parse_sequence_config(too_big, parsed, error));
    CHECK(error == "line 5: restart_lockout_ms is not a whole number of milliseconds");
    std::string biggest = kGoodText;
    biggest.replace(biggest.find("30000"), 5, "4294967295");
    CHECK(nexuswave::parse_sequence_config(biggest, parsed, error));
    CHECK(parsed.restart_lockout_ms == 4294967295U);

    // Cooling shorter than the supply hold would switch the cooling off while the supply is still on.
    std::string short_cooling = kGoodText;
    short_cooling.replace(short_cooling.find("10000"), 5, "999");
    CHECK(!nexuswave::parse_sequence_config(short_cooling, parsed, error));
    CHECK(error == "cooling_overrun_ms must not be shorter than supply_hold_ms");

    // A failed parse leaves the output as it was.
    parsed.cooling_lead_ms = 77U;
    CHECK(!nexuswave::parse_sequence_config(short_cooling, parsed, error));
    CHECK(parsed.cooling_lead_ms == 77U);
}

static void test_shipped_file() {
    std::ifstream file(std::string(NEXUSWAVE_CONFIG_DIR) + "/sequence.conf");
    CHECK(file.good());
    std::stringstream buffer;
    buffer << file.rdbuf();
    SequenceConfig shipped;
    std::string error;
    CHECK(nexuswave::parse_sequence_config(buffer.str(), shipped, error));
    const SequenceConfig expected = config();
    CHECK(shipped.cooling_lead_ms == expected.cooling_lead_ms);
    CHECK(shipped.supply_settle_ms == expected.supply_settle_ms);
    CHECK(shipped.supply_hold_ms == expected.supply_hold_ms);
    CHECK(shipped.cooling_overrun_ms == expected.cooling_overrun_ms);
    CHECK(shipped.restart_lockout_ms == expected.restart_lockout_ms);
}

int main() {
    test_normal_start_and_ordered_stop();
    test_refused_starts();
    test_trip_while_on();
    test_trip_while_starting();
    test_inhibit();
    test_open_chain_while_stopping();
    test_counter_wraparound();
    test_config_parser();
    test_shipped_file();
    std::printf("%d failure(s)\n", failures);
    return failures == 0 ? 0 : 1;
}
