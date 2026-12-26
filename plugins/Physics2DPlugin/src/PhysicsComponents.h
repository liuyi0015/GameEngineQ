//
// 2D 刚体组件（Physics2DPlugin 插件拥有；第三方 box2d 类型仅随本插件头文件出现，核心不再依赖）。
//

#ifndef GAMEENGINE_PHYSICSCOMPONENTS_H
#define GAMEENGINE_PHYSICSCOMPONENTS_H
#include "box2d/types.h"

struct RigidBody2DComp {
    b2BodyType type = b2_dynamicBody;
};
#endif //GAMEENGINE_PHYSICSCOMPONENTS_H
