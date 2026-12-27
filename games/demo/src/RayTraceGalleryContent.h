#ifndef GAMEENGINEQ_RAYTRACEGALLERYCONTENT_H
#define GAMEENGINEQ_RAYTRACEGALLERYCONTENT_H

#include "ecs/Entity.h"
namespace ecs { class Scene; }

// 填充光追画廊场景内容（纯数据几何/材质/光源/相机实体，不挂任何渲染 System，离屏与实时预览共用）。
void buildRayTraceGalleryContent(ecs::Scene* scene, Entity& outCameraEntity);

#endif //GAMEENGINEQ_RAYTRACEGALLERYCONTENT_H
