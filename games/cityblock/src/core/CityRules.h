#pragma once

#include <cstdint>
#include <vector>

namespace city {

// 纯标准库 XZ 平面坐标（x 右、z 前向世界坐标；车的前方约定见 carForward）
struct Vec2 {
    float x = 0.0f;
    float z = 0.0f;
};

struct AABB {
    float minX = 0.0f;
    float minZ = 0.0f;
    float maxX = 0.0f;
    float maxZ = 0.0f;
};

// 车辆运动学状态（yawDeg 与引擎 Transform3DComp.rotation.y 欧拉角完全一致）：
// 本地车头朝 -Z，经引擎 Ry(yawDeg) 旋转后世界车头方向 = (-sin(yaw), 0, -cos(yaw))。
struct CarState {
    float x = 0.0f;
    float z = 0.0f;
    float yawDeg = 0.0f;
    float speed = 0.0f;      // 沿车头方向的标量速度 m/s（负数为倒车）
    float lastImpact = 0.0f; // 本帧碰撞法向冲击速度（m/s），由 resolveCarCollisions 重写
};

Vec2 carForward(float yawDeg);
Vec2 carRight(float yawDeg);

// 推进一步街机车辆运动学：
// throttle ∈ [-1,1]（正=油门，负=倒车/刹车），steer ∈ [-1,1]（正=右转向，负=左转向），handbrake 手刹。
void stepCar(CarState& car, float throttle, float steer, bool handbrake, double dt);

// 圆形车身（半径 radius）对一组轴对齐建筑/障碍盒与地图边界的碰撞推挤与滑动解算。
// 返回本帧是否发生碰撞；碰撞时把法向冲击速度累加进 car.lastImpact，并把撞墙法向速度分量消掉（沿墙滑动）。
bool resolveCarCollisions(CarState& car, const std::vector<AABB>& obstacles,
                          float radius, float worldHalfExtent);

struct MissionEvents {
    bool pickedUp = false;
    bool delivered = false;
    bool timedOut = false;
    int reward = 0;
};

// 快递取送任务状态机（纯数据、确定性随机种子）：
// 从 pickup 取货 -> 送往 dropoff 交付拿钱并派下一单；超时自动取消重派（不扣本金，鼓励漫游）。
class DeliveryMission {
public:
    Vec2 pickup{};
    Vec2 dropoff{};
    bool carrying = false;
    float timeLeft = 90.0f;
    float orderTimeLimit = 90.0f;
    int money = 0;
    int deliveredCount = 0;
    float targetRadius = 7.0f;
    float maxTargetRange = 680.0f; // 开放世界：目标离当前位置超过此距离自动按附近路点重派（不重置收入/单数）

    void reset(const std::vector<Vec2>& waypoints, uint32_t seed, Vec2 carPos);
    MissionEvents update(double dt, Vec2 carPos, const std::vector<Vec2>& waypoints);

    Vec2 activeTarget() const { return carrying ? dropoff : pickup; }
    float distanceToTarget(Vec2 carPos) const;

private:
    uint32_t rngState = 1;
    uint32_t nextRandom(); // 简单 xorshift32，纯本地状态可测试
    void assignNewPair(const std::vector<Vec2>& waypoints, Vec2 carPos);
};

} // namespace city
