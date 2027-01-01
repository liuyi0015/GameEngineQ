#include "PrefabRuntime.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <stdexcept>

#include <glm/trigonometric.hpp>

#include "MeshBuilder.h"
#include "core/AudioPlayer.h"
#include "Physics3DComponents.h"
#include "Physics3DSystem.h"
#include "ecs/BaseComponents.h"
#include "ecs/Scene.h"
#include "ecs/Util.h"
#include "ecs/comps/LightComponents.h"
#include "ecs/util/TransformSceneUtil.h"
#include "physics/Raycast3D.h"
#include "transform/transform3d/Transform3DUtil.h"

namespace {

    float wrapAngleDeg(float a) {
        while (a > 180.0f) a -= 360.0f;
        while (a < -180.0f) a += 360.0f;
        return a;
    }

    void emitPartMesh(MeshBuilder& mb, const city::PrefabPart& part, const glm::vec3& meshCenter,
                      float tintR, float tintG, float tintB) {
        const glm::vec4 color(std::clamp(part.r * tintR, 0.0f, 1.0f),
                              std::clamp(part.g * tintG, 0.0f, 1.0f),
                              std::clamp(part.b * tintB, 0.0f, 1.0f), part.a);
        if (part.shapeCylinder) {
            const float r = part.size.x * 0.5f;
            mb.addCylinder({meshCenter.x, meshCenter.y - part.size.y * 0.5f, meshCenter.z}, r, r,
                           part.size.y, part.segments, color, true);
        } else if (std::fabs(part.yawDeg) < 1e-4f) {
            mb.addBox(meshCenter, glm::vec3(part.size.x, part.size.y, part.size.z), color, 0.0f, 0.0f, part.faceMask);
        } else {
            mb.addRotatedBox(meshCenter, part.yawDeg, glm::vec3(part.size.x, part.size.y, part.size.z), color, part.faceMask);
        }
    }

    glm::vec3 prefabLocalToWorld(const city::PlacedPrefab& pp, const glm::vec3& local) {
        float x, z;
        city::rotateXZ(local.x, local.z, pp.worldYawDeg, x, z);
        return {pp.worldOriginX + x, pp.baseY + local.y, pp.worldOriginZ + z};
    }

    glm::vec3 containerLocalToWorld(const city::PlacedPrefab& pp, const glm::vec3& movingWorldPos,
                                    float movingWorldYaw, const glm::vec3& local) {
        float x, z;
        city::rotateXZ(local.x, local.z, movingWorldYaw, x, z);
        return movingWorldPos + glm::vec3{x, local.y, z};
    }

    glm::vec3 attachedContentWorldPos(const city::PlacedPrefab& pp, const Transform3DComp& partTc,
                                      const glm::vec3& contentLocalPos) {
        const glm::vec3 movingWorldPos = prefabLocalToWorld(pp, partTc.transform.position);
        const float movingWorldYaw = pp.worldYawDeg + partTc.transform.rotation.y;
        return containerLocalToWorld(pp, movingWorldPos, movingWorldYaw, contentLocalPos);
    }

    city::Box3 attachedContentWorldAabb(const city::PlacedPrefab& pp, const Transform3DComp& partTc,
                                        const Transform3DComp& contentTc, const city::PhysicalContentDef& content) {
        const glm::vec3 worldPos = attachedContentWorldPos(pp, partTc, contentTc.transform.position);
        const float worldYaw = pp.worldYawDeg + partTc.transform.rotation.y + contentTc.transform.rotation.y;
        const float hx = content.size.x * 0.5f, hy = content.size.y * 0.5f, hz = content.size.z * 0.5f;
        return city::computeChildLocalBoxWorldAABB({-hx, -hy, -hz, hx, hy, hz},
            worldPos.x, worldPos.y, worldPos.z, worldYaw);
    }

    city::Box3 contentWorldAabb(const Transform3DComp& tc, const RigidBody3DComp& rb) {
        const glm::vec3 half = rb.halfExtents * tc.transform.scale;
        const glm::mat3 r = glm::mat3(Transform3DUtil::matRotate(glm::radians(tc.transform.rotation)));
        const glm::vec3 extent{
            std::fabs(r[0][0]) * half.x + std::fabs(r[1][0]) * half.y + std::fabs(r[2][0]) * half.z,
            std::fabs(r[0][1]) * half.x + std::fabs(r[1][1]) * half.y + std::fabs(r[2][1]) * half.z,
            std::fabs(r[0][2]) * half.x + std::fabs(r[1][2]) * half.y + std::fabs(r[2][2]) * half.z};
        const auto& p = tc.transform.position;
        return {p.x - extent.x, p.y - extent.y, p.z - extent.z,
                p.x + extent.x, p.y + extent.y, p.z + extent.z};
    }

} // namespace

PrefabRuntime::PrefabRuntime(ecs::Scene* scene, Material litMat, Material unlitMat, Physics3DSystem* physics)
    : scene_(scene), physics_(physics), litMat_(std::move(litMat)), unlitMat_(std::move(unlitMat)) {
    if (scene_ == nullptr) throw std::runtime_error("PrefabRuntime 构造失败：scene 为空");
    if (physics_ == nullptr) throw std::runtime_error("PrefabRuntime 构造失败：physics 为空");
}

PrefabRuntime::~PrefabRuntime() {
    clearAll();
}

void PrefabRuntime::clearAll() {
    if (hasMusicSource_) {
        AudioPlayer::stopBgm();
        hasMusicSource_ = false;
    }
    for (auto& kv : groups_) {
        for (auto& inst : kv.second.instances) destroyEcs(inst);
    }
    groups_.clear();
    dynamicColliders_.clear();
}

