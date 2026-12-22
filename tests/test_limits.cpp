// NEXUSWAVE-NODE-TRANSMITTER-CONTROL - deterministic tests of the exact time limits and the failure paths.
// Copyright (C) 2026 JuanenRac (Electro Hobby 3D) <electrohobby3d@gmail.com>. GPL-3.0-or-later.

#include <cstdint>
#include <cstdio>
#include <string>

#include "../core/power_sequence.hpp"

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
using nexuswave::TransmitterControl;
using nexuswave::TxState;

namespace {

const Interlocks kGood{true, true, false};
const Interlocks kOpenChain{false, true, false};
const Interlocks kStale{true, false, false};
const Interlocks kAlarm{true, true, true};

// Short, distinct times so that every limit can be hit exactly: cooling lead 100, settle 50, hold 20, overrun 200,
// restart lockout 1000. A start at time t has the supply at t + 100 and the drive at t + 150.
SequenceConfig timings() { return SequenceConfig{100, 50, 20, 200, 1000}; }

bool outputs_are(const PowerSequence& seq, bool cooling, bool supply, bool drive) {
    return seq.outputs().cooling == cooling && seq.outputs().supply == supply && seq.outputs().drive == drive;
}

// Start at `t0` and tick up to the moment the drive comes on; returns that moment.
std::uint32_t bring_on(PowerSequence& seq, std::uint32_t t0) {
    CHECK(seq.request_start(true, kGood, t0));
    seq.tick(t0 + 100U, kGood);
    seq.tick(t0 + 150U, kGood);
    CHECK(seq.state() == SeqState::kOn);
    return t0 + 150U;
}

// Stop at `t` and tick through the whole stop; the sequence ends off.
void stop_fully(PowerSequence& seq, std::uint32_t t) {
    CHECK(seq.request_stop(t));
    seq.tick(t + 20U, kGood);
    seq.tick(t + 200U, kGood);
    CHECK(seq.state() == SeqState::kOff);
}

}  // namespace

static void test_exact_start_boundaries() {
    PowerSequence seq(timings());
    CHECK(seq.request_start(true, kGood, 1000));
    CHECK(seq.state() == SeqState::kStarting);
    CHECK(outputs_are(seq, true, false, false));
    seq.tick(1000, kGood);
    seq.tick(1099, kGood);
    CHECK(outputs_are(seq, true, false, false));
    seq.tick(1100, kGood);   // the cooling lead has just elapsed
    CHECK(outputs_are(seq, true, true, false));
    seq.tick(1149, kGood);
    CHECK(outputs_are(seq, true, true, false));
    CHECK(seq.state() == SeqState::kStarting);
    seq.tick(1150, kGood);   // the supply has just settled
    CHECK(outputs_are(seq, true, true, true));
    CHECK(seq.state() == SeqState::kOn);
    // Ticking again at the same time, or later, changes nothing while all is well.
    seq.tick(1150, kGood);
    seq.tick(9000, kGood);
    CHECK(outputs_are(seq, true, true, true));
    CHECK(seq.state() == SeqState::kOn);
}

static void test_zero_delays() {
    PowerSequence seq(SequenceConfig{0, 0, 0, 0, 0});
    CHECK(seq.request_start(true, kGood, 7));
    seq.tick(7, kGood);   // a single tick brings everything on
    CHECK(seq.state() == SeqState::kOn);
    CHECK(outputs_are(seq, true, true, true));
    CHECK(seq.request_stop(7));
    seq.tick(7, kGood);   // and a single tick takes everything off
    CHECK(seq.state() == SeqState::kOff);
    CHECK(outputs_are(seq, false, false, false));
    // With no lockout a new start is accepted at once.
    CHECK(seq.request_start(true, kGood, 7));
}

static void test_each_refusal_alone() {
    PowerSequence seq(timings());
    CHECK(!seq.request_start(false, kGood, 0));
    CHECK(!seq.request_start(true, kOpenChain, 0));
    CHECK(!seq.request_start(true, kStale, 0));
    CHECK(!seq.request_start(true, kAlarm, 0));
    CHECK(!seq.request_start(true, Interlocks{}, 0));
    seq.set_inhibit(true);
    CHECK(seq.inhibited());
    CHECK(!seq.request_start(true, kGood, 0));
    // A refused start leaves the sequence off with every output off.
    CHECK(seq.state() == SeqState::kOff);
    CHECK(outputs_are(seq, false, false, false));
    seq.set_inhibit(false);
    CHECK(!seq.inhibited());
    CHECK(seq.request_start(true, kGood, 0));
}

