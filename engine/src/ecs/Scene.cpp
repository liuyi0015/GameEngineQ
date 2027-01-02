//
// Created by XL0002 on 2026/7/15.
//

#include "Scene.h"

#include <algorithm>
#include <unordered_set>

struct SystemComparer{
    bool operator()(const SystemOrder& a, const SystemOrder& b) const {
        return a.second < b.second;
    }
};
ecs::Scene::~Scene() {
    end();
    for (auto& entry : componentPools) {
        delete entry.pool;
        entry.pool = nullptr;
    }
    componentPools.clear();
}
void ecs::Scene::sortSystems() {
    std::sort(system_start_orders.begin(), system_start_orders.end(), SystemComparer());
    std::sort(system_end_orders.begin(), system_end_orders.end(), SystemComparer());
    std::sort(system_fixed_update_orders.begin(), system_fixed_update_orders.end(), SystemComparer());
    std::sort(system_update_orders.begin(), system_update_orders.end(), SystemComparer());
    std::sort(system_draw_orders.begin(), system_draw_orders.end(), SystemComparer());
}

void ecs::Scene::init() {
    start();
}
void ecs::Scene::start(){
    if (m_started) {
        return;
    }
    sortSystems();
    // 共享 System 可能被多个 Scene 注册：激活前必须先把自己的 scene 指针指回 this，
    // 保证随后各 System 的 start() 以及之后的 update/draw 访问的是当前活跃场景的数据。
    for (auto [id,system]:systemIds) {
        if (system != nullptr) {
            system->scene=this;
        }
    }
    for (const auto& systemOrder:system_start_orders) {
        auto system=systemIds[systemOrder.first];
        if (system != nullptr) {
            system->start();
        }
    }
    m_started = true;
}
void ecs::Scene::end() {
    if (!m_started) {
        return;
    }
    std::sort(system_end_orders.begin(), system_end_orders.end(), SystemComparer());
    std::unordered_set<System*> ended;
    for (const auto& systemOrder:system_end_orders) {
        const auto it = systemIds.find(systemOrder.first);
        if (it == systemIds.end() || it->second == nullptr) {
            continue;
        }
        // 同一 System 被重复注册时也只 end 一次
        if (ended.insert(it->second).second) {
            it->second->end();
        }
    }
    m_started = false;
}
void ecs::Scene::fixed_update(double deltaTime) {
    for (const auto& systemOrder:system_fixed_update_orders) {
        auto system=systemIds[systemOrder.first];
        system->fixed_update(deltaTime);
    }
}
void ecs::Scene::update(double deltaTime){
    for (const auto& systemOrder:system_update_orders) {
        auto system=systemIds[systemOrder.first];
        system->update(deltaTime);
    }
}
void ecs::Scene::draw() {
    for (const auto& systemOrder:system_draw_orders) {
        auto system=systemIds[systemOrder.first];
        system->draw();
    }
}