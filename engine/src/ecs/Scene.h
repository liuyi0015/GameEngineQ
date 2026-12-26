//
// Created by XL0002 on 2026/7/15.
//

#ifndef OPENVISUALNOVEL_SCENE_H
#define OPENVISUALNOVEL_SCENE_H
#include <any>
#include <iostream>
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
    class Scene {
    public:
        ~Scene();

        void init();

        void start();

        void fixed_update(double deltaTime);

        void update(double deltaTime);

        void draw();

        // 卸载场景：按 end_order 调用一次 System::end（仅对已 start 的场景生效，幂等）。
        // Scene 不拥有 System 指针（调用方可能是栈对象或跨场景共享），只调用 end 不 delete。
        void end();

        Entity nextEntityId = 0;
        SystemId nextSystemId = 0;
        WorldId nextWorldId = 0;
        std::unordered_map<std::type_index,std::unordered_map<Entity,std::any>> ce_storage;
        // 当前存活的实体集合：保证刚 createEntity 还没挂组件的实体也能被识别，destroyEntity 立即从这里移除。
        std::unordered_set<Entity> aliveEntities;
        // std::unordered_map<Entity,std::any>ec_storage;//反向索引加速查询实体有哪些组件

        std::unordered_map<SystemId,ecs::System*> systemIds;

        std::vector<SystemOrder> system_start_orders;
        std::vector<SystemOrder> system_end_orders;
        std::vector<SystemOrder> system_update_orders;
        std::vector<SystemOrder> system_fixed_update_orders;
        std::vector<SystemOrder> system_draw_orders;

    private:
        bool m_started = false;
    };

}

#endif //OPENVISUALNOVEL_SCENE_H
