#ifndef GAMEENGINEQ_PARTICLE3D_SYSTEM_H
#define GAMEENGINEQ_PARTICLE3D_SYSTEM_H

#include <cstddef>
#include <cstdint>
#include <random>
#include <unordered_map>
#include <vector>

#include <glm/vec3.hpp>
#include <glm/vec4.hpp>

#include "ecs/Entity.h"
#include "ecs/System.h"

// 粒子首版不依赖物理插件：重力与阻力由本系统直接积分；碰撞属于后续可选扩展。
enum class Particle3DBlendMode {
    Alpha = 0,
    Additive = 1,
};

struct Particle3DEmitterComp {
    uint32_t capacity = 128;             // 固定上限；0 表示禁止发射，不为每颗粒子创建 ECS 实体
    float emissionRate = 0.0f;           // 每秒持续发射数量；0 表示仅接受 burst()
    float lifetimeMin = 0.35f;
    float lifetimeMax = 0.75f;
    glm::vec3 velocityMin{-0.7f, 0.8f, -0.7f};
    glm::vec3 velocityMax{0.7f, 1.8f, 0.7f};
    glm::vec3 gravity{0.0f, -2.4f, 0.0f};
    float drag = 0.0f;                   // 每秒线性阻尼系数
    float sizeStart = 0.10f;             // 公告板边长（米）
    float sizeEnd = 0.02f;
    glm::vec4 colorStart{1.0f, 0.78f, 0.28f, 1.0f};
    glm::vec4 colorEnd{1.0f, 0.16f, 0.02f, 0.0f};
    Particle3DBlendMode blendMode = Particle3DBlendMode::Additive;
    uint32_t seed = 1u;
    bool playing = true;                 // false 只暂停持续发射；已存活粒子继续更新，burst 仍可使用
};

// 世界空间 CPU 粒子系统：一个发射器实体对应一个固定容量粒子池与一个动态合批网格。
// Transform3DComp 的位置是后续新粒子的发射原点；渲染时粒子网格使用单位模型矩阵，已存活粒子不跟随发射器移动。
class Particle3DSystem final : public ecs::System {
public:
    void start() override;
    void end() override;
    void update(double deltaTime) override;

    // 立即生成尽可能多的粒子，返回实际生成数量；实体不存在或没有发射器组件时返回 0。
    uint32_t burst(Entity emitter, uint32_t count);
    void clear(Entity emitter);

    [[nodiscard]] size_t aliveCount(Entity emitter) const;
    [[nodiscard]] size_t poolCount() const { return pools_.size(); }

private:
    struct Particle {
        glm::vec3 position{0.0f};
        glm::vec3 velocity{0.0f};
        float age = 0.0f;
        float lifetime = 1.0f;
    };

    struct Pool {
        std::vector<Particle> particles;
        float emissionRemainder = 0.0f;
        std::mt19937 rng;
        uint32_t seed = 0u;
        bool seeded = false;
    };

    std::unordered_map<Entity, Pool> pools_;

    Pool& ensurePool(Entity emitter, const Particle3DEmitterComp& config);
    uint32_t spawn(Entity emitter, const Particle3DEmitterComp& config, Pool& pool, uint32_t count);
    void rebuildMesh(Entity emitter, const Particle3DEmitterComp& config, Pool& pool,
                     const glm::vec3& cameraPos, const glm::vec3& cameraRight, const glm::vec3& cameraUp);
};

#endif // GAMEENGINEQ_PARTICLE3D_SYSTEM_H
