#include "Particle3DSystem.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>

#include <glm/geometric.hpp>
#include <glm/mat4x4.hpp>

#include "ecs/BaseComponents.h"
#include "ecs/Scene.h"
#include "ecs/Util.h"
#include "ecs/comps/RenderComponents.h"
#include "ecs/systems/render-chain/Upload3DPass.h"
#include "ecs/util/TransformSceneUtil.h"

namespace {
    constexpr const char* kAlphaPipeline = "3d_particle_alpha";
    constexpr const char* kAdditivePipeline = "3d_particle_additive";

    bool isEnabled(ecs::Scene* scene, Entity entity) {
        const auto* enabled = ecs::getComponentPtr<ecs::Enabled>(scene, entity);
        return enabled == nullptr || enabled->value;
    }

    float randomRange(std::mt19937& rng, float minV, float maxV) {
        std::uniform_real_distribution<float> dist(0.0f, 1.0f);
        return minV + (maxV - minV) * dist(rng);
    }

    glm::vec3 emitterPosition(ecs::Scene* scene, Entity entity) {
        if (const auto* transform = ecs::getComponentPtr<Transform3DComp>(scene, entity)) {
            return transform->transform.position;
        }
        return glm::vec3{0.0f};
    }

    void ensureEmitterComponents(ecs::Scene* scene, Entity entity, const Particle3DEmitterComp& config) {
        if (ecs::getComponentPtr<Transform3DComp>(scene, entity) == nullptr) {
            ecs::setComponent<Transform3DComp>(scene, entity, Transform3DComp{});
        }
        auto* drawable = ecs::getComponentPtr<Drawable3DFlag>(scene, entity);
        if (drawable == nullptr) {
            Drawable3DFlag created;
            created.material.passRecipeMap["texture_revision"] = uint64_t(1);
            ecs::setComponent<Drawable3DFlag>(scene, entity, created);
            drawable = ecs::getComponentPtr<Drawable3DFlag>(scene, entity);
        }
        const std::string pipelineName(
            config.blendMode == Particle3DBlendMode::Alpha ? kAlphaPipeline : kAdditivePipeline);
        bool pipelineChanged = true;
        if (const auto it = drawable->material.passRecipeMap.find("shader_pipeline");
            it != drawable->material.passRecipeMap.end()) {
            pipelineChanged = std::any_cast<const std::string&>(it->second) != pipelineName;
        }
        drawable->material.passRecipeMap["shader_pipeline"] = pipelineName;
        if (pipelineChanged) {
            // 复用 unlit/lit 材质时，其 p1.x 常为 0；粒子 shader 将它作为 RGB 发光倍率，
            // 不初始化会产生全黑粒子（Additive 下完全不可见）。仅切管线时重置，运行中自定义倍率仍保留。
            std::array<float, 16> params{};
            if (const auto it = drawable->material.passRecipeMap.find("frag_params");
                it != drawable->material.passRecipeMap.end()) {
                params = std::any_cast<std::array<float, 16>>(it->second);
            } else {
                params[0] = 1.0f;
                params[1] = 1.0f;
                params[2] = 1.0f;
                params[3] = 1.0f;
            }
            params[4] = config.blendMode == Particle3DBlendMode::Alpha ? 1.0f : 2.4f;
            drawable->material.passRecipeMap["frag_params"] = params;
        }
    }
}

void Particle3DSystem::start() {
    pools_.clear();
}

void Particle3DSystem::end() {
    pools_.clear();
}

Particle3DSystem::Pool& Particle3DSystem::ensurePool(Entity emitter, const Particle3DEmitterComp& config) {
    Pool& pool = pools_[emitter];
    if (!pool.seeded || pool.seed != config.seed) {
        pool.rng.seed(config.seed);
        pool.seed = config.seed;
        pool.seeded = true;
    }
    if (pool.particles.size() > config.capacity) {
        pool.particles.resize(config.capacity);
    }
    return pool;
}

uint32_t Particle3DSystem::spawn(Entity emitter, const Particle3DEmitterComp& config, Pool& pool, uint32_t count) {
    const uint32_t available = config.capacity > pool.particles.size()
        ? config.capacity - static_cast<uint32_t>(pool.particles.size()) : 0u;
    const uint32_t actual = std::min(count, available);
    if (actual == 0) return 0;

    const glm::vec3 origin = emitterPosition(scene, emitter);
    pool.particles.reserve(config.capacity);
    for (uint32_t i = 0; i < actual; ++i) {
        Particle p;
        p.position = origin;
        p.velocity = {
            randomRange(pool.rng, config.velocityMin.x, config.velocityMax.x),
            randomRange(pool.rng, config.velocityMin.y, config.velocityMax.y),
            randomRange(pool.rng, config.velocityMin.z, config.velocityMax.z)
        };
        p.lifetime = std::max(0.001f, randomRange(pool.rng, config.lifetimeMin, config.lifetimeMax));
        pool.particles.push_back(p);
    }
    return actual;
}

uint32_t Particle3DSystem::burst(Entity emitter, uint32_t count) {
    if (scene == nullptr || count == 0) return 0;
    const auto* config = ecs::getComponentPtr<Particle3DEmitterComp>(scene, emitter);
    if (config == nullptr) return 0;
    ensureEmitterComponents(scene, emitter, *config);
    Pool& pool = ensurePool(emitter, *config);
    return spawn(emitter, *config, pool, count);
}

void Particle3DSystem::clear(Entity emitter) {
    const auto it = pools_.find(emitter);
    if (it == pools_.end()) return;
    it->second.particles.clear();
    it->second.emissionRemainder = 0.0f;
    if (auto* drawable = ecs::getComponentPtr<Drawable3DFlag>(scene, emitter)) {
        drawable->mesh.packedVertices.clear();
        drawable->mesh.packedStride = 0;
        drawable->mesh.vertices.clear();
        drawable->mesh.indices.clear();
        ++drawable->mesh.revision;
    }
}