void PrefabRuntime::unloadBuilding(uint64_t buildingUid) {
    const auto it = groups_.find(buildingUid);
    if (it == groups_.end()) return;
    if (hasMusicSource_) {
        for (const auto& inst : it->second.instances) {
            if (inst.root != 0 && inst.root == musicOwnerRoot_) {
                AudioPlayer::stopBgm();
                hasMusicSource_ = false;
                break;
            }
        }
    }
    for (auto& inst : it->second.instances) destroyEcs(inst);
    groups_.erase(it);
    refreshDynamicColliders();
}

bool PrefabRuntime::isBuildingLoaded(uint64_t buildingUid) const {
    return groups_.find(buildingUid) != groups_.end();
}

void PrefabRuntime::spawnBuilding(uint64_t buildingUid, const std::vector<city::PlacedPrefab>& placements) {
    if (groups_.find(buildingUid) != groups_.end()) return;
    BuildingGroup group;
    group.instances.reserve(placements.size());
    for (const auto& pp : placements) {
        InstanceRuntime inst;
        inst.placement = &pp;
        inst.buildingUid = buildingUid;
        inst.state = pp.state; // 开关状态在楼栋激活期间常驻，远距卸载实体再回来仍保持玩家操作后的状态
        for (const auto& interaction : pp.interactions) inst.interactionStates.push_back(interaction.state);
        group.instances.push_back(std::move(inst));
    }
    groups_.emplace(buildingUid, std::move(group));
}

void PrefabRuntime::saveContentSnapshot(const InstanceRuntime& inst) {
    if (!inst.spawned || inst.placement == nullptr || !inst.placement->def->physicalContainer) return;
    const auto& pc = *inst.placement->def->physicalContainer;
    const size_t totalCount = pc.movingParts.size() * pc.contents.size();
    ContentSnapshot snapshot;
    snapshot.positions.resize(totalCount);
    snapshot.rotations.resize(totalCount);
    snapshot.valid.resize(totalCount, false);
    for (size_t i = 0; i < totalCount && i < inst.physicalContents.size(); ++i) {
        const Entity entity = inst.physicalContents[i];
        if (!ecs::isEntityAlive(scene_, entity)) continue;
        const auto* tc = ecs::getComponentPtr<Transform3DComp>(scene_, entity);
        const auto* rb = ecs::getComponentPtr<RigidBody3DComp>(scene_, entity);
        // 仍附着在抽屉上的物体位置由层级自动恢复；脱离后的红块与杯子都按独立刚体记忆。
        if (tc == nullptr || rb == nullptr || rb->bodyType != b3_dynamicBody || tc->parent.has_value()) continue;
        snapshot.positions[i] = tc->transform.position;
        snapshot.rotations[i] = tc->transform.rotation;
        snapshot.valid[i] = true;
    }
    contentSnapshots_[std::make_pair(inst.buildingUid, inst.placement->instanceId)] = std::move(snapshot);
}

void PrefabRuntime::destroyEcs(InstanceRuntime& inst) {
    if (!inst.spawned) return;
    if (heldItem_ != 0 && std::find(inst.ownedEntities.begin(), inst.ownedEntities.end(), heldItem_) != inst.ownedEntities.end()) {
        releaseGrab();
    }
    saveContentSnapshot(inst);
    // 先删 box3d body 再删 ECS，避免卸载楼栋后留下隐形碰撞体。
    for (Entity e : inst.ownedEntities) {
        if (e != 0 && ecs::isEntityAlive(scene_, e)) {
            physics_->removeBody(e);
            ecs::destroyEntity(scene_, e);
        }
    }
    inst.ownedEntities.clear();
    inst.namedParts.clear();
    inst.partBaseLocalPos.clear();
    inst.lightEntities.clear();
    inst.lightDefaultIntensity.clear();
    inst.spinSpeeds.clear();
    inst.tweens.clear();
    inst.colliderParts.clear();
    inst.physicalContainerBodies.clear();
    inst.physicalContents.clear();
    inst.root = 0;
    inst.spawned = false;
}

