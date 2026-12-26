#include "SceneLights.h"

#include <algorithm>
#include <cmath>
#include <set>
#include <stdexcept>
#include <string>
#include <vector>

#include "glm/common.hpp"
#include "glm/geometric.hpp"
#include "glm/trigonometric.hpp"

#include "ecs/Util.h"
#include "ecs/BaseComponents.h"
#include "ecs/comps/LightComponents.h"
#include "ecs/util/TransformSceneUtil.h"
#include "ecs/Scene.h"

namespace {
    glm::vec3 entityWorldPosition(ecs::Scene* scene, Entity entity, const char* lightKind) {
        const auto* transform = ecs::getComponentPtr<Transform3DComp>(scene, entity);
        if (transform == nullptr) {
            throw std::runtime_error(std::string(lightKind) + " 实体缺少 Transform3DComp，无法确定光源位置");
        }
        const glm::mat4 world = TransformSceneUtil::computeLocalToWorldMatrix(*transform, scene);
        return glm::vec3(world[3]);
    }

    glm::vec3 checkedDirection(const glm::vec3& direction, const char* lightKind) {
        if (glm::length(direction) < 1e-6f) {
            throw std::invalid_argument(std::string(lightKind) + " 的 direction 不能为零向量");
        }
        return glm::normalize(direction);
    }

    void checkCommonParams(float intensity, const char* lightKind) {
        if (intensity < 0.0f) {
            throw std::invalid_argument(std::string(lightKind) + " 的 intensity 不能为负数");
        }
    }
}

GpuLightData makeFallbackDirectionalLight() {
    GpuLightData g{};
    g.colorIntensity = {1.0f, 1.0f, 1.0f, 0.9f};
    const glm::vec3 dir = glm::normalize(glm::vec3(-0.4f, -0.85f, -0.35f));
    g.directionType = {dir.x, dir.y, dir.z, 0.0f};
    return g;
}

SceneLightsUniform collectSceneLightsUniform(ecs::Scene* scene) {
    SceneLightsUniform out{};

    std::set<Entity> lightEntities;
    for (Entity e : ecs::getEntities<DirectionalLightComp>(scene)) lightEntities.insert(e);
    for (Entity e : ecs::getEntities<PointLightComp>(scene)) lightEntities.insert(e);
    for (Entity e : ecs::getEntities<SpotLightComp>(scene)) lightEntities.insert(e);

    // std::set 本身按 key 升序遍历，顺序天然按实体 id 升序稳定
    for (Entity entity : lightEntities) {
        const auto* dirLight = ecs::getComponentPtr<DirectionalLightComp>(scene, entity);
        const auto* pointLight = ecs::getComponentPtr<PointLightComp>(scene, entity);
        const auto* spotLight = ecs::getComponentPtr<SpotLightComp>(scene, entity);
        const int kindCount = (dirLight != nullptr) + (pointLight != nullptr) + (spotLight != nullptr);
        if (kindCount > 1) {
            throw std::invalid_argument("同一光源实体不能同时挂载多种光源组件（Directional/Point/Spot 三选一）");
        }
        const auto* enabled = ecs::getComponentPtr<ecs::Enabled>(scene, entity);
        if (enabled != nullptr && !enabled->value) {
            continue; // Enabled{false} 直接关灯
        }
        if (static_cast<size_t>(out.cameraPosCount.w) >= kMaxSceneLights) {
            throw std::runtime_error("场景启用光源数量超过上限 " + std::to_string(kMaxSceneLights));
        }

        GpuLightData gpu{};
        if (dirLight != nullptr) {
            checkCommonParams(dirLight->intensity, "DirectionalLight");
            const glm::vec3 dir = checkedDirection(dirLight->direction, "DirectionalLight");
            gpu.colorIntensity = {dirLight->color.r, dirLight->color.g, dirLight->color.b, dirLight->intensity};
            gpu.directionType = {dir.x, dir.y, dir.z, 0.0f};
        } else if (pointLight != nullptr) {
            checkCommonParams(pointLight->intensity, "PointLight");
            if (pointLight->range <= 0.0f) {
                throw std::invalid_argument("PointLight 的 range 必须大于 0");
            }
            const glm::vec3 pos = entityWorldPosition(scene, entity, "PointLight");
            gpu.positionRange = {pos.x, pos.y, pos.z, pointLight->range};
            gpu.colorIntensity = {pointLight->color.r, pointLight->color.g, pointLight->color.b, pointLight->intensity};
            gpu.directionType = {0.0f, 0.0f, 0.0f, 1.0f};
        } else if (spotLight != nullptr) {
            checkCommonParams(spotLight->intensity, "SpotLight");
            if (spotLight->range <= 0.0f) {
                throw std::invalid_argument("SpotLight 的 range 必须大于 0");
            }
            if (spotLight->innerConeDegrees < 0.0f || spotLight->innerConeDegrees >= 180.0f ||
                spotLight->outerConeDegrees < spotLight->innerConeDegrees || spotLight->outerConeDegrees >= 180.0f) {
                throw std::invalid_argument("SpotLight 锥角需满足 0 <= innerConeDegrees <= outerConeDegrees < 180");
            }
            const glm::vec3 dir = checkedDirection(spotLight->direction, "SpotLight");
            const glm::vec3 pos = entityWorldPosition(scene, entity, "SpotLight");
            gpu.positionRange = {pos.x, pos.y, pos.z, spotLight->range};
            gpu.colorIntensity = {spotLight->color.r, spotLight->color.g, spotLight->color.b, spotLight->intensity};
            gpu.directionType = {dir.x, dir.y, dir.z, 2.0f};
            gpu.spotCos = {std::cos(glm::radians(spotLight->innerConeDegrees)),
                           std::cos(glm::radians(spotLight->outerConeDegrees)), 0.0f, 0.0f};
        }

        const size_t idx = static_cast<size_t>(out.cameraPosCount.w);
        out.lights[idx] = gpu;
        out.cameraPosCount.w = static_cast<float>(idx + 1);
    }
    return out;
}
