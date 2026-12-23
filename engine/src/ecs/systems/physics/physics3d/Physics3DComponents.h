//
// Created by XL0002 on 2026/10/15.
//

#ifndef GAMEENGINEQ_PHYSICS3DCOMPONENTS_H
#define GAMEENGINEQ_PHYSICS3DCOMPONENTS_H
#include "box3d/types.h"

struct RigidBody3DComp {
    b3BodyType bodyType;
    float mass;
    float friction;
    float restitution;
    // 其他物理属性
};
#endif //GAMEENGINEQ_PHYSICS3DCOMPONENTS_H