size_t Particle3DSystem::aliveCount(Entity emitter) const {
    const auto it = pools_.find(emitter);
    return it == pools_.end() ? 0 : it->second.particles.size();
}

void Particle3DSystem::rebuildMesh(Entity emitter, const Particle3DEmitterComp& config, Pool& pool,
                                   const glm::vec3& cameraPos, const glm::vec3& cameraRight,
                                   const glm::vec3& cameraUp) {
    auto* drawable = ecs::getComponentPtr<Drawable3DFlag>(scene, emitter);
    if (drawable == nullptr) return;
    Mesh& mesh = drawable->mesh;
    if (pool.particles.empty()) {
        if (mesh.vertexCount() != 0 || !mesh.indices.empty()) {
            mesh.packedVertices.clear();
            mesh.packedStride = 0;
            mesh.vertices.clear();
            mesh.indices.clear();
            ++mesh.revision;
        }
        return;
    }

    if (config.blendMode == Particle3DBlendMode::Alpha) {
        std::sort(pool.particles.begin(), pool.particles.end(), [&](const Particle& a, const Particle& b) {
            const glm::vec3 da = a.position - cameraPos;
            const glm::vec3 db = b.position - cameraPos;
            return glm::dot(da, da) > glm::dot(db, db);
        });
    }

    std::vector<Vertex3D> vertices(pool.particles.size() * 4);
    mesh.indices.clear();
    mesh.indices.reserve(pool.particles.size() * 2);
    for (size_t i = 0; i < pool.particles.size(); ++i) {
        const Particle& p = pool.particles[i];
        const float t = std::clamp(p.age / p.lifetime, 0.0f, 1.0f);
        const float halfSize = (config.sizeStart + (config.sizeEnd - config.sizeStart) * t) * 0.5f;
        const glm::vec4 color = config.colorStart + (config.colorEnd - config.colorStart) * t;
        const glm::vec3 right = cameraRight * halfSize;
        const glm::vec3 up = cameraUp * halfSize;
        const glm::vec3 corners[4] = {
            p.position - right - up, p.position + right - up,
            p.position + right + up, p.position - right + up
        };
        const glm::vec2 uvs[4] = {{0.0f, 1.0f}, {1.0f, 1.0f}, {1.0f, 0.0f}, {0.0f, 0.0f}};
        for (size_t corner = 0; corner < 4; ++corner) {
            vertices[i * 4 + corner].pos = corners[corner];
            vertices[i * 4 + corner].color = color;
            vertices[i * 4 + corner].normal = glm::vec3{0.0f, 1.0f, 0.0f};
            vertices[i * 4 + corner].uv = uvs[corner];
        }
        const int base = static_cast<int>(i * 4);
        mesh.indices.push_back({base, base + 1, base + 2});
        mesh.indices.push_back({base, base + 2, base + 3});
    }
    mesh.setPackedVertices(vertices);
    ++mesh.revision;
}

void Particle3DSystem::update(double deltaTime) {
    if (scene == nullptr || deltaTime < 0.0) return;
    const float dt = static_cast<float>(deltaTime);

    for (auto it = pools_.begin(); it != pools_.end();) {
        if (!ecs::isEntityAlive(scene, it->first) ||
            ecs::getComponentPtr<Particle3DEmitterComp>(scene, it->first) == nullptr) {
            it = pools_.erase(it);
        } else {
            ++it;
        }
    }

    glm::vec3 cameraPos{0.0f};
    glm::vec3 cameraRight{1.0f, 0.0f, 0.0f};
    glm::vec3 cameraUp{0.0f, 1.0f, 0.0f};
    const auto cameras = ecs::searchEntity<Camera3DComp>(scene);
    if (!cameras.empty()) {
        if (const auto* cameraTransform = ecs::getComponentPtr<Transform3DComp>(scene, cameras.front())) {
            const glm::mat4 cameraWorld = TransformSceneUtil::computeLocalToWorldMatrix(*cameraTransform, scene);
            cameraPos = glm::vec3(cameraWorld[3]);
            cameraRight = glm::normalize(glm::vec3(cameraWorld[0]));
            cameraUp = glm::normalize(glm::vec3(cameraWorld[1]));
        }
    }

    for (const Entity emitter : ecs::getEntities<Particle3DEmitterComp>(scene)) {
        auto* config = ecs::getComponentPtr<Particle3DEmitterComp>(scene, emitter);
        if (config == nullptr) continue;
        ensureEmitterComponents(scene, emitter, *config);
        Pool& pool = ensurePool(emitter, *config);

        for (auto& p : pool.particles) {
            p.age += dt;
            p.velocity += config->gravity * dt;
            p.velocity *= std::max(0.0f, 1.0f - config->drag * dt);
            p.position += p.velocity * dt;
        }
        pool.particles.erase(std::remove_if(pool.particles.begin(), pool.particles.end(),
            [](const Particle& p) { return p.age >= p.lifetime; }), pool.particles.end());

        if (isEnabled(scene, emitter) && config->playing && config->emissionRate > 0.0f && dt > 0.0f) {
            pool.emissionRemainder += config->emissionRate * dt;
            const uint32_t count = static_cast<uint32_t>(std::floor(pool.emissionRemainder));
            if (count > 0) {
                pool.emissionRemainder -= static_cast<float>(count);
                spawn(emitter, *config, pool, count);
            }
        }
        rebuildMesh(emitter, *config, pool, cameraPos, cameraRight, cameraUp);
    }
}
