//
// Created by abc17 on 2026/7/17.
//

#ifndef GAMEENGINE_EVENTSYSTEM_H
#define GAMEENGINE_EVENTSYSTEM_H

#include <any>
#include <cstddef>
#include <functional>
#include <queue>
#include <string>
#include <unordered_map>

struct SubscribeInfo{
    std::string name;
    std::function<void(std::any)> callback;
    // 是否触发一次后取消订阅（在实际投递回调前移除，而非入队时移除）
    bool isOnce = false;
    // 是否跳过一次 consumeEvents：true 时本次 consume 不执行、下一次 consume 执行；
    // false 时下一次 consumeEvents 即执行。默认 true 保持历史兼容，输入等需当帧处理的场景请显式传 false。
    bool nextFrame = true;
    // 优先级：数值越小越先执行；同优先级按订阅先后执行
    int priority = 0;
};

class EventBus {
private:
    struct PendingEvent {
        size_t id;
        std::any param;
        bool deferred; // 来自订阅的 nextFrame 标记，尚未跳过一次 consume
    };

    size_t subscribeId = 0;
    std::unordered_map<size_t, SubscribeInfo> subscribed_events{};
    // 待消费队列：队列元素只存订阅 id 与参数，消费时实时查订阅表，保证 unsubscribe 立即生效
    std::queue<PendingEvent> published_events{};
    EventBus() = default;
public:
    static EventBus& getInstance();

    // 主循环显式调用。每次调用只消费调用前已入队的事件批次，回调内新发布的事件留到后续 consume 处理，避免重入。
    void consumeEvents();

    void publish(const std::string &event_name, std::any param);

    // priority 默认 0；回调不能为空（空回调抛 std::invalid_argument）。
    size_t subscribe(std::string event_name, std::function<void(std::any)> callback,
        bool isOnce = false, bool nextFrame = true, int priority = 0);

    bool unsubscribe(size_t id);
};

class EventUtil {
};

#endif //GAMEENGINE_EVENTSYSTEM_H
