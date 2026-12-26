//
// Created by XL0002 on 2026/7/29.
//

#ifndef GAMEENGINE_UTIL_H
#define GAMEENGINE_UTIL_H
#include <algorithm>
#include <optional>

#include "BaseComponents.h"
#include "Scene.h"

namespace ecs{

    static Entity createEntity(Scene* scene) {
        Entity entity = scene->nextEntityId++;
        scene->aliveEntities.insert(entity);
        return entity;
    }
    // 立即销毁：调用瞬间从所有组件表和存活集合中抹除（无延迟队列）。
    // 先后关系完全由调用它的系统在 Scene 中的 *_order 优先级决定；
    // 重复销毁或不存在的 id 安全幂等。销毁后请勿再使用该实体此前取出的组件指针。
    static bool destroyEntity(Scene* scene, Entity entity) {
        const bool wasAlive = scene->aliveEntities.erase(entity) > 0;
        for (auto& [typeIndex, ceMap] : scene->ce_storage) {
            ceMap.erase(entity);
        }
        return wasAlive;
    }
    static bool isEntityAlive(const Scene* scene, Entity entity) {
        return scene->aliveEntities.contains(entity);
    }
    //取引用，可直接修改
    template <typename T>
    static T* getComponentPtr(Scene* scene, const Entity entity) {
        auto typeIt = scene->ce_storage.find(typeid(T));
        if (typeIt == scene->ce_storage.end()) {
            // std::cout<<entity<<"no component:"<<typeid(T).name()<<std::endl;
            return nullptr;
        }

        auto entityIt = typeIt->second.find(entity);
        if (entityIt == typeIt->second.end()) {
            // std::cout<<typeid(T).name()<<"no entity:"<<entity<<std::endl;
            // std::cout<<"（组件里找不到就是实体没有该组件）"<<std::endl;
            return nullptr;
        }
        try {
            return std::any_cast<T>(&entityIt->second);
        } catch (const std::bad_any_cast&  err) {
            std::cerr<<"组件转换失败"<<err.what()<<std::endl;
            return nullptr;
        }
    }
    //复制comp
    template <typename T>
    static bool setComponent(Scene* scene, const Entity entity, T component) {
        scene->aliveEntities.insert(entity);
        scene->ce_storage[typeid(T)][entity] = component;
        return true;
    }
    // 立即移除指定组件（实体本身仍存活）；实体不存在或无此组件时返回 false。
    template <typename T>
    static bool removeComponent(Scene* scene, const Entity entity) {
        const auto typeIt = scene->ce_storage.find(typeid(T));
        if (typeIt == scene->ce_storage.end()) {
            return false;
        }
        return typeIt->second.erase(entity) > 0;
    }
    static std::vector<Entity> getEntities(Scene* scene) {
        std::vector<Entity> result(scene->aliveEntities.begin(), scene->aliveEntities.end());
        std::sort(result.begin(), result.end()); // 按 id 升序返回，保证遍历顺序稳定
        return result;
    }
    template<typename ComponentType>
    static std::vector<Entity> getEntities(Scene* scene) {
        std::unordered_set<Entity> entitySet;
          for (auto& [entity, componentVal] : scene->ce_storage[typeid(ComponentType)]) {
              entitySet.insert(entity);
        }
        return std::vector(entitySet.begin(), entitySet.end());
    }
    //
    template<typename ComponentType>
    static std::vector<Entity> searchEntity(Scene* scene) {
        std::vector<Entity> entities;
        for (const auto& [entity, component] : scene->ce_storage[typeid(ComponentType)]) {
            entities.push_back(entity);
        }
        return entities;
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
