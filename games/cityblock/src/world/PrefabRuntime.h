#pragma once

#include <map>
#include <string>
#include <vector>

#include <glm/vec2.hpp>
#include <glm/vec3.hpp>

#include "Prefab.h"
#include "ecs/Entity.h"
#include "ecs/comps/RenderComponents.h"

namespace ecs { class Scene; }

// 交互一次的结果反馈（给 CityApplication 弹纸条卡或吐司提示；音效/灯光/运动已由 PrefabRuntime 执行）
struct PrefabInteractOutcome {
    bool used = false;
    std::string feedbackText;       // 简短反馈（可选）
    bool hasNote = false;
    std::string noteTitle, noteText;
};

// ECS 预制体实例运行时：
// - 轻量实例状态（开关 state、旋转速度等）常驻内存；ECS 网格/灯实体按玩家距离（同层 ~20m）直接创建与 destroyEntity，
//   不做延迟队列、不维护实体池，避免远处楼层几百件家具白白占用 draw call。
// - 不拥有 lit/unlit 材质中的 SDL_Surface（由 CityApplication 统一创建与释放）。
class PrefabRuntime {
public:
    PrefabRuntime(ecs::Scene* scene, Material litMat, Material unlitMat);
    ~PrefabRuntime();

    PrefabRuntime(const PrefabRuntime&) = delete;
    PrefabRuntime& operator=(const PrefabRuntime&) = delete;

    void spawnBuilding(uint64_t buildingUid, const std::vector<city::PlacedPrefab>& placements);
    void unloadBuilding(uint64_t buildingUid);
    bool isBuildingLoaded(uint64_t buildingUid) const;
    void clearAll();

    // listenerY 为角色脚底高度（用于同楼层激活与音乐距离）
    void update(float dt, float listenerX, float listenerY, float listenerZ);

    const city::PlacedPrefab* findBestTarget(float wx, float wy, float wz, float fwdX, float fwdZ,
                                             const std::vector<city::Box3>& occluders,
                                             std::string& promptOut) const;
    PrefabInteractOutcome trigger(const city::PlacedPrefab* placement);

    [[nodiscard]] const std::vector<city::Box3>& dynamicColliders() const { return dynamicColliders_; }
    [[nodiscard]] size_t spawnedInstanceCount() const;
    [[nodiscard]] size_t trackedInstanceCount() const;

private:
    struct Tween {
        Entity targetEntity = 0;
        bool isMove = false;
        float fromAngle = 0.0f, toAngle = 0.0f;
        glm::vec3 basePos{0.0f};
        glm::vec3 fromOffset{0.0f}, toOffset{0.0f};
        float elapsed = 0.0f, duration = 0.36f;
    };

    struct InstanceRuntime {
        const city::PlacedPrefab* placement = nullptr;
        int state = 0;
        bool spawned = false;       // 当前是否持有 ECS 实体
        Entity root = 0;
        std::vector<Entity> ownedEntities;
        std::map<std::string, Entity> namedParts;
        std::map<std::string, glm::vec3> partBaseLocalPos;
        std::map<std::string, Entity> lightEntities;
        std::map<std::string, float> lightDefaultIntensity;
        std::map<Entity, float> spinSpeeds;
        std::vector<Tween> tweens;
        std::vector<std::pair<Entity, city::Box3>> colliderParts;
    };

    struct BuildingGroup {
        std::vector<InstanceRuntime> instances;
    };

    static constexpr float kActivateDistXZ = 20.0f;

    ecs::Scene* scene_ = nullptr; // 非拥有
    Material litMat_, unlitMat_;
    std::map<uint64_t, BuildingGroup> groups_;
    std::vector<city::Box3> dynamicColliders_;

    bool hasMusicSource_ = false;
    glm::vec2 musicSourceXZ_{0.0f};
    Entity musicOwnerRoot_ = 0;

    void instantiateEcs(InstanceRuntime& inst);
    void destroyEcs(InstanceRuntime& inst);
    void applyEffect(InstanceRuntime& inst, const city::InteractEffect& e, bool isOn, bool snap,
                     PrefabInteractOutcome* out);
    void appendDynamicColliders(const InstanceRuntime& inst, std::vector<city::Box3>& out) const;
    void refreshDynamicColliders();
};
