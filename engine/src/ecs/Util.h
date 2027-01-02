//
// Created by XL0002 on 2026/7/29.
//

#ifndef GAMEENGINE_UTIL_H
#define GAMEENGINE_UTIL_H
#include <algorithm>
#include <optional>

#include "Scene.h"

namespace ecs{

    static Entity createEntity(Scene* scene) {
        return scene->aliveEntities.create();
    }
    // 立即销毁：调用瞬间从所有组件池和存活实体表中抹除（无延迟队列）。
    // 先后关系完全由调用它的系统在 Scene 中的 *_order 优先级决定；
    // 重复销毁或不存在的 id 安全幂等。销毁后的 ID 会进入空闲回收栈。
    static bool destroyEntity(Scene* scene, const Entity entity) {
        const bool wasAlive = scene->aliveEntities.destroy(entity);
        for (auto& entry : scene->componentPools) {
            entry.pool->remove(entity);
        }
        return wasAlive;
    }
    static bool isEntityAlive(const Scene* scene, const Entity entity) {
        return scene->aliveEntities.contains(entity);
    }
    //取引用，可直接修改
    template <typename T>
    static T* getComponentPtr(Scene* scene, const Entity entity) {
        auto* pool = scene->findComponentPool<T>();
        return pool == nullptr ? nullptr : pool->get(entity);
    }
    //复制comp
    template <typename T>
    static bool setComponent(Scene* scene, const Entity entity, T component) {
        scene->aliveEntities.ensureAlive(entity);
        scene->getOrCreateComponentPool<T>().set(entity, std::move(component));
        return true;
    }
    // 立即移除指定组件（实体本身仍存活）；实体不存在或无此组件时返回 false。
    template <typename T>
    static bool removeComponent(Scene* scene, const Entity entity) {
        auto* pool = scene->findComponentPool<T>();
        return pool != nullptr && pool->remove(entity);
    }
    static std::vector<Entity> getEntities(Scene* scene) {
        std::vector<Entity> result(scene->aliveEntities.begin(), scene->aliveEntities.end());
        std::sort(result.begin(), result.end()); // 按 id 升序返回，保证遍历顺序稳定
        return result;
    }
    template<typename ComponentType>
    static std::vector<Entity> getEntities(Scene* scene) {
        const auto* pool = scene->findComponentPool<ComponentType>();
        return pool == nullptr ? std::vector<Entity>{} : pool->entities;
    }
    //
    template<typename ComponentType>
    static std::vector<Entity> searchEntity(Scene* scene) {
        return getEntities<ComponentType>(scene);
    }

    struct ExecutionOrders {
        int start_order=0;
        int end_order=0;
        int update_order=0;
        int fixed_update_order=0;
        int draw_order=0;
    };
    static SystemId addSystem(Scene* scene, System* system, const ExecutionOrders& orders) {
        SystemId si=scene->nextSystemId++;
        scene->systemIds[si]=system;
        scene->system_start_orders.push_back({si, orders.start_order});
        scene->system_end_orders.push_back({si,orders.end_order});
        scene->system_update_orders.push_back({si, orders.update_order});
        scene->system_fixed_update_orders.push_back({si, orders.fixed_update_order});
        scene->system_draw_orders.push_back({si, orders.draw_order});

        system->scene=scene;
        return si;
    }
    static System* getSystemById(Scene* scene, const SystemId& systemId) {
        return scene->systemIds[systemId];
    }
}

#endif //GAMEENGINE_UTIL_H