static void test_start_refused_in_every_other_state() {
    PowerSequence seq(timings());
    CHECK(seq.request_start(true, kGood, 0));
    CHECK(!seq.request_start(true, kGood, 1));   // starting
    seq.tick(100, kGood);
    seq.tick(150, kGood);
    CHECK(!seq.request_start(true, kGood, 151));   // on
    CHECK(seq.request_stop(200));
    CHECK(!seq.request_start(true, kGood, 201));   // stopping
    seq.tick(200, kOpenChain);                     // the open chain cuts the supply, cooling still runs
    CHECK(seq.state() == SeqState::kStopping);
    CHECK(!seq.request_stop(205));                 // a second stop is refused

    PowerSequence tripped(timings());
    bring_on(tripped, 0);
    tripped.tick(160, kOpenChain);
    CHECK(tripped.state() == SeqState::kFault);
    CHECK(!tripped.request_start(true, kGood, 161));   // fault
    CHECK(!tripped.request_stop(161));                 // nothing to stop
}

static void test_stop_boundaries() {
    PowerSequence seq(timings());
    bring_on(seq, 0);
    CHECK(seq.request_stop(1000));
    CHECK(seq.state() == SeqState::kStopping);
    CHECK(outputs_are(seq, true, true, false));   // the drive goes first
    seq.tick(1019, kGood);
    CHECK(outputs_are(seq, true, true, false));
    seq.tick(1020, kGood);                        // the supply hold has just elapsed
    CHECK(outputs_are(seq, true, false, false));
    seq.tick(1199, kGood);
    CHECK(outputs_are(seq, true, false, false));
    CHECK(seq.state() == SeqState::kStopping);
    seq.tick(1200, kGood);                        // the cooling overrun has just elapsed
    CHECK(outputs_are(seq, false, false, false));
    CHECK(seq.state() == SeqState::kOff);
}

static void test_stop_during_start() {
    // Stopping before the drive ever came on: the cooling still runs its overrun, and there is no restart lockout.
    PowerSequence seq(timings());
    CHECK(seq.request_start(true, kGood, 0));
    seq.tick(100, kGood);   // supply on
    CHECK(seq.request_stop(110));
    CHECK(outputs_are(seq, true, true, false));
    seq.tick(130, kGood);
    CHECK(outputs_are(seq, true, false, false));
    seq.tick(310, kGood);
    CHECK(seq.state() == SeqState::kOff);
    CHECK(seq.request_start(true, kGood, 311));
}

static void test_restart_lockout_boundary() {
    PowerSequence seq(timings());
    bring_on(seq, 0);
    stop_fully(seq, 5000);
    CHECK(!seq.request_start(true, kGood, 5999));
    CHECK(seq.state() == SeqState::kOff);
    CHECK(seq.request_start(true, kGood, 6000));   // exactly the lockout after the drive went off
    CHECK(seq.state() == SeqState::kStarting);
}

static void test_trip_while_on() {
    PowerSequence seq(timings());
    bring_on(seq, 0);
    seq.tick(2000, kOpenChain);
    CHECK(seq.state() == SeqState::kFault);
    CHECK(outputs_are(seq, true, false, false));   // drive and supply drop at once, the cooling runs on
    seq.tick(2199, kOpenChain);
    CHECK(seq.outputs().cooling);
    seq.tick(2200, kOpenChain);
    CHECK(!seq.outputs().cooling);
    CHECK(seq.state() == SeqState::kFault);   // the fault is latched until it is reset

    // The restart lockout counts from the trip.
    CHECK(seq.reset_fault(true, kGood));
    CHECK(seq.state() == SeqState::kOff);
    CHECK(!seq.request_start(true, kGood, 2999));
    CHECK(seq.request_start(true, kGood, 3000));
}

static void test_each_trip_cause() {
    const Interlocks causes[] = {kOpenChain, kStale, kAlarm};
    for (const Interlocks& cause : causes) {
        PowerSequence on(timings());
        bring_on(on, 0);
        on.tick(500, cause);
        CHECK(on.state() == SeqState::kFault);
        CHECK(!on.outputs().drive && !on.outputs().supply);

        PowerSequence starting(timings());
        CHECK(starting.request_start(true, kGood, 0));
        starting.tick(100, kGood);
        starting.tick(120, cause);
        CHECK(starting.state() == SeqState::kFault);
        CHECK(!starting.outputs().drive && !starting.outputs().supply);
        CHECK(starting.outputs().cooling);
    }
}

