#include "TestFramework.h"

#include "core/EventBus.h"

#include <any>
#include <functional>
#include <string>

TEST_CASE("core/event-bus delivers an immediate event with its payload") {
    auto& bus = EventBus::getInstance();
    int received = 0;
    bus.subscribe("test.event.immediate", [&](const std::any& payload) {
        received = std::any_cast<int>(payload);
    }, false, false);

    bus.publish("test.event.immediate", 42);
    CHECK_EQ(received, 0);
    bus.consumeEvents();
    CHECK_EQ(received, 42);
}

TEST_CASE("core/event-bus delays a next-frame event exactly one consume") {
    auto& bus = EventBus::getInstance();
    int calls = 0;
    bus.subscribe("test.event.deferred", [&](std::any) {
        ++calls;
    }, false, true);

    bus.publish("test.event.deferred", nullptr);
    bus.consumeEvents();
    CHECK_EQ(calls, 0);
    bus.consumeEvents();
    CHECK_EQ(calls, 1);
}

TEST_CASE("core/event-bus removes a one-shot subscription after publication") {
    auto& bus = EventBus::getInstance();
    int calls = 0;
    bus.subscribe("test.event.once", [&](std::any) {
        ++calls;
    }, true, false);

    bus.publish("test.event.once", nullptr);
    bus.publish("test.event.once", nullptr);
    bus.consumeEvents();
    CHECK_EQ(calls, 1);
}

TEST_CASE("core/event-bus can cancel a subscription") {
    auto& bus = EventBus::getInstance();
    int calls = 0;
    const auto id = bus.subscribe("test.event.unsubscribe", [&](std::any) {
        ++calls;
    }, false, false);

    CHECK_TRUE(bus.unsubscribe(id));
    CHECK_FALSE(bus.unsubscribe(id));
    bus.publish("test.event.unsubscribe", nullptr);
    bus.consumeEvents();
    CHECK_EQ(calls, 0);
}

TEST_CASE("core/event-bus supports mutable pointer payloads") {
    auto& bus = EventBus::getInstance();
    std::string value = "param";
    bus.subscribe("test.event.pointer-payload", [](const std::any& payload) {
        auto* text = std::any_cast<std::string*>(payload);
        CHECK_TRUE(text != nullptr);
        *text = "changed " + *text;
    }, false, false);

    bus.publish("test.event.pointer-payload", &value);
    bus.consumeEvents();
    CHECK_EQ(value, "changed param");
}

TEST_CASE("core/event-bus passes null pointer payloads to subscribers") {
    auto& bus = EventBus::getInstance();
    bool called = false;
    bus.subscribe("test.event.null-pointer-payload", [&](const std::any& payload) {
        called = true;
        CHECK_EQ(std::any_cast<std::string*>(payload), nullptr);
    }, false, false);

    std::string* value = nullptr;
    bus.publish("test.event.null-pointer-payload", value);
    bus.consumeEvents();
    CHECK_TRUE(called);
}

TEST_CASE("core/event-bus supports reference_wrapper payloads") {
    auto& bus = EventBus::getInstance();
    bus.subscribe("test.event.reference-payload", [](const std::any& payload) {
        auto& text = std::any_cast<std::reference_wrapper<std::string>>(payload).get();
        text = "changed " + text;
    }, false, false);

    std::string value = "param";
    bus.publish("test.event.reference-payload", std::ref(value));
    bus.consumeEvents();
    CHECK_EQ(value, "changed param");
}

TEST_CASE("core/event-bus delays one-shot events when nextFrame is default") {
    auto& bus = EventBus::getInstance();
    int calls = 0;
    bus.subscribe("test.event.default-delayed-once", [&](std::any) {
        ++calls;
    }, true);

    bus.publish("test.event.default-delayed-once", nullptr);
    bus.publish("test.event.default-delayed-once", nullptr);
    bus.consumeEvents();
    CHECK_EQ(calls, 0);
    bus.consumeEvents();
    CHECK_EQ(calls, 1);
    bus.consumeEvents();
    CHECK_EQ(calls, 1);
}
