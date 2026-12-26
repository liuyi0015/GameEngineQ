#ifndef GAMEENGINEQ_LIGHTCOMPONENTS_H
#define GAMEENGINEQ_LIGHTCOMPONENTS_H

#include "glm/vec3.hpp"

// 场景光源组件（纯数据，GPU/软渲染等渲染后端共用约定）：
// - 实体挂 ecs::Enabled{false} 时灯光关闭（不挂 Enabled 默认开启）。
// - 点光源与聚光灯的位置取自实体 Transform3DComp 的世界坐标（支持父子层级）。
// - 方向约定统一为“光线传播方向”（从光源射向场景）：如平行光/聚光向下照 direction 取 (0,-1,0)。

// 平行光：覆盖全场景的方向性光源，位置无关。
struct DirectionalLightComp {
    glm::vec3 direction{-0.4f, -0.85f, -0.35f}; // 光线传播方向（自动归一化，零向量视为配置错误抛异常）
    glm::vec3 color{1.0f, 1.0f, 1.0f};
    float intensity = 1.0f;
};

// 点光源：向四周发散，随距离平方平滑衰减，超出 range 后为 0。
struct PointLightComp {
    glm::vec3 color{1.0f, 1.0f, 1.0f};
    float intensity = 2.5f;
    float range = 20.0f; // 有效作用半径（必须 > 0）
};

// 聚光灯：沿 direction 照射的锥形光束，带内/外锥角平滑过渡与距离衰减。
struct SpotLightComp {
    glm::vec3 direction{0.0f, -1.0f, 0.0f}; // 灯头照射方向（必须非零）
    glm::vec3 color{1.0f, 1.0f, 1.0f};
    float intensity = 4.0f;
    float range = 24.0f;
    float innerConeDegrees = 20.0f; // 内锥角（度）：锥内全亮，要求 0 <= inner <= outer < 180
    float outerConeDegrees = 35.0f; // 外锥角（度）：内外锥之间平滑衰减到 0
};

#endif //GAMEENGINEQ_LIGHTCOMPONENTS_H