static void test_trip_while_starting_has_no_lockout() {
    PowerSequence seq(timings());
    CHECK(seq.request_start(true, kGood, 0));
    seq.tick(50, kOpenChain);   // before the supply came on
    CHECK(seq.state() == SeqState::kFault);
    CHECK(outputs_are(seq, true, false, false));
    seq.tick(250, kOpenChain);
    CHECK(!seq.outputs().cooling);
    CHECK(seq.reset_fault(true, kGood));
    CHECK(seq.request_start(true, kGood, 251));   // the drive never came on, so no lockout
}

static void test_reset_fault_refusals() {
    PowerSequence seq(timings());
    // Nothing to reset when off, starting or on.
    CHECK(!seq.reset_fault(true, kGood));
    bring_on(seq, 0);
    CHECK(!seq.reset_fault(true, kGood));
    seq.tick(500, kAlarm);
    CHECK(seq.state() == SeqState::kFault);
    // Cooling is still running: refused whatever else is true.
    CHECK(!seq.reset_fault(true, kGood));
    seq.tick(700, kAlarm);
    CHECK(!seq.outputs().cooling);
    // Cooling done: still refused without authority or with a bad chain.
    CHECK(!seq.reset_fault(false, kGood));
    CHECK(!seq.reset_fault(true, kOpenChain));
    CHECK(!seq.reset_fault(true, kStale));
    CHECK(!seq.reset_fault(true, kAlarm));
    CHECK(seq.state() == SeqState::kFault);
    // The fault stays latched when the interlocks recover by themselves.
    seq.tick(800, kGood);
    CHECK(seq.state() == SeqState::kFault);
    CHECK(seq.reset_fault(true, kGood));
    CHECK(seq.state() == SeqState::kOff);
    CHECK(!seq.reset_fault(true, kGood));   // and a second reset has nothing to do
}

static void test_inhibit_paths() {
    // Inhibit while starting: the start is stopped in order, with the drive never switched on.
    PowerSequence starting(timings());
    CHECK(starting.request_start(true, kGood, 0));
    starting.tick(100, kGood);
    starting.set_inhibit(true);
    starting.tick(120, kGood);
    CHECK(starting.state() == SeqState::kStopping);
    CHECK(!starting.outputs().drive);
    starting.tick(140, kGood);
    CHECK(outputs_are(starting, true, false, false));
    starting.tick(320, kGood);
    CHECK(starting.state() == SeqState::kOff);

    // Releasing the inhibit during a stop does not bring the transmitter back.
    PowerSequence on(timings());
    bring_on(on, 0);
    on.set_inhibit(true);
    on.tick(200, kGood);
    CHECK(on.state() == SeqState::kStopping);
    on.set_inhibit(false);
    on.tick(220, kGood);
    on.tick(400, kGood);
    CHECK(on.state() == SeqState::kOff);
    CHECK(outputs_are(on, false, false, false));

    // An open interlock outranks the inhibit: the result is a fault, not an ordinary stop.
    PowerSequence both(timings());
    bring_on(both, 0);
    both.set_inhibit(true);
    both.tick(200, kOpenChain);
    CHECK(both.state() == SeqState::kFault);

    // The inhibit does nothing to a sequence that is off.
    PowerSequence off(timings());
    off.set_inhibit(true);
    off.tick(10, kGood);
    CHECK(off.state() == SeqState::kOff);
}

static void test_open_chain_while_stopping_is_not_a_fault() {
    PowerSequence seq(timings());
    bring_on(seq, 0);
    CHECK(seq.request_stop(1000));
    seq.tick(1005, kOpenChain);   // the supply is cut before its hold elapses
    CHECK(outputs_are(seq, true, false, false));
    CHECK(seq.state() == SeqState::kStopping);
    seq.tick(1200, kOpenChain);
    CHECK(seq.state() == SeqState::kOff);
}

static void test_counter_wraparound_at_limits() {
    // The start sits just before the wrap of the counter; every limit is still exact.
    std::uint32_t t0 = 0xFFFFFFF0U;
    PowerSequence seq(timings());
    CHECK(seq.request_start(true, kGood, t0));
    seq.tick(t0 + 99U, kGood);
    CHECK(!seq.outputs().supply);
    seq.tick(t0 + 100U, kGood);
    CHECK(seq.outputs().supply);
    seq.tick(t0 + 149U, kGood);
    CHECK(!seq.outputs().drive);
    seq.tick(t0 + 150U, kGood);
    CHECK(seq.state() == SeqState::kOn);

    // The restart lockout across the wrap.
    std::uint32_t stop_at = 0xFFFFFF00U;
    PowerSequence locked(timings());
    bring_on(locked, stop_at - 1000U);
    stop_fully(locked, stop_at);
    CHECK(!locked.request_start(true, kGood, stop_at + 999U));
    CHECK(locked.request_start(true, kGood, stop_at + 1000U));

    // A fault whose cooling overrun spans the wrap.
    std::uint32_t trip_at = 0xFFFFFF80U;
    PowerSequence tripped(timings());
    bring_on(tripped, trip_at - 300U);
    tripped.tick(trip_at, kOpenChain);
    CHECK(tripped.state() == SeqState::kFault);
    tripped.tick(trip_at + 199U, kOpenChain);
    CHECK(tripped.outputs().cooling);
    tripped.tick(trip_at + 200U, kOpenChain);
    CHECK(!tripped.outputs().cooling);
}

