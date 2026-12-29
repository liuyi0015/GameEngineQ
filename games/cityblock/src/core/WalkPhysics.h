#pragma once

#include <vector>

#include "CityRules.h"

namespace city {

// 城市网格常量：道路中心线位于 CHUNK_PITCH 的整数倍处（x = k*112, z = k*112）。
inline constexpr float CHUNK_PITCH = 112.0f;
inline constexpr float ROAD_HALF_WIDTH = 9.0f;   // 沥青半宽（全宽 18m）
inline constexpr float SIDEWALK_Y = 0.14f;       // 人行道顶面高度
inline constexpr float ROAD_Y = 0.0f;            // 马路顶面高度
inline constexpr float INTERIOR_FLOOR_Y0 = 0.16f;// 室内一楼地坪高度（略高于人行道防共面闪烁）
inline constexpr float FLOOR_H = 3.6f;           // 层高

struct Vec3f {
    float x = 0.0f, y = 0.0f, z = 0.0f;
};

struct Box3 {
    float minX = 0.0f, minY = 0.0f, minZ = 0.0f;
    float maxX = 0.0f, maxY = 0.0f, maxZ = 0.0f;
};

struct ColoredBox {
    Box3 box{};
    float r = 1.0f, g = 1.0f, b = 1.0f, a = 1.0f;
};

// 斜坡可行走面（旋转烘培到世界轴对齐矩形后仍精确成立）：
// 沿 alongX ? x : z 坐标从 c0 走到 c1，高度从 h0 线性插值到 h1。
struct RampSurface {
    float minX = 0.0f, maxX = 0.0f, minZ = 0.0f, maxZ = 0.0f;
    bool alongX = true;
    float c0 = 0.0f, c1 = 1.0f;
    float h0 = 0.0f, h1 = 1.0f;
    float heightAt(float x, float z) const;
};

struct WalkerState {
    float x = 0.0f, y = 0.0f, z = 0.0f; // (x,z) 脚底中心，y 脚底高度
    float vy = 0.0f;
    bool grounded = true;
};

inline constexpr float WALKER_RADIUS = 0.32f;
inline constexpr float WALKER_HEIGHT = 1.68f;
inline constexpr float WALK_STEP_UP = 0.38f;

// 城市地面高度（不含建筑室内地坪）：车道沥青 y=0，人行道 y=0.14。
float groundHeightAtCity(float wx, float wz);

// 在支撑盒顶面与斜坡面中，选出不高于 refY + maxStep 的最高可站立面；没有候选时返回 fallbackY。
float sampleWalkSupport(float x, float z, float refY, float maxStep,
                        const std::vector<Box3>& supportBoxes,
                        const std::vector<RampSurface>& ramps,
                        float fallbackY);

// 点 (x,z) 处是否存在高于可跨步高度、但会挡住身体（低于头顶约 2.2m）的楼梯/平台下沿，防止从侧面钻进楼梯底下。
bool blockedByStepSurface(float x, float z, float feetY, float maxStep,
                          const std::vector<Box3>& supportBoxes,
                          const std::vector<RampSurface>& ramps);

// 圆形步行角色推挤碰撞（只考虑竖直方向与 [feetY+maxStep, feetY+height] 有重叠的障碍盒），原地修改 x,z。
bool resolveWalkerCircle(float& x, float& z, float feetY,
                         const std::vector<Box3>& blockers, float radius = WALKER_RADIUS);

// 把交互特效原点从目标包围盒内部沿观察者方向移到表面外，避免粒子生成后被目标自身深度遮挡。
Vec3f interactionEffectOrigin(const Vec3f& focus, const Vec3f& viewer,
                              const std::vector<Box3>& targetBoxes);

struct WalkerInput {
    float velX = 0.0f, velZ = 0.0f; // 期望世界水平速度 m/s（已按角色朝向换算）
    bool jump = false;
};

// 推进一步步行角色（0.10m 子步防穿薄墙、低于跨步高自动上台阶、抬脚/落地后二次推挤防嵌侧壁、跳跃与重力）。
// supportBoxes 与 blockers 对新楼梯直接共用同一组真实踏步/平台 Box3；ramps 仅作可选附加坡道（当前楼梯不再单独填 ramps）。
void stepWalker(WalkerState& w, const WalkerInput& input, double dt,
                const std::vector<Box3>& supportBoxes,
                const std::vector<RampSurface>& ramps,
                const std::vector<Box3>& blockers,
                float groundFallbackY);

} // namespace city