void PrefabRuntime::instantiateEcs(InstanceRuntime& inst) {
    if (inst.spawned) return;
    const city::PlacedPrefab& pp = *inst.placement;
    const city::PrefabDef& def = *pp.def;

    inst.root = ecs::createEntity(scene_);
    inst.ownedEntities.push_back(inst.root);
    ecs::setComponent<ecs::Enabled>(scene_, inst.root, ecs::Enabled{true});
    ecs::setComponent<ecs::Name>(scene_, inst.root, ecs::Name{"prefab:" + pp.instanceId});
    ecs::setComponent<Transform3DComp>(scene_, inst.root,
        Transform3DComp{{{pp.worldOriginX, pp.baseY, pp.worldOriginZ}, {0.0f, pp.worldYawDeg, 0.0f}, {1.0f, 1.0f, 1.0f}}});

    MeshBuilder litStatic, unlitStatic;
    bool anyLit = false, anyUnlit = false;

    auto makeChildMeshEntity = [&](const Mesh& mesh, const Material& mat, const glm::vec3& localPos,
                                  const std::string& label) -> Entity {
        const Entity child = ecs::createEntity(scene_);
        inst.ownedEntities.push_back(child);
        ecs::setComponent<ecs::Enabled>(scene_, child, ecs::Enabled{true});
        ecs::setComponent<ecs::Name>(scene_, child, ecs::Name{label});
        ecs::setComponent<Transform3DComp>(scene_, child,
            Transform3DComp{{localPos, {0.0f, 0.0f, 0.0f}, {1.0f, 1.0f, 1.0f}}, inst.root});
        ecs::setComponent<Drawable3DFlag>(scene_, child, Drawable3DFlag{mat, mesh});
        return child;
    };

    struct NamedGroup { std::vector<const city::PrefabPart*> parts; bool anyUnlit = false; };
    std::vector<std::string> namedOrder;
    std::map<std::string, NamedGroup> namedGroups;
    for (const auto& part : def.parts) {
        if (part.id.empty()) {
            emitPartMesh(part.unlit ? unlitStatic : litStatic, part, glm::vec3(part.center.x, part.center.y, part.center.z),
                         pp.tintR, pp.tintG, pp.tintB);
            if (part.unlit) anyUnlit = true; else anyLit = true;
        } else {
            auto it = namedGroups.find(part.id);
            if (it == namedGroups.end()) {
                namedOrder.push_back(part.id);
                it = namedGroups.emplace(part.id, NamedGroup{}).first;
            }
            it->second.parts.push_back(&part);
            if (part.unlit) it->second.anyUnlit = true;
        }
    }

    for (const auto& gid : namedOrder) {
        const auto& ng = namedGroups[gid];
        const city::Vec3f piv = ng.parts.front()->effectivePivot();
        MeshBuilder mb;
        float minX = 1e9f, minY = 1e9f, minZ = 1e9f, maxX = -1e9f, maxY = -1e9f, maxZ = -1e9f;
        for (const city::PrefabPart* partPtr : ng.parts) {
            const auto& part = *partPtr;
            const glm::vec3 localMeshCenter(part.center.x - piv.x, part.center.y - piv.y, part.center.z - piv.z);
            emitPartMesh(mb, part, localMeshCenter, pp.tintR, pp.tintG, pp.tintB);
            const float hx = part.size.x * 0.5f, hz = part.size.z * 0.5f;
            constexpr float kDeg2RadP = 3.14159265358979323846f / 180.0f;
            const float cr = std::fabs(std::cos(part.yawDeg * kDeg2RadP)), sr = std::fabs(std::sin(part.yawDeg * kDeg2RadP));
            const float ex = hx * cr + hz * sr, ez = hx * sr + hz * cr;
            minX = std::min(minX, localMeshCenter.x - ex); maxX = std::max(maxX, localMeshCenter.x + ex);
            minY = std::min(minY, localMeshCenter.y - part.size.y * 0.5f); maxY = std::max(maxY, localMeshCenter.y + part.size.y * 0.5f);
            minZ = std::min(minZ, localMeshCenter.z - ez); maxZ = std::max(maxZ, localMeshCenter.z + ez);
        }
        const Entity child = makeChildMeshEntity(mb.toPackedMesh(), ng.anyUnlit ? unlitMat_ : litMat_,
                                                 glm::vec3(piv.x, piv.y, piv.z), "part:" + gid);
        inst.namedParts[gid] = child;
        inst.partBaseLocalPos[gid] = glm::vec3(piv.x, piv.y, piv.z);
        for (const auto& e : pp.interact.effects) {
            if (e.type == "rotate" && e.target == gid && e.collides) {
                inst.colliderParts.emplace_back(child, city::Box3{minX, minY, minZ, maxX, maxY, maxZ});
            }
        }
    }

    if (anyLit) {
        ecs::setComponent<Drawable3DFlag>(scene_, inst.root, Drawable3DFlag{litMat_, litStatic.toPackedMesh()});
    }
    if (anyUnlit) {
        (void)makeChildMeshEntity(unlitStatic.toPackedMesh(), unlitMat_, glm::vec3(0.0f), "prefab_unlit_static");
    }

    for (const auto& ld : def.lights) {
        const Entity le = ecs::createEntity(scene_);
        inst.ownedEntities.push_back(le);
        ecs::setComponent<ecs::Enabled>(scene_, le, ecs::Enabled{ld.onByDefault});
        ecs::setComponent<ecs::Name>(scene_, le, ecs::Name{"light:" + ld.id});
        ecs::setComponent<Transform3DComp>(scene_, le,
            Transform3DComp{{{ld.offset.x, ld.offset.y, ld.offset.z}, {0.0f, 0.0f, 0.0f}, {1.0f, 1.0f, 1.0f}}, inst.root});
        PointLightComp pl{};
        pl.color = {ld.r, ld.g, ld.b};
        pl.intensity = ld.intensity;
        pl.range = ld.range;
        ecs::setComponent<PointLightComp>(scene_, le, pl);
        inst.lightEntities[ld.id] = le;
        inst.lightDefaultIntensity[ld.id] = ld.intensity;
    }

    inst.spawned = true;
    PrefabInteractOutcome dummy;
    if (pp.interactions.empty()) {
        for (const auto& e : pp.interact.effects) applyEffect(inst, e, inst.state == 1, true, &dummy);
    } else {
        for (size_t i = 0; i < pp.interactions.size(); ++i) {
            const bool isOn = i < inst.interactionStates.size() && inst.interactionStates[i] == 1;
            for (const auto& e : pp.interactions[i].spec.effects) applyEffect(inst, e, isOn, true, &dummy);
        }
    }
    if (def.physicalContainer) instantiatePhysicalContainer(inst);
}

