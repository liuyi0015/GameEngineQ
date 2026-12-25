//
// Created by XL0002 on 2026/8/3.
//

#include "ChangeTransformSystem.h"

#include <cassert>

#include "GameComponents.h"
#include "transform/transform2d/Transform2D.h"
#include "ecs/util/TransformSceneUtil.h"
void ChangeTransformSystem::onFixedUpdate(double deltaTime) {
    assert(ecs::getComponentPtr<Transform2DComp>(scene,curEntity)!=nullptr);
    if ( ecs::getComponentPtr<RotationFlag>(scene, curEntity)) {
        rotate(deltaTime);
    }
    if ( ecs::getComponentPtr<ScalerFlag>(scene, curEntity)) {
        scale(deltaTime);
    }
    if ( ecs::getComponentPtr<MoveFlag>(scene, curEntity)) {
        move(deltaTime);
    }
}
void ChangeTransformSystem::rotate(double deltaTime) {
    auto* transformComp = ecs::getComponentPtr<Transform2DComp>(scene, curEntity);
    auto* rotationComp=ecs::getComponentPtr<RotationFlag>(scene, curEntity);
    if (rotationComp==nullptr) {
        return;
    }
    transformComp->transform.rotation+= rotationComp->speed * static_cast<float>(deltaTime);
}

void ChangeTransformSystem::scale(double deltaTime) {
    auto* transformComp = ecs::getComponentPtr<Transform2DComp>(scene, curEntity);
    auto* scalerComp=ecs::getComponentPtr<ScalerFlag>(scene, curEntity);
    auto scale=transformComp->transform.scale;
    scale.x+= scalerComp->speed * static_cast<float>(deltaTime);
    scale.y+= scalerComp->speed * static_cast<float>(deltaTime);
    transformComp->transform.scale=scale;

}
void ChangeTransformSystem::move(double deltaTime) {

    auto* moveFlagComp=ecs::getComponentPtr<MoveFlag>(scene, curEntity);
    auto* transformComp = ecs::getComponentPtr<Transform2DComp>(scene, curEntity);
    transformComp->transform.position.x+=moveFlagComp->speed * static_cast<float>(deltaTime);
}
