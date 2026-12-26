#include "TetrisApplication.h"

#include <iostream>
#include <stdexcept>
#include <string>

#include <SDL3/SDL.h>
#include <SDL3_image/SDL_image.h>

#include "core/Context.hpp"
#include "ecs/Util.h"
#include "ecs/BaseComponents.h"
#include "ecs/comps/RenderComponents.h"
#include "ecs/comps/TextComponents.h"
#include "ecs/util/TransformSceneUtil.h"
#include "ecs/systems/render-chain/SdlGpuRenderSystem.h"
#include "ecs/systems/render-chain/TextLabelSystem.h"
#include "ecs/systems/soft-render-blueprint/RenderComponents.h"
#include "input/InputState.h"
#include "Config.h"

namespace {
    constexpr float BLOCK_SIZE = 32.0f;
    // 相机在 (0,0)，世界坐标 (0,0) 对应窗口中心，+Y 向上；窗口 640x576（顶部 32px 状态栏 + 17 行棋盘）。
    // 棋盘 17 行 x 20 列：第 row 行（0 顶到 16 底）中心的世界 y = 240 - row*32，第 col 列中心的世界 x = -304 + col*32。
    float cellWorldX(int col) { return -304.0f + static_cast<float>(col) * BLOCK_SIZE; }
    float cellWorldY(int row) { return 240.0f - static_cast<float>(row) * BLOCK_SIZE; }

    const char* BLOCK_TEXTURES[5] = {
        "assets/texture/tetris/pink_block.jpeg",
        "assets/texture/tetris/red_block.jpeg",
        "assets/texture/tetris/green_block.jpeg",
        "assets/texture/tetris/blue_block.jpeg",
        "assets/texture/tetris/yellow_block.jpeg"
    };
}

TetrisApplication::~TetrisApplication() {
    // 安全析构顺序：1) 场景 end 系统 -> 2) 释放渲染/文本系统（内部会释放 GPU 纹理缓存和 Label surface/字体）-> 3) 释放图片 surface。
    if (running) {
        scene.end();
        running = false;
    }
    ownedSystems.clear();
    for (SDL_Surface* surface : blockSurfaces) {
        if (surface != nullptr) SDL_DestroySurface(surface);
    }
    blockSurfaces.clear();
    std::cout << "TetrisApplication shutdown" << std::endl;
}

void TetrisApplication::init() {
    window = ApplicationContext::getInstance().get<SDL_Window*>("window");
    const auto config = ApplicationContext::getInstance().get<TetrisConfig>("tetris.config");
    SDL_SetWindowSurfaceVSync(window, config.VSYNC);

    blockSurfaces.reserve(5);
    for (const char* path : BLOCK_TEXTURES) {
        SDL_Surface* surface = IMG_Load(path);
        if (surface == nullptr) {
            throw std::runtime_error(std::string("方块贴图加载失败 ") + path + "：" + SDL_GetError());
        }
        blockSurfaces.push_back(surface);
    }

    // 1) 2D 相机 + 渲染系统 + 文本系统（系统先后顺序由 ExecutionOrders 显式声明）
    const Entity camera = ecs::createEntity(&scene);
    ecs::setComponent<ecs::Enabled>(&scene, camera, ecs::Enabled{true});
    ecs::setComponent<Transform2DComp>(&scene, camera,
        Transform2DComp{Transform2D{glm::vec2(0.0f, 0.0f), 0.0f, glm::vec2(1.0f, 1.0f)}, nullptr});
    ecs::setComponent<Camera2DComp>(&scene, camera, Camera2DComp{640.0f, 576.0f, "swapchain"});

    auto renderSystem = std::make_unique<SdlGpuRenderSystem>();
    auto* renderPtr = renderSystem.get();
    ownedSystems.push_back(std::move(renderSystem));
    ecs::ExecutionOrders renderOrders;
    renderOrders.draw_order = 100;
    ecs::addSystem(&scene, renderPtr, renderOrders);

    auto textSystem = std::make_unique<TextLabelSystem>();
    auto* textPtr = textSystem.get();
    ownedSystems.push_back(std::move(textSystem));
    ecs::ExecutionOrders textOrders;
    textOrders.update_order = 10; // 在 TetrisApplication::update 改完数据之后、scene.draw 之前执行文本刷新
    ecs::addSystem(&scene, textPtr, textOrders);

    // 2) 底部两行铺固定色块（直接创建独立贴图实体）
    for (int col = 0; col < 20; ++col) {
        spawnBlockEntity(15, col, col % 5);
        spawnBlockEntity(16, col, (col + 2) % 5);
    }

    // 3) 中间一组 4 格 T 形活动块，方向键实时移动（验证 Transform2DComp 位置改动立即生效）
    const int tCells[4][2] = {{4, 8}, {4, 9}, {4, 10}, {5, 9}}; // 标准 T 形四格
    for (const auto& cell : tCells) {
        markerGroup.push_back(spawnBlockEntity(cell[0], cell[1], 2));
    }

    // 4) 顶部文本 Label（检验中文渲染与字符串变更时纹理重建）
    labelEntity = ecs::createEntity(&scene);
    ecs::setComponent<ecs::Enabled>(&scene, labelEntity, ecs::Enabled{true});
    ecs::setComponent<Transform2DComp>(&scene, labelEntity,
        Transform2DComp{Transform2D{glm::vec2(-80.0f, 272.0f), 0.0f, glm::vec2(1.0f, 1.0f)}, nullptr});
    ecs::setComponent<TextLabelComp>(&scene, labelEntity, TextLabelComp{
        "方块: 0   空格:创建  D:立即销毁  方向键:移动", "assets/font/1.ttf", 20, SDL_Color{255, 230, 120, 255}, 10});

    scene.init();
    running = true;
    std::cout << "TetrisApplication init success（P1 动态贴图精灵场景）" << std::endl;
}