glm::vec3 PrefabRuntime::interactionFocus(const InstanceRuntime& inst, int interactionIndex) const {
    const auto& pp = *inst.placement;
    if (interactionIndex < 0 || interactionIndex >= static_cast<int>(pp.interactions.size())) {
        return {pp.worldFocusX, pp.worldFocusY, pp.worldFocusZ};
    }
    const auto& interaction = pp.interactions[static_cast<size_t>(interactionIndex)];
    glm::vec3 focus{interaction.worldFocusX, interaction.worldFocusY, interaction.worldFocusZ};
    if (!inst.spawned || interaction.focusPart.empty()) return focus;
    const auto partIt = inst.namedParts.find(interaction.focusPart);
    const auto baseIt = inst.partBaseLocalPos.find(interaction.focusPart);
    if (partIt == inst.namedParts.end() || baseIt == inst.partBaseLocalPos.end()) return focus;
    const auto* tc = ecs::getComponentPtr<Transform3DComp>(scene_, partIt->second);
    if (tc == nullptr) return focus;
    const glm::vec3 offset = tc->transform.position - baseIt->second;
    float ox = 0.0f, oz = 0.0f;
    city::rotateXZ(offset.x, offset.z, pp.worldYawDeg, ox, oz);
    focus += glm::vec3{ox, offset.y, oz};
    return focus;
}

void PrefabRuntime::syncPhysicalContainer(InstanceRuntime& inst) {
    if (inst.physicalContainerBodies.empty() || !inst.placement->def->physicalContainer) return;
    const auto& pc = *inst.placement->def->physicalContainer;
    const auto& pp = *inst.placement;
    for (size_t section = 0; section < pc.movingParts.size() && section < inst.physicalContainerBodies.size(); ++section) {
        const auto partIt = inst.namedParts.find(pc.movingParts[section]);
        if (partIt == inst.namedParts.end()) continue;
        const auto* partTc = ecs::getComponentPtr<Transform3DComp>(scene_, partIt->second);
        if (partTc == nullptr) continue;
        const glm::vec3 worldPos = prefabLocalToWorld(pp, partTc->transform.position);
        const glm::vec3 worldRot{partTc->transform.rotation.x,
                                 pp.worldYawDeg + partTc->transform.rotation.y,
                                 partTc->transform.rotation.z};
        physics_->setKinematicTarget(inst.physicalContainerBodies[section], worldPos, worldRot);
    }
}

void PrefabRuntime::instantiatePhysicalContainer(InstanceRuntime& inst) {
    const auto& pp = *inst.placement;
    const auto& pc = *pp.def->physicalContainer;
    const auto snapshotIt = contentSnapshots_.find(std::make_pair(inst.buildingUid, pp.instanceId));
    inst.physicalContainerBodies.reserve(pc.movingParts.size());
    inst.physicalContents.reserve(pc.movingParts.size() * pc.contents.size());

    for (size_t section = 0; section < pc.movingParts.size(); ++section) {
        const std::string& movingPart = pc.movingParts[section];
        const auto partIt = inst.namedParts.find(movingPart);
        if (partIt == inst.namedParts.end()) throw std::runtime_error("物理容器找不到活动零件: " + movingPart);
        const auto* partTc = ecs::getComponentPtr<Transform3DComp>(scene_, partIt->second);
        if (partTc == nullptr) throw std::runtime_error("物理容器活动零件缺少 Transform3DComp: " + movingPart);
        const glm::vec3 movingWorldPos = prefabLocalToWorld(pp, partTc->transform.position);
        const float movingWorldYaw = pp.worldYawDeg + partTc->transform.rotation.y;

        const Entity body = ecs::createEntity(scene_);
        inst.ownedEntities.push_back(body);
        inst.physicalContainerBodies.push_back(body);
        ecs::setComponent<ecs::Enabled>(scene_, body, ecs::Enabled{true});
        ecs::setComponent<ecs::Name>(scene_, body,
            ecs::Name{"physical_container:" + pp.instanceId + ":" + std::to_string(section)});
        ecs::setComponent<Transform3DComp>(scene_, body,
            Transform3DComp{{movingWorldPos, {0.0f, movingWorldYaw, 0.0f}, {1.0f, 1.0f, 1.0f}}});
        RigidBody3DComp bodyRb{};
        bodyRb.bodyType = b3_kinematicBody;
        bodyRb.shape = PhysicsShape3D::Box;
        bodyRb.friction = 0.68f;
        bodyRb.restitution = 0.0f;
        ecs::setComponent<RigidBody3DComp>(scene_, body, bodyRb);
        CompoundShape3DComp compound;
        compound.boxes.reserve(pc.colliders.size());
        for (const auto& c : pc.colliders) {
            compound.boxes.push_back(PhysicsBoxPart3D{
                {c.center.x, c.center.y, c.center.z},
                {c.size.x * 0.5f, c.size.y * 0.5f, c.size.z * 0.5f}});
        }
        ecs::setComponent<CompoundShape3DComp>(scene_, body, std::move(compound));

        for (size_t contentIndex = 0; contentIndex < pc.contents.size(); ++contentIndex) {
            const size_t flatIndex = section * pc.contents.size() + contentIndex;
            const auto& content = pc.contents[contentIndex];
            city::PrefabPart visual;
            visual.shapeCylinder = content.shapeCylinder;
            visual.segments = content.segments;
            visual.size = content.size;
            visual.r = content.r; visual.g = content.g; visual.b = content.b; visual.a = content.a;
            MeshBuilder mb;
            emitPartMesh(mb, visual, glm::vec3(0.0f), 1.0f, 1.0f, 1.0f);

            const Entity item = ecs::createEntity(scene_);
            inst.ownedEntities.push_back(item);
            inst.physicalContents.push_back(item);
            ecs::setComponent<ecs::Enabled>(scene_, item, ecs::Enabled{true});
            ecs::setComponent<ecs::Name>(scene_, item,
                ecs::Name{"container_content:" + pp.instanceId + ":" + std::to_string(section) + ":" + std::to_string(contentIndex)});
            const glm::vec3 localPos{content.localPosition.x, content.localPosition.y, content.localPosition.z};
            const bool restoredDynamic = snapshotIt != contentSnapshots_.end() &&
                flatIndex < snapshotIt->second.valid.size() && snapshotIt->second.valid[flatIndex];
            if (content.attached && !restoredDynamic) {
                ecs::setComponent<Transform3DComp>(scene_, item,
                    Transform3DComp{{localPos, {0.0f, 0.0f, 0.0f}, {1.0f, 1.0f, 1.0f}}, partIt->second});
            } else {
                glm::vec3 worldPos = containerLocalToWorld(pp, movingWorldPos, movingWorldYaw, localPos);
                glm::vec3 worldRotation{0.0f, movingWorldYaw, 0.0f};
                if (restoredDynamic) {
                    worldPos = snapshotIt->second.positions[flatIndex];
                    worldRotation = snapshotIt->second.rotations[flatIndex];
                }
                ecs::setComponent<Transform3DComp>(scene_, item,
                    Transform3DComp{{worldPos, worldRotation, {1.0f, 1.0f, 1.0f}}});
                RigidBody3DComp rb{};
                rb.bodyType = b3_dynamicBody;
                rb.shape = PhysicsShape3D::Box;
                rb.halfExtents = {content.size.x * 0.5f, content.size.y * 0.5f, content.size.z * 0.5f};
                rb.mass = content.mass;
                rb.friction = content.friction;
                rb.restitution = content.restitution;
                rb.linearDamping = 0.08f;
                rb.angularDamping = 0.12f;
                ecs::setComponent<RigidBody3DComp>(scene_, item, rb);
            }
            ecs::setComponent<Drawable3DFlag>(scene_, item, Drawable3DFlag{litMat_, mb.toPackedMesh()});
        }
    }
    syncPhysicalContainer(inst);
}

