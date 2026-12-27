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

namespace {
    struct ValidatedLight {
        Entity entity = 0;
        bool directional = false;
        glm::vec3 worldPos{0.0f};
        GpuLightData gpu{};
    };

    std::vector<ValidatedLight> collectEnabledLightsValidated(ecs::Scene* scene) {
        std::set<Entity> lightEntities;
        for (Entity e : ecs::getEntities<DirectionalLightComp>(scene)) lightEntities.insert(e);
        for (Entity e : ecs::getEntities<PointLightComp>(scene)) lightEntities.insert(e);
        for (Entity e : ecs::getEntities<SpotLightComp>(scene)) lightEntities.insert(e);

        std::vector<ValidatedLight> result;
        result.reserve(lightEntities.size());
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

            ValidatedLight item{};
            item.entity = entity;
            GpuLightData& gpu = item.gpu;
            if (dirLight != nullptr) {
                item.directional = true;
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
                item.worldPos = pos;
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
                item.worldPos = pos;
                gpu.positionRange = {pos.x, pos.y, pos.z, spotLight->range};
                gpu.colorIntensity = {spotLight->color.r, spotLight->color.g, spotLight->color.b, spotLight->intensity};
                gpu.directionType = {dir.x, dir.y, dir.z, 2.0f};
                gpu.spotCos = {std::cos(glm::radians(spotLight->innerConeDegrees)),
                               std::cos(glm::radians(spotLight->outerConeDegrees)), 0.0f, 0.0f};
            }
            result.push_back(item);
        }
        return result;
    }

    void packLights(SceneLightsUniform& out, const std::vector<ValidatedLight>& lights) {
        const size_t count = std::min(lights.size(), kMaxSceneLights);
        for (size_t i = 0; i < count; ++i) out.lights[i] = lights[i].gpu;
        out.cameraPosCount.w = static_cast<float>(count);
    }
}

SceneLightsUniform collectSceneLightsUniform(ecs::Scene* scene) {
    SceneLightsUniform out{};
    const auto validated = collectEnabledLightsValidated(scene);
    if (validated.size() > kMaxSceneLights) {
        throw std::runtime_error("场景启用光源数量超过上限 " + std::to_string(kMaxSceneLights));
    }
    packLights(out, validated); // 顺序按实体 id 升序稳定
    return out;
}

SceneLightsUniform collectSceneLightsForCamera(ecs::Scene* scene, const glm::vec3& cameraPos) {
    SceneLightsUniform out{};
    out.cameraPosCount = {cameraPos.x, cameraPos.y, cameraPos.z, 0.0f};
    const auto validated = collectEnabledLightsValidated(scene);

    std::vector<ValidatedLight> dirLights, localLights;
    for (const auto& l : validated) {
        if (l.directional) dirLights.push_back(l);
        else localLights.push_back(l);
    }
    if (dirLights.size() > kMaxSceneLights) {
        throw std::runtime_error("场景平行光数量超过上限 " + std::to_string(kMaxSceneLights));
    }

    auto distSq = [&cameraPos](const ValidatedLight& l) {
        const glm::vec3 d = l.worldPos - cameraPos;
        return d.x * d.x + d.y * d.y + d.z * d.z;
    };
    std::sort(localLights.begin(), localLights.end(), [&](const ValidatedLight& a, const ValidatedLight& b) {
        const float da = distSq(a), db = distSq(b);
        if (std::fabs(da - db) > 1e-4f) return da < db;
        return a.entity < b.entity; // 同距 tie-break 按实体 id 保证确定性
    });

    const size_t localBudget = kMaxSceneLights - dirLights.size();
    std::vector<ValidatedLight> chosen = std::move(dirLights);
    const size_t take = std::min(localLights.size(), localBudget);
    for (size_t i = 0; i < take; ++i) chosen.push_back(localLights[i]);
    packLights(out, chosen);
    return out;
}
