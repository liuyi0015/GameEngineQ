//
// Created by XL0002 on 2026/7/15.
//

#ifndef OPENVISUALNOVEL_SCENE_H
#define OPENVISUALNOVEL_SCENE_H
#include <algorithm>
#include <any>
#include <cstddef>
#include <cstdint>
#include <iostream>
#include <limits>
#include <memory>
#include <typeindex>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

#include "Entity.h"
#include "System.h"
#include "SDL3/SDL_render.h"
using SystemId=size_t;
using WorldId=size_t;
using SystemOrder=std::pair<SystemId,int>;
namespace ecs {
    // 实体表不使用哈希容器：实体 ID 直接索引 positions，positions 再指向连续存活的实体数组。
    // 销毁实体采用末尾交换删除；空闲 ID 放入回收栈，create() 优先复用。
    class EntityRegistry {
    public:
        using ConstIterator = std::vector<Entity>::const_iterator;
        Entity nextEntityId = 0;

        Entity create() {
            Entity entity;
            if (freeEntityIds.empty()) {
                entity = nextEntityId++;
            } else {
                entity = freeEntityIds.back();
                freeEntityIds.pop_back();
            }
            activate(entity);
            return entity;
        }

        bool destroy(const Entity entity) {
            if (!contains(entity)) {
                return false;
            }
            const size_t index = positions[entity];
            const size_t lastIndex = denseEntities.size() - 1;
            const Entity lastEntity = denseEntities[lastIndex];
            if (index != lastIndex) {
                denseEntities[index] = lastEntity;
                positions[lastEntity] = index;
            }
            denseEntities.pop_back();
            positions[entity] = npos;
            freeEntityIds.push_back(entity);
            return true;
        }

        // 兼容旧 setComponent 语义：向尚未存活的实体写组件时，会先把实体标为存活。
        void ensureAlive(const Entity entity) {
            if (contains(entity)) {
                return;
            }
            const auto freeIt = std::find(freeEntityIds.begin(), freeEntityIds.end(), entity);
            if (freeIt != freeEntityIds.end()) {
                freeEntityIds.erase(freeIt);
            }
            activate(entity);
        }

        [[nodiscard]] bool contains(const Entity entity) const {
            return entity < positions.size() && positions[entity] != npos;
        }
        [[nodiscard]] size_t size() const { return denseEntities.size(); }
        [[nodiscard]] ConstIterator begin() const { return denseEntities.begin(); }
        [[nodiscard]] ConstIterator end() const { return denseEntities.end(); }

    private:
        static constexpr size_t npos = std::numeric_limits<size_t>::max();
        std::vector<size_t> positions;
        std::vector<Entity> denseEntities;
        std::vector<Entity> freeEntityIds;

        void activate(const Entity entity) {
            if (entity >= nextEntityId) {
                nextEntityId = entity + 1;
            }
            if (entity >= positions.size()) {
                positions.resize(static_cast<size_t>(entity) + 1, npos);
            }
            positions[entity] = denseEntities.size();
            denseEntities.push_back(entity);
        }
    };

    class IComponentPool {
    public:
        virtual ~IComponentPool() = default;
        virtual bool remove(Entity entity) = 0;
        [[nodiscard]] virtual size_t size() const = 0;
    };

    // Sparse-set 组件池：组件与对应实体紧密排列，sparse 以实体 ID 直接索引 dense 下标。
    // 删除同样采用末尾交换；组件指针稳定性沿用本轮约定，不作额外保证。
    template<typename T>
    class ComponentPool final : public IComponentPool {
    public:
        std::vector<T> dense;
        std::vector<Entity> entities;
        std::vector<uint32_t> sparse;

        T* get(const Entity entity) {
            if (entity >= sparse.size()) {
                return nullptr;
            }
            const uint32_t index = sparse[entity];
            return index == npos ? nullptr : &dense[index];
        }

        const T* get(const Entity entity) const {
            if (entity >= sparse.size()) {
                return nullptr;
            }
            const uint32_t index = sparse[entity];
            return index == npos ? nullptr : &dense[index];
        }

