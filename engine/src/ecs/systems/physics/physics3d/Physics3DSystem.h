//
// Created by XL0002 on 2026/10/15.
//

#ifndef GAMEENGINEQ_PHYSICS3DSYSTEM_H
#define GAMEENGINEQ_PHYSICS3DSYSTEM_H
#include <unordered_map>

#include "box3d/id.h"
#include "box3d/math_functions.h"
#include "../../../Entity.h"
#include "../../../System.h"

class Physics3DSystem:ecs::System {
private:
    b3WorldId worldId{};
    std::unordered_map<Entity,b3BodyId> bodyIds;
public:
    void start() override;
    void end() override;
    void update(double deltaTime) override{};
    void fixed_update(double deltaTime) override;
    void draw() override{};
};


#endif //GAMEENGINEQ_PHYSICS3DSYSTEM_H
