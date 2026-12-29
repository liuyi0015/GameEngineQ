#include "PrefabRuntime.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <stdexcept>

#include "MeshBuilder.h"
#include "core/AudioPlayer.h"
#include "ecs/BaseComponents.h"
#include "ecs/Scene.h"
#include "ecs/Util.h"
#include "ecs/comps/LightComponents.h"
#include "ecs/util/TransformSceneUtil.h"
#include "physics/Raycast3D.h"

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

} // namespace

PrefabRuntime::PrefabRuntime(ecs::Scene* scene, Material litMat, Material unlitMat)
    : scene_(scene), litMat_(std::move(litMat)), unlitMat_(std::move(unlitMat)) {
    if (scene_ == nullptr) throw std::runtime_error("PrefabRuntime 构造失败：scene 为空");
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
        inst.state = pp.state; // 开关状态在楼栋激活期间常驻，远距卸载实体再回来仍保持玩家操作后的状态
        group.instances.push_back(std::move(inst));
    }
    groups_.emplace(buildingUid, std::move(group));
}

void PrefabRuntime::destroyEcs(InstanceRuntime& inst) {
    if (!inst.spawned) return;
    // ECS 立即销毁：当场从 aliveEntities 与所有组件表抹除，无延迟队列
    for (Entity e : inst.ownedEntities) {
        if (e != 0 && ecs::isEntityAlive(scene_, e)) ecs::destroyEntity(scene_, e);
    }
    inst.ownedEntities.clear();
    inst.namedParts.clear();
    inst.partBaseLocalPos.clear();
    inst.lightEntities.clear();
    inst.lightDefaultIntensity.clear();
    inst.spinSpeeds.clear();
    inst.tweens.clear();
    inst.colliderParts.clear();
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
    for (const auto& e : pp.interact.effects) {
        applyEffect(inst, e, inst.state == 1, true, &dummy);
    }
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

const city::PlacedPrefab* PrefabRuntime::findBestTarget(float wx, float wy, float wz, float fwdX, float fwdZ,
                                                        const std::vector<city::Box3>& occluders,
                                                        std::string& promptOut) const {
    float fwdLen = std::sqrt(fwdX * fwdX + fwdZ * fwdZ);
    if (fwdLen > 1e-4f) { fwdX /= fwdLen; fwdZ /= fwdLen; } else { fwdX = 0.0f; fwdZ = -1.0f; }

    const city::Vec3f eye{wx, wy + 1.50f, wz};
    const InstanceRuntime* best = nullptr;
    float bestScore = 1e9f;
    for (const auto& gkv : groups_) {
        for (const auto& inst : gkv.second.instances) {
            const auto& pp = *inst.placement;
            if (!pp.def->hasInteract) continue;
            // 按实例所属楼层地板基准高比较（吸顶灯/吊灯 pos.y 高也不会漏判，且楼上楼下不隔空触发）
            const float floorBaseY = city::INTERIOR_FLOOR_Y0 + static_cast<float>(pp.floor - 1) * city::FLOOR_H;
            if (std::fabs(wy - floorBaseY) > 1.8f) continue;
            const float dx = pp.worldFocusX - wx, dz = pp.worldFocusZ - wz;
            const float dist = std::sqrt(dx * dx + dz * dz);
            if (dist > pp.interact.radius || dist < 1e-3f) continue;
            const float dot = (dx * fwdX + dz * fwdZ) / dist;
            // 正前方优先：排除侧后方非贴身目标（避免身后吸顶灯抢走正对房门的 E），贴身 0.85m 内才放宽
            if (dot < 0.05f && dist > 0.85f) continue;

            // 引擎通用射线：墙、楼板、其他家具或关闭的门先命中时，不允许隔遮挡交互。
            // 目标自己的静态/动态碰撞盒必须排除，否则射线会在到达锚点前先击中目标自身。
            std::vector<city::Box3> ownColliders = pp.solidBoxes;
            appendDynamicColliders(inst, ownColliders);
            const auto isOwnCollider = [&ownColliders](const city::Box3& box) {
                return std::any_of(ownColliders.begin(), ownColliders.end(), [&box](const city::Box3& own) {
                    return box.minX == own.minX && box.minY == own.minY && box.minZ == own.minZ &&
                           box.maxX == own.maxX && box.maxY == own.maxY && box.maxZ == own.maxZ;
                });
            };
            const auto ray = gameengine::makeSegmentRay3f(
                {eye.x, eye.y, eye.z}, {pp.worldFocusX, pp.worldFocusY, pp.worldFocusZ});
            if (gameengine::raycastClosestAabb(ray, occluders, isOwnCollider).hit ||
                gameengine::raycastClosestAabb(ray, dynamicColliders_, isOwnCollider).hit) continue;

            const float score = dist - dot * 0.65f;
            if (score < bestScore) {
                bestScore = score;
                best = &inst;
            }
        }
    }
    if (best == nullptr) return nullptr;
    const auto& is = best->placement->interact;
    promptOut = (best->state == 1 && !is.promptOff.empty()) ? is.promptOff : is.prompt;
    return best->placement;
}

PrefabInteractOutcome PrefabRuntime::trigger(const city::PlacedPrefab* placement) {
    PrefabInteractOutcome out;
    if (placement == nullptr) return out;
    for (auto& gkv : groups_) {
        for (auto& inst : gkv.second.instances) {
            if (inst.placement != placement) continue;
            const bool toggles = placement->interact.togglesState();
            const int newState = toggles ? (inst.state == 0 ? 1 : 0) : inst.state;
            for (const auto& e : placement->interact.effects) {
                applyEffect(inst, e, newState == 1, false, &out);
            }
            inst.state = newState;
            out.used = true;
            refreshDynamicColliders();
            return out;
        }
    }
    return out;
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
            if (inst.tweens.empty()) continue;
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