static void test_sequence_config_numbers() {
    SequenceConfig out;
    std::string error;
    const std::string head = "cooling_lead_ms = ";
    const std::string tail =
        "\nsupply_settle_ms = 1\nsupply_hold_ms = 1\ncooling_overrun_ms = 1\nrestart_lockout_ms = 1\n";

    CHECK(nexuswave::parse_sequence_config(head + "4294967295" + tail, out, error));
    CHECK(out.cooling_lead_ms == 4294967295U);
    CHECK(nexuswave::parse_sequence_config(head + "0" + tail, out, error));
    CHECK(out.cooling_lead_ms == 0U);
    CHECK(nexuswave::parse_sequence_config(head + "0000000005" + tail, out, error));
    CHECK(out.cooling_lead_ms == 5U);

    const char* const bad[] = {"4294967296", "9999999999", "99999999999", "00000000005", "-1", "+1", "1.5", "1e3",
                               "1 2",        "0x10",       "abc",         "",            "1,5"};
    for (const char* value : bad) {
        out.cooling_lead_ms = 77;
        CHECK(!nexuswave::parse_sequence_config(head + value + tail, out, error));
        CHECK(error == "line 1: cooling_lead_ms is not a whole number of milliseconds");
        CHECK(out.cooling_lead_ms == 77U);   // the output is untouched by a failed parse
    }
}

static void test_sequence_config_structure() {
    SequenceConfig out;
    std::string error;
    const std::string good =
        "cooling_lead_ms = 5\nsupply_settle_ms = 3\nsupply_hold_ms = 1\ncooling_overrun_ms = 10\nrestart_lockout_ms = 30\n";
    CHECK(nexuswave::parse_sequence_config(good, out, error));
    CHECK(error.empty());

    // Windows line endings and tabs.
    const std::string crlf =
        "cooling_lead_ms = 5\r\nsupply_settle_ms = 3\r\nsupply_hold_ms = 1\r\ncooling_overrun_ms = 10\r\n"
        "restart_lockout_ms\t=\t30\t\r\n";
    CHECK(nexuswave::parse_sequence_config(crlf, out, error));
    CHECK(out.restart_lockout_ms == 30U);

    // Empty text and comment-only text report the first key.
    CHECK(!nexuswave::parse_sequence_config("", out, error));
    CHECK(error == "missing key cooling_lead_ms");
    CHECK(!nexuswave::parse_sequence_config("# a\n\n# b\n", out, error));
    CHECK(error == "missing key cooling_lead_ms");

    // Each key is required.
    const char* const keys[] = {"cooling_lead_ms", "supply_settle_ms", "supply_hold_ms", "cooling_overrun_ms",
                                "restart_lockout_ms"};
    const char* const values[] = {"5", "3", "1", "10", "30"};
    for (int skip = 0; skip < 5; ++skip) {
        std::string text;
        for (int i = 0; i < 5; ++i) {
            if (i != skip) {
                text += std::string(keys[i]) + " = " + values[i] + "\n";
            }
        }
        CHECK(!nexuswave::parse_sequence_config(text, out, error));
        CHECK(error == std::string("missing key ") + keys[skip]);
    }

    // Keys are case sensitive; the first error wins; the line number counts comments and blank lines.
    CHECK(!nexuswave::parse_sequence_config("Cooling_lead_ms = 5\n", out, error));
    CHECK(error == "line 1: unknown key Cooling_lead_ms");
    CHECK(!nexuswave::parse_sequence_config("# c\n\nbogus = 1\ncooling_lead_ms = x\n", out, error));
    CHECK(error == "line 3: unknown key bogus");
    CHECK(!nexuswave::parse_sequence_config(good + "supply_hold_ms = 1\n", out, error));
    CHECK(error == "line 6: repeated key supply_hold_ms");
    CHECK(!nexuswave::parse_sequence_config("cooling_lead_ms 5\n", out, error));
    CHECK(error == "line 1: expected key = value");
    // A trailing comment is not allowed on a value line.
    CHECK(!nexuswave::parse_sequence_config("cooling_lead_ms = 5 # ms\n", out, error));
    CHECK(error == "line 1: cooling_lead_ms is not a whole number of milliseconds");

    // The cooling must outlast the supply hold; equal is allowed; a missing key is reported before this check.
    CHECK(!nexuswave::parse_sequence_config(
        "cooling_lead_ms = 5\nsupply_settle_ms = 3\nsupply_hold_ms = 11\ncooling_overrun_ms = 10\nrestart_lockout_ms = 30\n",
        out, error));
    CHECK(error == "cooling_overrun_ms must not be shorter than supply_hold_ms");
    CHECK(nexuswave::parse_sequence_config(
        "cooling_lead_ms = 5\nsupply_settle_ms = 3\nsupply_hold_ms = 10\ncooling_overrun_ms = 10\nrestart_lockout_ms = 30\n",
        out, error));
    CHECK(!nexuswave::parse_sequence_config("supply_hold_ms = 11\ncooling_overrun_ms = 10\n", out, error));
    CHECK(error == "missing key cooling_lead_ms");

    // A success clears an earlier error.
    CHECK(!nexuswave::parse_sequence_config("", out, error));
    CHECK(!error.empty());
    CHECK(nexuswave::parse_sequence_config(good, out, error));
    CHECK(error.empty());
}

