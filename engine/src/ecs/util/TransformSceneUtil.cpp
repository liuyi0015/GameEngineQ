//
// Created by XL0002 on 2026/9/20.
//

#include "TransformSceneUtil.h"
#include "../Util.h"

Transform2D TransformSceneUtil::computeLocalToWorldTransform(const Transform2DComp &localTransformComp, ecs::Scene* scene) {
    if (localTransformComp.parent == nullptr) {
        return localTransformComp.transform;
    }
    auto* parentTransformComp = ecs::getComponentPtr<Transform2DComp>(scene, *localTransformComp.parent);
    if (parentTransformComp==nullptr) {
        return localTransformComp.transform;
    }
    // 递归计算世界坐标
    Transform2D parentWorldTransform = computeLocalToWorldTransform(*parentTransformComp,scene);
    glm::mat3 localMatrix=Transform2DUtil::transformToMatrix(localTransformComp.transform);
    glm::mat3 parentWorldMatrix=Transform2DUtil::transformToMatrix(parentWorldTransform);
    glm::mat3 worldMatrix=parentWorldMatrix*localMatrix;
    return Transform2DUtil::matrixToTransform(worldMatrix);
}

Transform3D TransformSceneUtil::computeLocalToWorldTransform(const Transform3DComp &localTransformComp, ecs::Scene *scene) {
    if (!localTransformComp.parent.has_value()) {
        return localTransformComp.transform;
    }
    auto* parentTransformComp = ecs::getComponentPtr<Transform3DComp>(scene, *localTransformComp.parent);
    if (parentTransformComp==nullptr) {
        return localTransformComp.transform;
    }
    // 递归计算世界坐标
    Transform3D parentWorldTransform = computeLocalToWorldTransform(*parentTransformComp,scene);
    glm::mat4 localMatrix=Transform3DUtil::transformToMatrix(localTransformComp.transform);
    glm::mat4 parentWorldMatrix=Transform3DUtil::transformToMatrix(parentWorldTransform);
    glm::mat4 worldMatrix=parentWorldMatrix*localMatrix;
    return Transform3DUtil::matrixToTransform(worldMatrix);
}
glm::mat4 TransformSceneUtil::computeLocalToWorldMatrix(const Transform3DComp &localTransformComp, ecs::Scene *scene) {
    if (!localTransformComp.parent.has_value()) {
        return Transform3DUtil::transformToMatrix(localTransformComp.transform);
    }
    auto* parentTransformComp = ecs::getComponentPtr<Transform3DComp>(scene, *localTransformComp.parent);
    if (parentTransformComp==nullptr) {
        return Transform3DUtil::transformToMatrix(localTransformComp.transform);
    }
    // 递归计算世界坐标
    glm::mat4 parentWorldMatrix = computeLocalToWorldMatrix(*parentTransformComp,scene);
    glm::mat4 localMatrix=Transform3DUtil::transformToMatrix(localTransformComp.transform);
    glm::mat4 worldMatrix=parentWorldMatrix*localMatrix;
    return worldMatrix;
}
std::vector<Entity> TransformSceneUtil::getChildEntities( ecs::Scene* scene,const Entity e1) {
    std::vector<Entity> children;
    for (auto entity : ecs::getEntities<Transform2DComp>(scene)) {
        if (*ecs::getComponentPtr<Transform2DComp>(scene, entity)->parent==e1) {
            children.push_back(entity);
        }
    }
    return children;
}
