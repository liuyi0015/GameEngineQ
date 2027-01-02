#include "VnApplication.h"

#include "core/AudioPlayer.h"

#include <iostream>
#include <stdexcept>
#include <vector>

#include <SDL3/SDL.h>
#include <SDL3_ttf/SDL_ttf.h>

#include "LuaRuntime.h"
#include "core/Context.hpp"
#include "ecs/BaseComponents.h"
#include "ecs/Util.h"
#include "ecs/comps/RenderComponents.h"
#include "ecs/util/TransformSceneUtil.h"
#include "ecs/systems/render-chain/SdlGpuRenderSystem.h"

VnApplication::VnApplication() = default;

VnApplication::~VnApplication() {
    AudioPlayer::shutdown();
}

void VnApplication::init() {
    SDL_Window* window = nullptr;
    try {
        window = ApplicationContext::getInstance().get<SDL_Window*>("window");
    } catch (const std::exception& e) {
        throw std::runtime_error(std::string("VnApplication 获取 window 失败: ") + e.what());
    }

    std::string err;
    if (!resources.initDefaults(&err)) {
        throw std::runtime_error("VnResourceStore 初始化失败: " + err);
    }

    // 加载纯数据 Lua 剧本（Lua 仅在此刻参与：解析成 C++ 命令表后即退出剧本执行路径）
    auto& lua = LuaRuntime::getInstance();
    if (!lua.open(&err)) {
        throw std::runtime_error("LuaRuntime 打开失败: " + err);
    }
    const std::vector<std::string> scriptFiles = {
        "assets/scripts/other_scripts.lua",
        "assets/scripts/game1_scripts.lua",
        "assets/scripts/poetry_demo.lua",
        "assets/scripts/test_scripts.lua",
    };
    if (!vn::loadVnScriptsFromLuaFiles(lua.state(), scriptFiles, "assets/scripts", runtimeCore.scripts, &err)) {
        throw std::runtime_error("加载 Lua 剧本失败: " + err);
    }
    std::cout << "[VN] Lua 剧本加载完成，共 " << runtimeCore.scripts.size() << " 个脚本集" << std::endl;

    // 2D 相机实体：SdlGpuRenderSystem 检测到 Camera2DComp 才执行 Render2DPass。
    // 相机位置 (0,0)、capture 1920x1080，与 VnEntityFactory 的 (-960..960, +540..-540) 世界映射严格一致。
    Entity cam = ecs::createEntity(&scene);
    ecs::setComponent<ecs::Name>(&scene, cam, ecs::Name{"vn_camera2d"});
    ecs::setComponent<ecs::Enabled>(&scene, cam, ecs::Enabled{true});
    ecs::setComponent<Transform2DComp>(&scene, cam, Transform2DComp{});
    ecs::setComponent<Camera2DComp>(&scene, cam, Camera2DComp{vn::LOGICAL_W, vn::LOGICAL_H, "swapchain"});

    // 渲染系统（GPU 不可用时内部自动降级为无渲染，逻辑循环照常运行）
    gpuRenderSystem = std::make_unique<SdlGpuRenderSystem>();
    ecs::ExecutionOrders renderOrders;
    renderOrders.draw_order = 10;
    ecs::addSystem(&scene, gpuRenderSystem.get(), renderOrders);
    sceneManager.registerScene("vn", &scene);
    sceneManager.switchTo("vn");

    if (!runtimeCore.startScript("onboot_script", true)) {
        throw std::runtime_error("找不到启动脚本 onboot_script");
    }

    ui = std::make_unique<vn::VnUiController>(&scene, &runtimeCore, &resources, window);
    if (!ui->init(&err)) {
        throw std::runtime_error("VnUiController 初始化失败: " + err);
    }

    std::cout << "OpenVisualNovel (GameEngineQ ECS 复刻版) 启动成功" << std::endl;
    std::cout << "操作：左键/Space 继续对话，底栏可回滚/历史/隐藏/自动/跳过/快速存档(F7 读档)" << std::endl;
    std::cout << "主菜单按 T 可进入测试与 10000 条压测剧本" << std::endl;
}

void VnApplication::fixed_update(double deltaTime) {
    sceneManager.fixed_update(deltaTime);
}

void VnApplication::update(double deltaTime) {
    if (ui) {
        ui->update(deltaTime, frameInput);
        if (ui->quitRequested()) quitFlag = true;
    }
    sceneManager.update(deltaTime);

    // 帧末清键盘瞬时状态（鼠标瞬时状态由 UiSystem 在 update 末尾清理）
    frameInput.advanceKeyPressed = false;
    frameInput.testKeyPressed = false;
}

void VnApplication::draw() {
    sceneManager.draw();
}

void VnApplication::handleEvent(const SDL_Event& event) {
    // 鼠标移动/按键/滚轮统一交给 UiPlugin 的 UiInput（由 VnUiController 内的 UiSystem 处理）
    if (ui) ui->handleEvent(event);

    switch (event.type) {
        case SDL_EVENT_KEY_DOWN:
            if (!event.key.repeat) {
                const SDL_Scancode sc = event.key.scancode;
                if (sc == SDL_SCANCODE_SPACE || sc == SDL_SCANCODE_RETURN || sc == SDL_SCANCODE_KP_ENTER) {
                    frameInput.advanceKeyPressed = true;
                } else if (sc == SDL_SCANCODE_T) {
                    frameInput.testKeyPressed = true;
                } else if (sc == SDL_SCANCODE_F7 && ui) {
                    ui->doQuickLoad(); // F7 快速读档（走完整 UI 状态与提示刷新）
                }
            }
            break;
        default:
            break;
    }
}