void PrefabRuntime::applyEffect(InstanceRuntime& inst, const city::InteractEffect& e, bool isOn, bool snap,
                                PrefabInteractOutcome* out) {
    if (e.type == "rotate" || e.type == "spin") {
        const auto it = inst.namedParts.find(e.target);
        if (it == inst.namedParts.end()) {
            // 未生成实体的实例（远离玩家时）：只维护旋转类参数不需要改 state 以外字段，重生成时会按 state 对齐
            return;
        }
        auto* tc = ecs::getComponentPtr<Transform3DComp>(scene_, it->second);
        if (tc == nullptr) return;
        if (e.type == "spin") {
            inst.spinSpeeds[it->second] = isOn ? (std::fabs(e.angleOn) > 1e-3f ? e.angleOn : 360.0f) : 0.0f;
            return;
        }
        const float targetAngle = isOn ? e.angleOn : e.angleOff;
        inst.tweens.erase(std::remove_if(inst.tweens.begin(), inst.tweens.end(),
            [&](const Tween& t) { return t.targetEntity == it->second && !t.isMove; }), inst.tweens.end());
        if (snap) {
            tc->transform.rotation.y = targetAngle;
        } else {
            Tween tw;
            tw.targetEntity = it->second;
            tw.isMove = false;
            tw.fromAngle = tc->transform.rotation.y;
            tw.toAngle = targetAngle;
            tw.duration = 0.36f;
            inst.tweens.push_back(tw);
        }
    } else if (e.type == "move") {
        const auto it = inst.namedParts.find(e.target);
        if (it == inst.namedParts.end()) return;
        auto* tc = ecs::getComponentPtr<Transform3DComp>(scene_, it->second);
        const auto bp = inst.partBaseLocalPos.find(e.target);
        if (tc == nullptr || bp == inst.partBaseLocalPos.end()) return;
        const city::Vec3f& off = isOn ? e.toOn : e.toOff;
        const glm::vec3 targetOffset(off.x, off.y, off.z);
        inst.tweens.erase(std::remove_if(inst.tweens.begin(), inst.tweens.end(),
            [&](const Tween& t) { return t.targetEntity == it->second && t.isMove; }), inst.tweens.end());
        if (snap) {
            tc->transform.position = bp->second + targetOffset;
        } else {
            Tween tw;
            tw.targetEntity = it->second;
            tw.isMove = true;
            tw.basePos = bp->second;
            tw.fromOffset = tc->transform.position - bp->second;
            tw.toOffset = targetOffset;
            tw.duration = 0.30f;
            inst.tweens.push_back(tw);
        }
    } else if (e.type == "light") {
        const auto it = inst.lightEntities.find(e.target);
        if (it == inst.lightEntities.end()) return;
        if (auto* pl = ecs::getComponentPtr<PointLightComp>(scene_, it->second)) {
            const float base = inst.lightDefaultIntensity[e.target];
            const float v = isOn ? (e.intensityOn >= 0.0f ? e.intensityOn : base) : e.intensityOff;
            pl->intensity = std::max(0.0f, v);
            ecs::setComponent<ecs::Enabled>(scene_, it->second, ecs::Enabled{v > 0.01f});
        }
    } else if (e.type == "color") {
        const auto it = inst.namedParts.find(e.target);
        if (it == inst.namedParts.end()) return;
        if (auto* d = ecs::getComponentPtr<Drawable3DFlag>(scene_, it->second)) {
            const float* src = isOn ? e.colorOn : e.colorOff;
            std::array<float, 16> p{};
            const auto itP = d->material.passRecipeMap.find("frag_params");
            if (itP != d->material.passRecipeMap.end()) {
                if (auto* arr = std::any_cast<std::array<float, 16>>(&itP->second)) p = *arr;
            } else {
                p[0] = p[1] = p[2] = p[3] = 1.0f;
            }
            p[0] = src[0]; p[1] = src[1]; p[2] = src[2]; p[3] = src[3];
            d->material.passRecipeMap["frag_params"] = p;
        }
    } else if (snap) {
        return; // 初始状态对齐不触发音效、音乐或弹窗
    } else if (e.type == "note") {
        if (out != nullptr && !out->hasNote) {
            out->hasNote = true;
            out->noteTitle = !e.title.empty() ? e.title : inst.placement->interact.noteTitle;
            out->noteText = !e.text.empty() ? e.text : inst.placement->interact.noteText;
            if (out->noteTitle.empty()) out->noteTitle = "便签";
        }
    } else if (e.type == "sound") {
        const std::string& file = (!isOn && !e.soundOff.empty()) ? e.soundOff : e.sound;
        const std::string path = "assets/sound/prefab/" + file;
        AudioPlayer::playSfx(path.c_str(), 0.85f);
        if (out != nullptr && !e.text.empty() && out->feedbackText.empty()) out->feedbackText = e.text;
    } else if (e.type == "music") {
        if (isOn) {
            const std::string path = "assets/sound/prefab/" + e.music;
            AudioPlayer::playBgm(path.c_str(), 0.55f, -1);
            hasMusicSource_ = true;
            musicSourceXZ_ = glm::vec2(inst.placement->worldOriginX, inst.placement->worldOriginZ);
            musicOwnerRoot_ = inst.root;
        } else if (hasMusicSource_) {
            AudioPlayer::stopBgm();
            hasMusicSource_ = false;
            musicOwnerRoot_ = 0;
        }
    }
}

