#include "TestFramework.h"

#include "core/EventBus.h"

#include <any>
#include <functional>
#include <stdexcept>
#include <string>
#include <vector>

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

// ---- 回归测试：顺序、取消订阅、once 生命周期与防重入 ----

TEST_CASE("core/event-bus delivers subscribers in subscription order") {
    auto& bus = EventBus::getInstance();
    constexpr int kBatch = 64;
    bool sawOutOfOrder = false;
    // 模拟长期运行（不断订阅/退订使内部 id 增长）：桶号 = id % bucket_count 回绕后遍历顺序不再等于订阅顺序。
    // 200 轮足以让块起点跨过固定桶数的任意回绕窗口；保序实现每一轮都必须严格输出 0..kBatch-1。
    for (int round = 0; round < 200 && !sawOutOfOrder; ++round) {
        std::vector<int> order;
        std::vector<size_t> ids;
        for (int i = 0; i < kBatch; ++i) {
            ids.push_back(bus.subscribe("test.event.regress.order", [&, i](std::any) {
                order.push_back(i);
            }, false, false));
        }
        bus.publish("test.event.regress.order", nullptr);
        bus.consumeEvents();
        for (size_t id : ids) bus.unsubscribe(id);

        CHECK_EQ(order.size(), static_cast<size_t>(kBatch));
        for (int i = 0; i < kBatch; ++i) {
            if (order[static_cast<size_t>(i)] != i) {
                sawOutOfOrder = true;
                break;
            }
        }
    }
    CHECK_FALSE(sawOutOfOrder);
}

TEST_CASE("core/event-bus skips queued events after unsubscribe before consume") {
    auto& bus = EventBus::getInstance();
    int calls = 0;
    const auto id = bus.subscribe("test.event.regress.unsub-queued", [&](std::any) {
        ++calls;
    }, false, false);

    bus.publish("test.event.regress.unsub-queued", nullptr);
    CHECK_TRUE(bus.unsubscribe(id));
    bus.consumeEvents();
    CHECK_EQ(calls, 0);
}

TEST_CASE("core/event-bus honors unsubscribe issued inside an earlier callback") {
    auto& bus = EventBus::getInstance();
    int aCalls = 0;
    int bCalls = 0;
    size_t laterId = 0;
    const auto firstId = bus.subscribe("test.event.regress.unsub-in-callback", [&](std::any) {
        ++aCalls;
        bus.unsubscribe(laterId);
    }, false, false);
    laterId = bus.subscribe("test.event.regress.unsub-in-callback", [&](std::any) {
        ++bCalls;
    }, false, false);

    bus.publish("test.event.regress.unsub-in-callback", nullptr);
    bus.consumeEvents();

    bus.unsubscribe(firstId);
    bus.unsubscribe(laterId);
    CHECK_EQ(aCalls, 1);
    CHECK_EQ(bCalls, 0);
}

TEST_CASE("core/event-bus keeps once subscription alive until it actually fires") {
    auto& bus = EventBus::getInstance();
    int calls = 0;
    const auto id = bus.subscribe("test.event.regress.once-pending", [&](std::any) {
        ++calls;
    }, true, false);

    bus.publish("test.event.regress.once-pending", nullptr);
    // once 在真正投递前仍是有效订阅，应能正常取消
    CHECK_TRUE(bus.unsubscribe(id));
    bus.consumeEvents();
    CHECK_EQ(calls, 0);
}

TEST_CASE("core/event-bus does not reenter delivery for events published inside callbacks") {
    auto& bus = EventBus::getInstance();
    int outerCalls = 0;
    int innerCalls = 0;
    const auto innerId = bus.subscribe("test.event.regress.reenter.inner", [&](std::any) {
        ++innerCalls;
    }, false, false);
    const auto outerId = bus.subscribe("test.event.regress.reenter.outer", [&](std::any) {
        ++outerCalls;
        bus.publish("test.event.regress.reenter.inner", nullptr);
    }, false, false);

    bus.publish("test.event.regress.reenter.outer", nullptr);
    bus.consumeEvents();
    CHECK_EQ(outerCalls, 1);
    CHECK_EQ(innerCalls, 0); // 本轮只消费开始时已在队列里的事件，不嵌套执行回调中新发的事件

    bus.consumeEvents();
    CHECK_EQ(innerCalls, 1);

    bus.unsubscribe(innerId);
    bus.unsubscribe(outerId);
}

TEST_CASE("core/event-bus executes smaller priority first and preserves order within same priority") {
    auto& bus = EventBus::getInstance();
    std::vector<int> order;
    const auto idA = bus.subscribe("test.event.regress.priority", [&](std::any) { order.push_back(10); }, false, false, 10);
    const auto idC = bus.subscribe("test.event.regress.priority", [&](std::any) { order.push_back(2); }, false, false, -5);
    const auto idB = bus.subscribe("test.event.regress.priority", [&](std::any) { order.push_back(20); }, false, false, 0);
    const auto idD = bus.subscribe("test.event.regress.priority", [&](std::any) { order.push_back(21); }, false, false, 0);

    bus.publish("test.event.regress.priority", nullptr);
    bus.consumeEvents();

    bus.unsubscribe(idA);
    bus.unsubscribe(idB);
    bus.unsubscribe(idC);
    bus.unsubscribe(idD);

    CHECK_EQ(order.size(), static_cast<size_t>(4));
    CHECK_EQ(order[0], 2);
    CHECK_EQ(order[1], 20);
    CHECK_EQ(order[2], 21);
    CHECK_EQ(order[3], 10);
}

TEST_CASE("core/event-bus once callback republishing same event still fires only once") {
    auto& bus = EventBus::getInstance();
    int calls = 0;
    const auto id = bus.subscribe("test.event.regress.once-self-publish", [&](std::any) {
        ++calls;
        bus.publish("test.event.regress.once-self-publish", nullptr);
    }, true, false);

    bus.publish("test.event.regress.once-self-publish", nullptr);
    bus.consumeEvents();
    bus.consumeEvents();
    CHECK_EQ(calls, 1);
    bus.unsubscribe(id);
}

TEST_CASE("core/event-bus rejects an empty callback") {
    auto& bus = EventBus::getInstance();
    CHECK_THROWS_AS(bus.subscribe("test.event.regress.empty-cb", nullptr), std::invalid_argument);
}
