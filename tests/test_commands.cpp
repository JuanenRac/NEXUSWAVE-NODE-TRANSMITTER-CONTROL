// NEXUSWAVE-NODE-TRANSMITTER-CONTROL - tests of the orders: ACK, NACK, expiry, repeats and the end of each order.
// Copyright (C) 2026 JuanenRac (Electro Hobby 3D) <electrohobby3d@gmail.com>. GPL-3.0-or-later.

#include <cstdio>
#include <string>

#include "../core/commands.hpp"

static int failures = 0;
#define CHECK(condition) \
    do { \
        if (!(condition)) { \
            std::printf("FAIL line %d: %s\n", __LINE__, #condition); \
            ++failures; \
        } \
    } while (false)

using nexuswave::Answer;
using nexuswave::CommandHandler;
using nexuswave::Interlocks;
using nexuswave::Order;
using nexuswave::PowerSequence;
using nexuswave::Result;
using nexuswave::SeqState;
using nexuswave::SequenceConfig;

static const SequenceConfig kConfig{10, 10, 10, 20, 100};
static const Interlocks kGood{true, true, false};
static const Interlocks kOpen{false, true, false};

static Order order(const char* id, const char* name) { return Order{id, name, 1000}; }

static void test_start_and_stop() {
    PowerSequence sequence(kConfig);
    CommandHandler handler(sequence, true);
    Answer answer = handler.handle(order("a", "transmitter.start"), 0, 0, kGood);
    CHECK(answer.result == Result::kAck);
    CHECK(!handler.progress());
    sequence.tick(10, kGood);
    sequence.tick(20, kGood);
    auto end = handler.progress();
    CHECK(end && end->result == Result::kDone && end->request_id == "a");
    CHECK(!handler.progress());
    // A repeated request is answered as before and does nothing.
    CHECK(handler.handle(order("a", "transmitter.start"), 0, 30, kGood).result == Result::kAck);
    CHECK(sequence.state() == SeqState::kOn);
    CHECK(handler.handle(order("r", "restart"), 0, 30, kGood).reason == "transmitter_not_off");
    CHECK(handler.handle(order("b", "transmitter.stop"), 0, 40, kGood).result == Result::kAck);
    sequence.tick(60, kGood);
    end = handler.progress();
    CHECK(end && end->result == Result::kDone && end->request_id == "b");
    CHECK(handler.handle(order("c", "transmitter.stop"), 0, 70, kGood).reason == "already_off");
    CHECK(handler.handle(order("d", "restart"), 0, 70, kGood).result == Result::kAck);
}

static void test_refusals() {
    PowerSequence sequence(kConfig);
    CommandHandler remote_off(sequence, false);
    CHECK(remote_off.handle(order("a", "transmitter.start"), 0, 0, kGood).reason == "remote_control_off");
    CHECK(sequence.state() == SeqState::kOff);
    CommandHandler handler(sequence, true);
    CHECK(handler.handle(order("b", "transmitter.start"), 1000, 0, kGood).reason == "expired");
    CHECK(handler.handle(order("c", "transmitter.start"), 0, 0, kOpen).reason == "refused");
    CHECK(handler.handle(order("d", "format"), 0, 0, kGood).reason == "unknown_order");
    CHECK(handler.handle(order("", "identify"), 0, 0, kGood).result == Result::kNack);
    CHECK(handler.handle(order("e", "identify"), 0, 0, kGood).result == Result::kDone);
    sequence.set_inhibit(true);
    CHECK(handler.handle(order("f", "transmitter.start"), 0, 0, kGood).reason == "refused");
    CHECK(sequence.state() == SeqState::kOff);
}

static void test_fault_and_stop_during_start() {
    PowerSequence sequence(kConfig);
    CommandHandler handler(sequence, true);
    CHECK(handler.handle(order("a", "transmitter.start"), 0, 0, kGood).result == Result::kAck);
    sequence.tick(5, kOpen);
    auto end = handler.progress();
    CHECK(end && end->result == Result::kFailed && end->reason == "fault");

    PowerSequence other(kConfig);
    CommandHandler second(other, true);
    CHECK(second.handle(order("b", "transmitter.start"), 0, 0, kGood).result == Result::kAck);
    CHECK(other.request_stop(5));
    end = second.progress();
    CHECK(end && end->result == Result::kFailed && end->reason == "stopped");
}

static void test_message() {
    CHECK(nexuswave::result_message("tx-1", Answer{"r1", Result::kNack, "expired"}, 5) ==
          "{\"schema_version\":\"0.0.1\",\"msg_type\":\"node.command.result\",\"msg_id\":\"r1-nack\",\"timestamp_ms\":5,"
          "\"source\":\"tx-1\",\"correlation_id\":\"r1\",\"result\":\"nack\",\"payload\":{\"request_id\":\"r1\","
          "\"reason\":\"expired\"}}");
    CHECK(nexuswave::result_message("tx-1", Answer{"r\"1", Result::kAck, ""}, 5).empty());
}

int main() {
    test_start_and_stop();
    test_refusals();
    test_fault_and_stop_during_start();
    test_message();
    std::printf("%d failure(s)\n", failures);
    return failures == 0 ? 0 : 1;
}
