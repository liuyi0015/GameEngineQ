#include "TweenSystem.h"

#include <array>
#include <cmath>

#include "ecs/BaseComponents.h"
#include "ecs/Util.h"
#include "ecs/comps/RenderComponents.h"
#include "ecs/util/TransformSceneUtil.h"

namespace {
    bool isEntityEnabled(ecs::Scene* scene, Entity e) {
        const auto* en = ecs::getComponentPtr<ecs::Enabled>(scene, e);
        return en == nullptr || en->value;
    }

    void applyTweenValue(ecs::Scene* scene, Entity e, TweenProperty prop, float value) {
        if (prop == TweenProperty::ColorAlpha2D) {
            auto* d = ecs::getComponentPtr<Drawable2DFlag>(scene, e);
            if (d == nullptr) return;
            auto& map = d->material.passRecipeMap;
            std::array<float, 16> params{1, 1, 1, 1, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0};
            if (const auto it = map.find("frag_params"); it != map.end()) {
                if (const auto* existing = std::any_cast<std::array<float, 16>>(&it->second)) {
                    params = *existing;
                }
            }
            params[3] = value;
            map["frag_params"] = params;
            return;
        }

        if (auto* t2 = ecs::getComponentPtr<Transform2DComp>(scene, e)) {
            switch (prop) {
                case TweenProperty::PosX: t2->transform.position.x = value; return;
                case TweenProperty::PosY: t2->transform.position.y = value; return;
                case TweenProperty::RotationZ: t2->transform.rotation = value; return;
                case TweenProperty::ScaleX: t2->transform.scale.x = value; return;
                case TweenProperty::ScaleY: t2->transform.scale.y = value; return;
                default: break;
            }
        }

        if (auto* t3 = ecs::getComponentPtr<Transform3DComp>(scene, e)) {
            switch (prop) {
                case TweenProperty::PosX: t3->transform.position.x = value; return;
                case TweenProperty::PosY: t3->transform.position.y = value; return;
                case TweenProperty::PosZ: t3->transform.position.z = value; return;
                case TweenProperty::RotationX: t3->transform.rotation.x = value; return;
                case TweenProperty::RotationY: t3->transform.rotation.y = value; return;
                case TweenProperty::RotationZ: t3->transform.rotation.z = value; return;
                case TweenProperty::ScaleX: t3->transform.scale.x = value; return;
                case TweenProperty::ScaleY: t3->transform.scale.y = value; return;
                case TweenProperty::ScaleZ: t3->transform.scale.z = value; return;
                default: break;
            }
        }
    }
}

void TweenSystem::update(double deltaTime) {
    if (scene == nullptr || deltaTime < 0.0) return;
    const float dt = static_cast<float>(deltaTime);

    // 注意：只修改组件字段，不创建/销毁实体，遍历安全。
    for (const Entity e : ecs::getEntities<TweenComp>(scene)) {
        auto* comp = ecs::getComponentPtr<TweenComp>(scene, e);
        if (comp == nullptr || !comp->playing || !isEntityEnabled(scene, e)) continue;

        for (auto& tr : comp->tracks) {
            if (tr.finished) continue;
            const float dur = tr.duration > 0.0f ? tr.duration : 0.0f;
            // 先推进本帧播放时间，再按当前时间求值：这样调用 dt 后属性立即前进 dt 对应的位置
            tr.elapsed += dt;
            if (tr.elapsed >= dur || dur <= 0.0f) {
                if (tr.loop) {
                    tr.elapsed = dur > 0.0f ? std::fmod(tr.elapsed, dur) : 0.0f;
                } else {
                    tr.elapsed = dur;
                    tr.finished = true; // 精确落到终值并锁定，后续帧不再覆盖（外部可继续手动修改）
                }
            }
            const float progress = dur > 0.0f ? std::min(1.0f, tr.elapsed / dur) : 1.0f;
            const float value = tr.from + (tr.to - tr.from) * evalTweenEasing(tr.easing, progress);
            applyTweenValue(scene, e, tr.property, value);
        }
    }
}
