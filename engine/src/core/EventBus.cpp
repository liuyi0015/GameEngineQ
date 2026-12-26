//
// Created by abc17 on 2026/7/17.
//

#include "EventBus.h"

#include <algorithm>
#include <stdexcept>
#include <utility>
#include <vector>

namespace {
    // 保持严格 FIFO：把 deferred 队列拼到普通队列前面，不逐个 push 拷贝大对象
    template <typename T>
    void appendQueue(std::queue<T>& dst, std::queue<T>& src) {
        while (!src.empty()) {
            dst.push(std::move(src.front()));
            src.pop();
        }
    }
}

EventBus& EventBus::getInstance() {
    static EventBus instance;
    return instance;
}

void EventBus::consumeEvents() {
    // 1. 只取本次 consume 开始时已在队列里的事件；回调中新 publish 的事件进入新的成员队列，本轮绝不执行。
    std::queue<PendingEvent> batch;
    batch.swap(published_events);

    // 2. 下一轮立即执行的事件（本轮 deferred 项去掉延迟标记，更早入队故排在回调新发事件之前）
    std::queue<PendingEvent> nextImmediateEvents;

    while (!batch.empty()) {
        PendingEvent event = std::move(batch.front());
        batch.pop();

        if (event.deferred) {
            event.deferred = false;
            nextImmediateEvents.push(std::move(event));
            continue;
        }

        // 3. 消费时实时查订阅表：已 unsubscribe（或已被前面的 once 消费掉）的事件直接跳过
        auto it = subscribed_events.find(event.id);
        if (it == subscribed_events.end()) {
            continue;
        }

        // once 在回调前移除：即使回调内部再次 publish 同名事件或抛异常，也不会重复触发
        if (it->second.isOnce) {
            std::function<void(std::any)> callback = std::move(it->second.callback);
            subscribed_events.erase(it);
            callback(std::move(event.param));
        } else {
            // 拷贝 std::function，防止回调内部 unsubscribe 自身导致正在调用的函数对象被析构
            std::function<void(std::any)> callback = it->second.callback;
            callback(std::move(event.param));
        }
    }

    // 回调中新发布的事件在 published_events 里，排在先发布的 deferred 事件之后
    std::queue<PendingEvent> merged;
    appendQueue(merged, nextImmediateEvents);
    appendQueue(merged, published_events);
    published_events = std::move(merged);
}

void EventBus::publish(const std::string& event_name, std::any param) {
    // 收集匹配的订阅（只存 id 引用顺序信息），不修改订阅表本身
    std::vector<std::pair<size_t, const SubscribeInfo*>> matched;
    for (const auto& [id, info] : subscribed_events) {
        if (info.name == event_name) {
            matched.emplace_back(id, &info);
        }
    }

    // 显式顺序：priority 小者在前，同 priority 按订阅先后（id 升序），不受 unordered_map 遍历顺序影响
    std::sort(matched.begin(), matched.end(), [](const auto& a, const auto& b) {
        if (a.second->priority != b.second->priority) {
            return a.second->priority < b.second->priority;
        }
        return a.first < b.first;
    });

    for (const auto& [id, info] : matched) {
        published_events.push(PendingEvent{ id, param, info->nextFrame });
    }
}

size_t EventBus::subscribe(std::string event_name, std::function<void(std::any)> callback,
    bool isOnce, bool nextFrame, int priority) {
    if (!callback) {
        throw std::invalid_argument("EventBus::subscribe callback must not be empty");
    }
    SubscribeInfo info;
    info.name = std::move(event_name);
    info.callback = std::move(callback);
    info.isOnce = isOnce;
    info.nextFrame = nextFrame;
    info.priority = priority;

    const size_t id = subscribeId++;
    subscribed_events.emplace(id, std::move(info));
    return id;
}

bool EventBus::unsubscribe(const size_t id) {
    const auto it = subscribed_events.find(id);
    if (it == subscribed_events.end()) {
        return false;
    }
    subscribed_events.erase(it);
    return true;
}
