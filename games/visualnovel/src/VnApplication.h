#ifndef GAMEENGINEQ_VN_APPLICATION_H
#define GAMEENGINEQ_VN_APPLICATION_H

#include <memory>

#include <SDL3/SDL_events.h>

#include "core/Application.h"
#include "core/VnRuntime.h"
#include "ecs/Scene.h"
#include "ecs/SceneManager.h"
#include "render/VnResourceStore.h"
#include "VnUiController.h"

class SdlGpuRenderSystem;

// 视觉小说应用：单一 ECS 场景承载所有实体；System 由 SdlGpuRenderSystem 负责 GPU 渲染。
// 成员声明顺序保证逆序析构安全：
// resources / gpuRenderSystem 先于 scene 析构（Scene::~Scene 只调 System::end 且 System 仍存活）；
// sceneManager / scene 先于 ui 析构（ui 析构销毁实体时 scene 仍存活）。
class VnApplication : public Application {
public:
    VnApplication();
    ~VnApplication() override;

    void init() override;
    void fixed_update(double deltaTime) override;
    void update(double deltaTime) override;
    void draw() override;

    // 由 SDL_AppEvent 显式转发原始事件
    void handleEvent(const SDL_Event& event);
    bool quitRequested() const { return quitFlag || (ui && ui->quitRequested()); }

    // 测试/调试辅助
    vn::VnRuntime& getRuntime() { return runtimeCore; }
    ecs::Scene& ecsScene() { return scene; }

private:
    vn::VnRuntime runtimeCore;
    vn::VnResourceStore resources;
    std::unique_ptr<SdlGpuRenderSystem> gpuRenderSystem;
    ecs::Scene scene;
    ecs::SceneManager sceneManager;
    std::unique_ptr<vn::VnUiController> ui;

    bool quitFlag = false;
    vn::VnInputFrame frameInput;
};

#endif // GAMEENGINEQ_VN_APPLICATION_H