        void set(const Entity entity, T component) {
            if (T* current = get(entity)) {
                *current = std::move(component);
                return;
            }
            if (entity >= sparse.size()) {
                sparse.resize(static_cast<size_t>(entity) + 1, npos);
            }
            sparse[entity] = static_cast<uint32_t>(dense.size());
            entities.push_back(entity);
            dense.push_back(std::move(component));
        }

        bool remove(const Entity entity) override {
            if (entity >= sparse.size()) {
                return false;
            }
            const uint32_t index = sparse[entity];
            if (index == npos) {
                return false;
            }
            const uint32_t lastIndex = static_cast<uint32_t>(dense.size() - 1);
            const Entity lastEntity = entities[lastIndex];
            if (index != lastIndex) {
                dense[index] = std::move(dense[lastIndex]);
                entities[index] = lastEntity;
                sparse[lastEntity] = index;
            }
            dense.pop_back();
            entities.pop_back();
            sparse[entity] = npos;
            return true;
        }

        [[nodiscard]] size_t size() const override { return dense.size(); }

    private:
        static constexpr uint32_t npos = std::numeric_limits<uint32_t>::max();
    };

    class Scene {
    public:
        ~Scene();
        Scene() = default;
        Scene(const Scene&) = delete;
        Scene& operator=(const Scene&) = delete;

        // init 等价于排序并 start（兼容旧调用）；SceneManager 切换场景时直接调 start/end 即可。
        void init();

        // 激活场景：幂等；每次激活前重新排序并把本场景所有 System 的 scene 指针重指到本场景（支持跨场景共享 System）。
        void start();

        void fixed_update(double deltaTime);

        void update(double deltaTime);

        void draw();

        // 卸载场景：按 end_order 调用一次 System::end（仅对已 start 的场景生效，幂等）。
        // Scene 不拥有 System 指针（调用方可能是栈对象或跨场景共享），只调用 end 不 delete。
        void end();

        SystemId nextSystemId = 0;
        WorldId nextWorldId = 0;
        EntityRegistry aliveEntities;

        struct ComponentPoolEntry {
            std::type_index type;
            IComponentPool* pool;
        };
        // 按 type_index 排序的连续池表；池对象由 Scene 创建并在析构时统一 delete。
        std::vector<ComponentPoolEntry> componentPools;

        template<typename T>
        ComponentPool<T>* findComponentPool() {
            const auto type = std::type_index(typeid(T));
            const auto it = lowerBound(type);
            if (it == componentPools.end() || it->type != type) {
                return nullptr;
            }
            return static_cast<ComponentPool<T>*>(it->pool);
        }

        template<typename T>
        const ComponentPool<T>* findComponentPool() const {
            const auto type = std::type_index(typeid(T));
            const auto it = std::lower_bound(componentPools.begin(), componentPools.end(), type,
                [](const ComponentPoolEntry& entry, const std::type_index& value) {
                    return entry.type < value;
                });
            if (it == componentPools.end() || it->type != type) {
                return nullptr;
            }
            return static_cast<const ComponentPool<T>*>(it->pool);
        }

        template<typename T>
        ComponentPool<T>& getOrCreateComponentPool() {
            const auto type = std::type_index(typeid(T));
            auto it = lowerBound(type);
            if (it != componentPools.end() && it->type == type) {
                return *static_cast<ComponentPool<T>*>(it->pool);
            }
            auto* pool = new ComponentPool<T>();
            componentPools.insert(it, ComponentPoolEntry{type, pool});
            return *pool;
        }

        std::unordered_map<SystemId,ecs::System*> systemIds;

        std::vector<SystemOrder> system_start_orders;
        std::vector<SystemOrder> system_end_orders;
        std::vector<SystemOrder> system_update_orders;
        std::vector<SystemOrder> system_fixed_update_orders;
        std::vector<SystemOrder> system_draw_orders;

    private:
        using PoolIterator = std::vector<ComponentPoolEntry>::iterator;
        PoolIterator lowerBound(const std::type_index& type) {
            return std::lower_bound(componentPools.begin(), componentPools.end(), type,
                [](const ComponentPoolEntry& entry, const std::type_index& value) {
                    return entry.type < value;
                });
        }
        void sortSystems();
        bool m_started = false;
    };

}

#endif //OPENVISUALNOVEL_SCENE_H
