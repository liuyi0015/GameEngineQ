//
// 3D 刚体组件（Physics3DPlugin 插件拥有）。
//

#ifndef GAMEENGINEQ_PHYSICS3DCOMPONENTS_H
#define GAMEENGINEQ_PHYSICS3DCOMPONENTS_H
#include "box3d/types.h"

struct RigidBody3DComp {
    b3BodyType bodyType = b3_dynamicBody;
    float mass = 1.0f;
    float friction = 0.3f;
    float restitution = 0.0f;
    float radius = 50.0f; // 默认碰撞球半径（替代原先顶点数为 0 的空网格）
};
#endif //GAMEENGINEQ_PHYSICS3DCOMPONENTS_H
