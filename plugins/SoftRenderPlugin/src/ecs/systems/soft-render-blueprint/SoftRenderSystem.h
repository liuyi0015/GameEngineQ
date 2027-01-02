//
// Created by XL0002 on 2026/9/15.
//
#ifndef GAMEENGINEQ_SOFT_RENDERSYSTEM_H
#define GAMEENGINEQ_SOFT_RENDERSYSTEM_H
#include <string>

#include "ecs/systems/soft-render-blueprint/Render2DProcess.h"
#include "ecs/systems/soft-render-blueprint/Render3DProcess.h"
#include "ecs/systems/soft-render-blueprint/RenderCompositorProcess.h"
#include "ecs/System.h"
#include "renderer/soft-render/GpuSimulator.h"

class SoftRenderSystem : public ecs::System {
private:
    SoftGPU* gpu;
    RenderContext* renderContext = nullptr;
    Render2DProcess* render2dProcess = nullptr;
    RenderCompositorProcess* renderCompositorProcess = nullptr;
    Render3DProcess* render3dProcess = nullptr;
    std::unordered_map<std::string, ColorBuffer*> targets;
    void initProcesses(SDL_Window* window, int fallbackW, int fallbackH);

public:
    // 默认构造：从 ApplicationContext 取 "window"（缺失时由 Context 显式报错）
    SoftRenderSystem();
    // 显式构造：window 传 nullptr 即为纯离屏模式（无需图形环境），渲染结果写入内存缓冲
    SoftRenderSystem(SDL_Window* window, int offscreenWidth = 640, int offscreenHeight = 480);
    ~SoftRenderSystem() override;

    void start() override;
    void update(double deltaTime) override {}
    void fixed_update(double deltaTime) override {}
    void draw() override;
    // 需要自行在最终帧缓冲叠加 HUD 时，先 drawFrame(false)，再操作 swapchainBuffer()。
    // 默认 draw() 的行为保持不变。
    void drawFrame(bool presentWindow);

    // 离屏读取与落盘：window == nullptr 时 draw() 不刷窗口，合成后的最终画面保存在 swapchainBuffer()
    ColorBuffer* swapchainBuffer() const { return gpu->swapchain_texture; }
    ColorBuffer* renderTarget(const std::string& name) const;
    bool saveFramePng(const std::string& path) const;
};

#endif //GAMEENGINEQ_SOFT_RENDERSYSTEM_H
