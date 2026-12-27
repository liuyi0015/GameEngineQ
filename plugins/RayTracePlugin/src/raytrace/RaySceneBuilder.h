//
// RayTracePlugin：从 ECS Scene 收集光追场景快照（纯 CPU 数据拷贝，与 GPU/窗口无关）。
//

#ifndef GAMEENGINEQ_RAYSCENEBUILDER_H
#define GAMEENGINEQ_RAYSCENEBUILDER_H

#include <string>

#include "ecs/Entity.h"
#include "RayTraceTypes.h"

namespace ecs {
    class Scene;
}

// 收集当前 ECS 场景中的 Drawable3DFlag 网格、Material、LightComponents 到光追快照。
// - 支持顶点类型 Vertex3D（pos+color+normal+uv）与 ColorVertex3D（pos+color，UV 置 0、法线用面法线）；
//   其他顶点类型直接抛 std::runtime_error（该报错报错，不静默画错）。
// - 相机取 cameraEntity 的 Transform3DComp 世界矩阵（位置、前向、上方向与 Render3DPass 的 view 矩阵一致）；
//   settings.width/height/采样数等由调用方通过传入的 settings 指定（函数不覆盖 settings 的渲染配置，只填相机位姿与 fov 若设置）。
// - 跳过 ecs::Enabled{false} 的几何与灯光实体。
// 成功返回 true；相机实体无 Transform3DComp 时返回 false 并填 errorMessage。
bool buildRaySceneSnapshot(ecs::Scene* scene, Entity cameraEntity,
                           const RayRenderSettings& settings, RaySceneSnapshot& out,
                           std::string* errorMessage = nullptr);

#endif //GAMEENGINEQ_RAYSCENEBUILDER_H