Entity TetrisApplication::spawnBlockEntity(int row, int col, int colorIndex) {
    const Entity e = ecs::createEntity(&scene);
    ecs::setComponent<ecs::Enabled>(&scene, e, ecs::Enabled{true});

    SDL_Surface* surface = blockSurfaces[colorIndex % 5];
    // 无论原图尺寸多大，统一缩放到 32x32 显示（无 mesh 时四边形尺寸取 surface 尺寸，乘 scale 精确得到 32x32）
    const float sx = surface != nullptr && surface->w > 0 ? BLOCK_SIZE / surface->w : 1.0f;
    const float sy = surface != nullptr && surface->h > 0 ? BLOCK_SIZE / surface->h : 1.0f;
    ecs::setComponent<Transform2DComp>(&scene, e,
        Transform2DComp{Transform2D{glm::vec2(cellWorldX(col), cellWorldY(row)), 0.0f, glm::vec2(sx, sy)}, nullptr});

    Material material;
    material.passRecipeMap["2dprocess"] = SoftRecipe{"2dprocess", {255, 255, 255, 255}, surface};
    ecs::setComponent<Drawable2DFlag>(&scene, e, Drawable2DFlag{1, material, Mesh{}});
    return e;
}

void TetrisApplication::spawnTestGroup() {
    // 在棋盘上方按行循环生成一组横排 4 格，验证运行期 createEntity 立即上屏
    const int row = 1 + (nextSpawnRow % 10);
    const int colStart = (nextSpawnRow % 4) * 4;
    ++nextSpawnRow;
    for (int i = 0; i < 4; ++i) {
        spawnedGroupsFlat.push_back(spawnBlockEntity(row, colStart + i, nextSpawnRow % 5));
    }
}

void TetrisApplication::destroyLastTestGroup() {
    // 每次立即销毁最近一组（最多 4 格），验证 destroyEntity 当次调用即刻生效
    int count = 0;
    while (!spawnedGroupsFlat.empty() && count < 4) {
        const Entity id = spawnedGroupsFlat.back();
        spawnedGroupsFlat.pop_back();
        ecs::destroyEntity(&scene, id); // 立即从 ECS 存储抹除；剩余实体与共享贴图不受影响
        ++count;
    }
}

void TetrisApplication::fixed_update(double deltaTime) {
    scene.fixed_update(deltaTime);
}

void TetrisApplication::update(double deltaTime) {
    if (InputState::isPressed(SDL_SCANCODE_SPACE)) {
        spawnTestGroup();
    }
    if (InputState::isPressed(SDL_SCANCODE_D) || InputState::isPressed(SDL_SCANCODE_RETURN)) {
        destroyLastTestGroup();
    }

    // 方向键按住移动示例 T 形块（读取 InputState 的 isDown，移动 Transform2DComp 立即生效）
    float dx = 0.0f, dy = 0.0f;
    const float moveSpeed = 160.0f * static_cast<float>(deltaTime);
    if (InputState::isDown(SDL_SCANCODE_LEFT)) dx -= moveSpeed;
    if (InputState::isDown(SDL_SCANCODE_RIGHT)) dx += moveSpeed;
    if (InputState::isDown(SDL_SCANCODE_UP)) dy += moveSpeed; // 世界 +Y 向上
    if (InputState::isDown(SDL_SCANCODE_DOWN)) dy -= moveSpeed;
    if (dx != 0.0f || dy != 0.0f) {
        for (Entity e : markerGroup) {
            if (auto* t = ecs::getComponentPtr<Transform2DComp>(&scene, e)) {
                t->transform.position.x += dx;
                t->transform.position.y += dy;
            }
        }
    }

    if (auto* label = ecs::getComponentPtr<TextLabelComp>(&scene, labelEntity)) {
        label->text = "方块: " + std::to_string(spawnedGroupsFlat.size()) + "   空格:创建  D:立即销毁  方向键:移动";
    }
    scene.update(deltaTime); // 这里会按 update_order 调用 TextLabelSystem 刷新变化的文字
}

void TetrisApplication::draw() {
    scene.draw(); // 调用 SdlGpuRenderSystem::draw -> 立即 draw 当前所有活体实体（已销毁的绝不画出）
}
