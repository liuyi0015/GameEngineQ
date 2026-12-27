#ifndef GAMEENGINEQ_RAYTRACEGALLERYSCENE_H
#define GAMEENGINEQ_RAYTRACEGALLERYSCENE_H

#include <string>

#include "ecs/Scene.h"
#include "ecs/System.h"
#include "ecs/Entity.h"
#include "glm/vec3.hpp"
#include "raytrace/RayTraceTypes.h"

class SdlGpuRenderSystem;
class CameraControlSystem;

// 光追实时预览显示系统：draw 时把当前 3D 场景光追渲染到常驻 SDL_Surface，由同场景的 2D 精灵经 Render2DPass 上屏。
// 按 P 键渲染一张高分辨率/高采样 PNG 保存到当前工作目录。
class RayTraceDisplaySystem : public ecs::System {
public:
    RayTraceDisplaySystem(Entity cameraEntity, int previewWidth = 640, int previewHeight = 480);

    ~RayTraceDisplaySystem() override;

    void start() override {}
    void end() override {}
    void update(double deltaTime) override;
    void fixed_update(double deltaTime) override {}
    void draw() override;

    SDL_Surface* displaySurface() const { return surface; }
    float lastFrameMs() const { return lastMs; }
    void setCamera(Entity e) { cameraEntity = e; hasLastCam = false; }
    void renderHighResToFile(const std::string& path);

private:
    Entity cameraEntity;
    int previewWidth;
    int previewHeight;
    SDL_Surface* surface = nullptr; // 常驻 2D 显示贴图（本对象析构时释放）
    float lastMs = 0.0f;
    bool hasLastCam = false;
    glm::vec3 lastCamPos{0.0f};
    glm::vec3 lastCamFwd{0.0f};
    glm::vec3 lastCamUp{0.0f};
};

class RayTraceGalleryScene : public ecs::Scene {
public:
    RayTraceGalleryScene(RayTraceDisplaySystem* displaySystem,
                         SdlGpuRenderSystem* renderSystem,
                         CameraControlSystem* cameraControlSystem);
    ~RayTraceGalleryScene();
};

#endif //GAMEENGINEQ_RAYTRACEGALLERYSCENE_H