std::optional<PrefabInteractionTarget> PrefabRuntime::findBestTarget(
    const glm::vec3& eye, const glm::vec3& forward,
    const std::vector<city::Box3>& occluders, std::string& promptOut) const {
    glm::vec3 fwd = forward;
    const float fwdLen = glm::length(fwd);
    if (fwdLen > 1e-4f) fwd /= fwdLen;
    else fwd = {0.0f, 0.0f, -1.0f};

    std::optional<PrefabInteractionTarget> best;
    float bestScore = 1e9f;
    for (const auto& gkv : groups_) {
        for (const auto& inst : gkv.second.instances) {
            const auto& pp = *inst.placement;
            if (!pp.def->hasInteract) continue;
            const float floorBaseY = city::INTERIOR_FLOOR_Y0 + static_cast<float>(pp.floor - 1) * city::FLOOR_H;
            if (std::fabs((eye.y - 1.60f) - floorBaseY) > 1.8f) continue;

            auto consider = [&](int interactionIndex, const city::InteractSpec& is, int state) {
                const glm::vec3 focus = interactionFocus(inst, interactionIndex);
                const float dx = focus.x - eye.x, dz = focus.z - eye.z;
                const float distXZ = std::sqrt(dx * dx + dz * dz);
                if (distXZ > is.radius) return;
                const glm::vec3 delta = focus - eye;
                const float dist = glm::length(delta);
                if (dist < 1e-4f) return;
                const float dot = glm::dot(delta / dist, fwd);
                if (dot < 0.05f && distXZ > 0.85f) return;

                std::vector<city::Box3> ownColliders = pp.solidBoxes;
                appendDynamicColliders(inst, ownColliders);
                const auto isOwnCollider = [&ownColliders](const city::Box3& box) {
                    return std::any_of(ownColliders.begin(), ownColliders.end(), [&box](const city::Box3& own) {
                        return box.minX == own.minX && box.minY == own.minY && box.minZ == own.minZ &&
                               box.maxX == own.maxX && box.maxY == own.maxY && box.maxZ == own.maxZ;
                    });
                };
                const auto ray = gameengine::makeSegmentRay3f(
                    {eye.x, eye.y, eye.z}, {focus.x, focus.y, focus.z});
                if (gameengine::raycastClosestAabb(ray, occluders, isOwnCollider).hit ||
                    gameengine::raycastClosestAabb(ray, dynamicColliders_, isOwnCollider).hit) return;

                // 角度绝对优先：同柜三个抽屉 XZ 相同，不能让最近的上层因距离优势抢选。
                // 距离只用于打破视线方向几乎一致时的平局。
                const float score = std::acos(std::clamp(dot, -1.0f, 1.0f)) * 2.0f + dist * 0.01f;
                if (score < bestScore) {
                    bestScore = score;
                    best = PrefabInteractionTarget{&pp, interactionIndex, focus};
                    promptOut = (state == 1 && !is.promptOff.empty()) ? is.promptOff : is.prompt;
                }
            };

            if (pp.interactions.empty()) consider(-1, pp.interact, inst.state);
            else {
                for (size_t i = 0; i < pp.interactions.size(); ++i) {
                    const int state = i < inst.interactionStates.size() ? inst.interactionStates[i] : pp.interactions[i].state;
                    consider(static_cast<int>(i), pp.interactions[i].spec, state);
                }
            }
        }
    }
    return best;
}

PrefabInteractOutcome PrefabRuntime::trigger(const PrefabInteractionTarget& target) {
    PrefabInteractOutcome out;
    if (target.placement == nullptr) return out;
    for (auto& gkv : groups_) {
        for (auto& inst : gkv.second.instances) {
            if (inst.placement != target.placement) continue;
            const city::InteractSpec* spec = &target.placement->interact;
            int* state = &inst.state;
            if (target.interactionIndex >= 0) {
                const size_t index = static_cast<size_t>(target.interactionIndex);
                if (index >= target.placement->interactions.size() || index >= inst.interactionStates.size()) return out;
                spec = &target.placement->interactions[index].spec;
                state = &inst.interactionStates[index];
            }
            const bool toggles = spec->togglesState();
            const int newState = toggles ? (*state == 0 ? 1 : 0) : *state;
            for (const auto& e : spec->effects) applyEffect(inst, e, newState == 1, false, &out);
            *state = newState;
            out.used = true;
            refreshDynamicColliders();
            return out;
        }
    }
    return out;
}

