//
// 3D 刚体组件（Physics3DPlugin 插件拥有，基于 box3d）。
// 单位尺度为米（m）/ 千克（kg）/ 秒（s），配合引擎 Y-up 世界坐标。
//

#ifndef GAMEENGINEQ_PHYSICS3DCOMPONENTS_H
#define GAMEENGINEQ_PHYSICS3DCOMPONENTS_H

#include "box3d/types.h"
#include "glm/vec3.hpp"

#include <vector>

enum class PhysicsShape3D {
    Sphere = 0, // 球体碰撞体（视觉可用球网格或近似球形网格）
    Box = 1     // 盒子碰撞体（视觉对应中心在原点的立方体网格 × Transform3DComp.scale）
};

struct RigidBody3DComp {
    b3BodyType bodyType = b3_dynamicBody;
    float mass = 1.0f;            // 动态刚体目标质量（kg），按形状体积折算为密度；静态刚体忽略
    float friction = 0.4f;        // 摩擦系数（shapeDef.baseMaterial.friction）
    float restitution = 0.0f;     // 弹性系数（shapeDef.baseMaterial.restitution，0~1）
    float radius = 0.5f;          // Sphere 基础半径（米，乘 scale.x；默认 0.5m 适配 3D 米制场景）

    // 扩展字段追加在末尾，保留旧聚合初始化 RigidBody3DComp{b3_dynamicBody} 兼容
    PhysicsShape3D shape = PhysicsShape3D::Sphere;
    glm::vec3 halfExtents{0.5f, 0.5f, 0.5f}; // Box 基础半宽/半高/半深（各分量乘 scale）
    float linearDamping = 0.05f;             // 线性阻尼
    float angularDamping = 0.05f;            // 角阻尼
};

// 一个刚体上的附加盒体。center/halfExtents 均为实体局部坐标，随实体的 Transform3DComp 一起旋转。
// 用于抽屉、容器等空腔：每块板独立碰撞，中间不再被实心盒填满。
struct PhysicsBoxPart3D {
    glm::vec3 center{0.0f};
    glm::vec3 halfExtents{0.5f};
};

struct CompoundShape3DComp {
    std::vector<PhysicsBoxPart3D> boxes;
};

// 运动学刚体的世界目标姿态。游戏逻辑只写目标，物理系统在每次 fixed_update 中按固定步长换算速度。
struct KinematicTarget3DComp {
    glm::vec3 position{0.0f};
    glm::vec3 rotation{0.0f};
};
#endif //GAMEENGINEQ_PHYSICS3DCOMPONENTS_H
