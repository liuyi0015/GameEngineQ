#ifndef GAMEENGINEQ_SCENELIGHTS_H
#define GAMEENGINEQ_SCENELIGHTS_H

#include <cstddef>

#include "../../../Config.h"
#include "glm/vec3.hpp"
#include "glm/vec4.hpp"

namespace ecs {
    class Scene;
}

// 单盏灯在 GPU uniform 中的表示（严格 4 个 vec4 = 64B，对应 GLSL std140 中 GpuLight 结构体）。
struct GpuLightData {
    glm::vec4 positionRange{0.0f};   // xyz 世界位置（平行光忽略），w 有效半径 range
    glm::vec4 colorIntensity{1.0f};  // rgb 颜色，w 光强 intensity
    glm::vec4 directionType{0.0f};   // xyz 归一化光线传播方向（平行/聚光），w 类型（0=平行,1=点,2=聚光）
    glm::vec4 spotCos{0.0f};         // x cos(内锥角), y cos(外锥角), z/w 预留
};
static_assert(sizeof(GpuLightData) == 64, "GpuLightData 必须为 64 字节以匹配 std140");

// 兼容旧引用：实际值统一在 engine/src/Config.h 的 engine::config::kMaxSceneLights 修改。
inline constexpr size_t kMaxSceneLights = engine::config::kMaxSceneLights;

// 场景光源 uniform 块：push 到片元 uniform 槽位 1（GLSL set=3, binding=1）。
// 槽位 0（set=3, binding=0）保留给材质自身参数 frag_params。
struct SceneLightsUniform {
    glm::vec4 cameraPosCount{0.0f}; // xyz 相机世界位置（引擎自动计算），w 光源数量
    glm::vec4 ambient{0.18f, 0.18f, 0.21f, 1.0f}; // rgb 场景基础环境光颜色，w 预留
    glm::vec4 reserved0{0.0f};
    glm::vec4 reserved1{0.0f};
    GpuLightData lights[kMaxSceneLights]{};
};
static_assert(sizeof(SceneLightsUniform) == 4 * 16 + kMaxSceneLights * 64,
              "SceneLightsUniform 大小必须与 GLSL std140 布局严格一致");

// 收集场景中所有启用（未挂 Enabled 或 Enabled{true}）的光源实体并打包为 uniform。
// 纯 CPU 逻辑、不依赖 GPU device：
// - 顺序按实体 id 升序（显式稳定）；
// - 同一实体挂多种光源组件、灯数超过 Config.h 的 kMaxSceneLights、负光强、非正 range、零方向、聚光锥角非法、
//   点/聚光缺少 Transform3DComp 时均直接抛异常（该报错报错，不静默忽略错误配置）。
SceneLightsUniform collectSceneLightsUniform(ecs::Scene* scene);

// 面向开放世界/多灯场景的相机优先级光源收集：
// - 平行光始终优先（按实体 id 升序；平行光本身超过 kMaxSceneLights 盏仍直接抛 runtime_error）；
// - 点光源/聚光灯按到 cameraPos 的距离平方升序排列（同距离按实体 id 升序保证确定性），
//   只取剩余槽位内的最近局部光源，局部灯总数超过上限盏数时不抛异常而是按距离裁剪；
// - cameraPosCount.xyz 同时写入 cameraPos；
// - 光源参数校验规则与 collectSceneLightsUniform 完全一致（非法配置照样抛异常，不静默忽略）。
SceneLightsUniform collectSceneLightsForCamera(ecs::Scene* scene, const glm::vec3& cameraPos);

// 场景未配置任何光源实体时的兜底平行光（保持旧材质参数方向光行为，避免全黑）。
GpuLightData makeFallbackDirectionalLight();

#endif //GAMEENGINEQ_SCENELIGHTS_H