Entity PrefabRuntime::findGrabbableTarget(const glm::vec3& eye, const glm::vec3& forward,
                                           const std::vector<city::Box3>& occluders) const {
    const auto ray = gameengine::makeRay3f({eye.x, eye.y, eye.z}, {forward.x, forward.y, forward.z}, 2.6f);
    if (ray.maxDistance <= 0.0f) return 0;
    const auto blockerHit = gameengine::raycastClosestAabb(ray, occluders);
    Entity best = 0;
    float bestDistance = ray.maxDistance;
    for (const auto& gkv : groups_) {
        for (const auto& inst : gkv.second.instances) {
            if (!inst.spawned || !inst.placement->def->physicalContainer) continue;
            const auto& pc = *inst.placement->def->physicalContainer;
            const auto& contents = pc.contents;
            for (size_t i = 0; i < inst.physicalContents.size(); ++i) {
                const Entity entity = inst.physicalContents[i];
                if (!ecs::isEntityAlive(scene_, entity)) continue;
                const auto* tc = ecs::getComponentPtr<Transform3DComp>(scene_, entity);
                const auto* rb = ecs::getComponentPtr<RigidBody3DComp>(scene_, entity);
                if (tc == nullptr) continue;
                city::Box3 worldBox;
                if (rb != nullptr && rb->bodyType == b3_dynamicBody && !tc->parent.has_value()) {
                    worldBox = contentWorldAabb(*tc, *rb);
                } else if (rb == nullptr && tc->parent.has_value() && !contents.empty()) {
                    const size_t section = i / contents.size();
                    const size_t contentIndex = i % contents.size();
                    if (section >= pc.movingParts.size()) continue;
                    const auto partIt = inst.namedParts.find(pc.movingParts[section]);
                    if (partIt == inst.namedParts.end()) continue;
                    const auto* partTc = ecs::getComponentPtr<Transform3DComp>(scene_, partIt->second);
                    if (partTc == nullptr) continue;
                    worldBox = attachedContentWorldAabb(*inst.placement, *partTc, *tc, contents[contentIndex]);
                } else {
                    continue;
                }
                const auto hit = gameengine::raycastAabb(ray, worldBox);
                if (!hit.hit || hit.distance >= bestDistance) continue;
                if (blockerHit.hit && blockerHit.distance + 0.025f < hit.distance) continue;
                bestDistance = hit.distance;
                best = entity;
            }
        }
    }
    return best;
}

void PrefabRuntime::releaseGrab() {
    if (heldItem_ != 0 && ecs::isEntityAlive(scene_, heldItem_)) {
        physics_->setGravityScale(heldItem_, 1.0f);
    }
    heldItem_ = 0;
    heldDistance_ = 1.05f;
}

bool PrefabRuntime::toggleGrab(const glm::vec3& eye, const glm::vec3& forward,
                               const std::vector<city::Box3>& occluders) {
    if (heldItem_ != 0) {
        releaseGrab();
        return true;
    }
    const Entity target = findGrabbableTarget(eye, forward, occluders);
    if (target == 0) return false;
    auto* targetTc = ecs::getComponentPtr<Transform3DComp>(scene_, target);
    auto* targetRb = ecs::getComponentPtr<RigidBody3DComp>(scene_, target);
    if (targetTc == nullptr) return false;
    if (targetRb == nullptr) {
        bool detached = false;
        for (auto& gkv : groups_) {
            for (auto& inst : gkv.second.instances) {
                const auto contentIt = std::find(inst.physicalContents.begin(), inst.physicalContents.end(), target);
                if (contentIt == inst.physicalContents.end() || !inst.placement->def->physicalContainer) continue;
                const auto& pc = *inst.placement->def->physicalContainer;
                if (pc.contents.empty()) return false;
                const size_t flatIndex = static_cast<size_t>(contentIt - inst.physicalContents.begin());
                const size_t section = flatIndex / pc.contents.size();
                const size_t contentIndex = flatIndex % pc.contents.size();
                if (section >= pc.movingParts.size()) return false;
                const auto partIt = inst.namedParts.find(pc.movingParts[section]);
                if (partIt == inst.namedParts.end()) return false;
                const auto* partTc = ecs::getComponentPtr<Transform3DComp>(scene_, partIt->second);
                if (partTc == nullptr) return false;
                const auto& content = pc.contents[contentIndex];
                const glm::vec3 worldPos = attachedContentWorldPos(*inst.placement, *partTc, targetTc->transform.position);
                const glm::vec3 worldRot{partTc->transform.rotation.x + targetTc->transform.rotation.x,
                    inst.placement->worldYawDeg + partTc->transform.rotation.y + targetTc->transform.rotation.y,
                    partTc->transform.rotation.z + targetTc->transform.rotation.z};
                targetTc->parent.reset();
                targetTc->transform.position = worldPos;
                targetTc->transform.rotation = worldRot;
                targetTc->transform.scale = {1.0f, 1.0f, 1.0f};
                RigidBody3DComp rb{};
                rb.bodyType = b3_dynamicBody;
                rb.shape = PhysicsShape3D::Box;
                rb.halfExtents = {content.size.x * 0.5f, content.size.y * 0.5f, content.size.z * 0.5f};
                rb.mass = content.mass;
                rb.friction = content.friction;
                rb.restitution = content.restitution;
                rb.linearDamping = 0.08f;
                rb.angularDamping = 0.12f;
                ecs::setComponent<RigidBody3DComp>(scene_, target, rb);
                detached = true;
                break;
            }
            if (detached) break;
        }
        if (!detached) return false;
    } else if (targetRb->bodyType != b3_dynamicBody) {
        return false;
    }
    heldItem_ = target;
    heldDistance_ = 1.05f;
    physics_->setGravityScale(heldItem_, 0.0f);
    physics_->setAngularVelocity(heldItem_, glm::vec3(0.0f));
    return true;
}