static void test_interlocks_truth_table() {
    for (int bits = 0; bits < 8; ++bits) {
        Interlocks interlocks;
        interlocks.chain_closed = (bits & 1) != 0;
        interlocks.telemetry_fresh = (bits & 2) != 0;
        interlocks.alarm_active = (bits & 4) != 0;
        const bool expected = interlocks.chain_closed && interlocks.telemetry_fresh && !interlocks.alarm_active;
        CHECK(interlocks.ok() == expected);
        // Only one of the eight combinations is good.
        CHECK(interlocks.ok() == (bits == 3));
    }
    CHECK(!Interlocks{}.ok());   // the default is the safe state: nothing is trusted
}

static void test_transmitter_control_failures() {
    TransmitterControl tx;
    CHECK(tx.state() == TxState::kOff);
    CHECK(!tx.request_enable(false, kGood));
    CHECK(!tx.request_enable(true, kOpenChain));
    CHECK(!tx.request_enable(true, kStale));
    CHECK(!tx.request_enable(true, kAlarm));
    CHECK(tx.state() == TxState::kOff);

    // Supervising or disabling while off does nothing, even with bad interlocks.
    tx.supervise(kOpenChain);
    tx.disable();
    CHECK(tx.state() == TxState::kOff);

    CHECK(tx.request_enable(true, kGood));
    CHECK(tx.state() == TxState::kEnabled);
    CHECK(!tx.request_enable(true, kGood));   // already enabled
    CHECK(!tx.reset_fault(true, kGood));      // nothing to reset

    tx.supervise(kGood);
    CHECK(tx.state() == TxState::kEnabled);
    tx.supervise(kStale);
    CHECK(tx.state() == TxState::kFault);

    // The fault is latched: a good chain, a disable or a request does not clear it.
    tx.supervise(kGood);
    tx.disable();
    CHECK(tx.state() == TxState::kFault);
    CHECK(!tx.request_enable(true, kGood));
    CHECK(!tx.reset_fault(false, kGood));
    CHECK(!tx.reset_fault(true, kAlarm));
    CHECK(tx.state() == TxState::kFault);
    CHECK(tx.reset_fault(true, kGood));
    CHECK(tx.state() == TxState::kOff);

    // An ordinary disable goes back to off and allows another enable.
    CHECK(tx.request_enable(true, kGood));
    tx.disable();
    CHECK(tx.state() == TxState::kOff);
    CHECK(tx.request_enable(true, kGood));
}

int main() {
    test_exact_start_boundaries();
    test_zero_delays();
    test_each_refusal_alone();
    test_start_refused_in_every_other_state();
    test_stop_boundaries();
    test_stop_during_start();
    test_restart_lockout_boundary();
    test_trip_while_on();
    test_each_trip_cause();
    test_trip_while_starting_has_no_lockout();
    test_reset_fault_refusals();
    test_inhibit_paths();
    test_open_chain_while_stopping_is_not_a_fault();
    test_counter_wraparound_at_limits();
    test_sequence_config_numbers();
    test_sequence_config_structure();
    test_interlocks_truth_table();
    test_transmitter_control_failures();
    std::printf("%d failure(s)\n", failures);
    return failures == 0 ? 0 : 1;
}
