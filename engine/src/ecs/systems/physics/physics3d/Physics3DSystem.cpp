//
// Created by XL0002 on 2026/10/15.
//

#include "Physics3DSystem.h"

#include <cassert>

#include "Physics3DComponents.h"
#include "box3d/box3d.h"
#include "../../../Util.h"
#include "../../../util/TransformSceneUtil.h"

void Physics3DSystem::start() {
    b3WorldDef worldDef = b3DefaultWorldDef();
    worldDef.gravity = b3Vec3{0.0f, -300.0f, 0.0f};
    worldId = b3CreateWorld(&worldDef);

    for (const auto entity:ecs::getEntities<RigidBody3DComp>(scene)) {
        auto* rigidBodyComp = ecs::getComponentPtr<RigidBody3DComp>(scene,entity);
        if ( rigidBodyComp==nullptr) {
            continue;
        }
        auto transformComp = ecs::getComponentPtr<Transform3DComp>(scene,entity);
        assert(transformComp!=nullptr);
        b3BodyDef bodyDef=b3DefaultBodyDef();
        bodyDef.type=rigidBodyComp->bodyType;
        const b3BodyId bodyId=b3CreateBody(worldId,&bodyDef);
        bodyDef.position=b3Vec3{transformComp->transform.position.x,transformComp->transform.position.y,transformComp->transform.position.z};
        //形状
        b3ShapeDef shapeDef=b3DefaultShapeDef();
        shapeDef.density=1.0f;
        //todo 创建物理网格
        b3MeshDef meshDef={};
        b3MeshData* mesh=b3CreateMesh(&meshDef,nullptr,0);
        //绑定
        b3CreateMeshShape(bodyId,&shapeDef,mesh,{1,1,1});
        bodyIds[entity] = bodyId;
    }
}

void Physics3DSystem::end() {

    if (b3World_IsValid(worldId)) {
        b3DestroyWorld(worldId);
    }
    //如果后续你加了关节，要再单独销毁。
}

void Physics3DSystem::fixed_update(double deltaTime) {

    b3World_Step(worldId,static_cast<float>(deltaTime), 4);
    for (const auto entity:ecs::getEntities<RigidBody3DComp>(scene)) {
        b3BodyId bodyId = bodyIds[entity];
        //位置坐标
        b3Vec3 position = b3Body_GetPosition(bodyId);
        // std::cout<<ecs::getComponent<ecs::Name>(scene,entity).value().value<<"的物理坐标"<<position.x<<" "<<position.y<<std::endl;
        auto* transformComp = ecs::getComponentPtr<Transform3DComp>(scene,entity);
        assert(transformComp!=nullptr) ;
        //屏幕坐标的y轴相反
        transformComp->transform.position = {position.x, -position.y, position.z};
        //旋转
        b3Quat rotation = b3Body_GetRotation(bodyId);
        //todo 四元数转换
        transformComp->transform.rotation = {};
    }
}