void PrefabRuntime::updateGrab(const glm::vec3& eye, const glm::vec3& forward, float dt) {
    if (heldItem_ == 0) return;
    if (!ecs::isEntityAlive(scene_, heldItem_)) {
        releaseGrab();
        return;
    }
    glm::vec3 fwd = forward;
    const float len = glm::length(fwd);
    if (len > 1e-4f) fwd /= len;
    else fwd = {0.0f, 0.0f, -1.0f};
    const glm::vec3 target = eye + fwd * heldDistance_;
    if (!physics_->applyGrabSpring(heldItem_, target, dt)) releaseGrab();
}

void PrefabRuntime::appendDynamicColliders(const InstanceRuntime& inst, std::vector<city::Box3>& out) const {
    if (!inst.spawned) return;
    const city::PlacedPrefab& pp = *inst.placement;
    for (const auto& cp : inst.colliderParts) {
        if (!ecs::isEntityAlive(scene_, cp.first)) continue;
        const auto* tc = ecs::getComponentPtr<Transform3DComp>(scene_, cp.first);
        if (tc == nullptr) continue;
        float ox, oz;
        city::rotateXZ(tc->transform.position.x, tc->transform.position.z, pp.worldYawDeg, ox, oz);
        const float childWX = pp.worldOriginX + ox;
        const float childWY = pp.baseY + tc->transform.position.y;
        const float childWZ = pp.worldOriginZ + oz;
        const float childYaw = pp.worldYawDeg + tc->transform.rotation.y;
        out.push_back(city::computeChildLocalBoxWorldAABB(cp.second, childWX, childWY, childWZ, childYaw));
    }
}

void PrefabRuntime::refreshDynamicColliders() {
    dynamicColliders_.clear();
    for (auto& gkv : groups_) {
        for (auto& inst : gkv.second.instances) appendDynamicColliders(inst, dynamicColliders_);
    }
}

void PrefabRuntime::update(float dt, float listenerX, float listenerY, float listenerZ) {
    // 按距离与同层高度直接创建/销毁 ECS 实体（立即生效，不攒队列）
    bool changed = false;
    for (auto& gkv : groups_) {
        for (auto& inst : gkv.second.instances) {
            const city::PlacedPrefab& pp = *inst.placement;
            const float dx = pp.worldOriginX - listenerX, dz = pp.worldOriginZ - listenerZ;
            const float floorBaseY = city::INTERIOR_FLOOR_Y0 + static_cast<float>(pp.floor - 1) * city::FLOOR_H;
            const bool want = (dx * dx + dz * dz < kActivateDistXZ * kActivateDistXZ) &&
                              std::fabs(listenerY - floorBaseY) < 1.95f;
            if (want && !inst.spawned) { instantiateEcs(inst); changed = true; }
            else if (!want && inst.spawned) {
                if (inst.root == musicOwnerRoot_ && musicOwnerRoot_ != 0) {
                    AudioPlayer::stopBgm();
                    hasMusicSource_ = false;
                    musicOwnerRoot_ = 0;
                }
                destroyEcs(inst);
                changed = true;
            }
        }
    }
    if (changed) refreshDynamicColliders();

    if (dt <= 0.0f) return;
    bool anyTween = false;
    for (auto& gkv : groups_) {
        for (auto& inst : gkv.second.instances) {
            if (!inst.spawned) continue;
            for (const auto& sp : inst.spinSpeeds) {
                if (std::fabs(sp.second) < 1e-3f) continue;
                if (auto* tc = ecs::getComponentPtr<Transform3DComp>(scene_, sp.first)) {
                    tc->transform.rotation.y = wrapAngleDeg(tc->transform.rotation.y + sp.second * dt);
                }
            }
            if (!inst.tweens.empty()) {
                anyTween = true;
                for (auto it = inst.tweens.begin(); it != inst.tweens.end();) {
                    it->elapsed += dt;
                    const float rawT = std::min(1.0f, it->elapsed / std::max(0.02f, it->duration));
                    const float t = rawT * rawT * (3.0f - 2.0f * rawT);
                    if (auto* tc = ecs::getComponentPtr<Transform3DComp>(scene_, it->targetEntity)) {
                        if (it->isMove) {
                            tc->transform.position = it->basePos + it->fromOffset + (it->toOffset - it->fromOffset) * t;
                        } else {
                            tc->transform.rotation.y = it->fromAngle + (it->toAngle - it->fromAngle) * t;
                        }
                    }
                    if (rawT >= 1.0f) it = inst.tweens.erase(it);
                    else ++it;
                }
            }
            syncPhysicalContainer(inst);
        }
    }
    if (anyTween) refreshDynamicColliders();

    if (hasMusicSource_) {
        const float dx = listenerX - musicSourceXZ_.x, dz = listenerZ - musicSourceXZ_.y;
        if (dx * dx + dz * dz > 26.0f * 26.0f) {
            AudioPlayer::stopBgm();
            hasMusicSource_ = false;
            musicOwnerRoot_ = 0;
        }
    }
}

size_t PrefabRuntime::spawnedInstanceCount() const {
    size_t n = 0;
    for (const auto& kv : groups_) for (const auto& inst : kv.second.instances) if (inst.spawned) ++n;
    return n;
}

size_t PrefabRuntime::trackedInstanceCount() const {
    size_t n = 0;
    for (const auto& kv : groups_) n += kv.second.instances.size();
    return n;
}
