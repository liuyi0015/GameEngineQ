#include "TestFramework.h"

#include <SDL3/SDL.h>
#include <SDL3_image/SDL_image.h>

#include "UiComponents.h"
#include "UiSystem.h"
#include "ecs/BaseComponents.h"
#include "ecs/Util.h"
#include "ecs/comps/RenderComponents.h"
#include "ecs/util/Entity2DUtil.h"
#include "ecs/util/TransformSceneUtil.h"
#include "ecs/systems/soft-render-blueprint/SoftRenderSystem.h"

namespace {
    SDL_Event mouseButtonEvent(SDL_EventType type, float x, float y, Uint8 button = SDL_BUTTON_LEFT) {
        SDL_Event e{};
        if (type == SDL_EVENT_MOUSE_BUTTON_DOWN || type == SDL_EVENT_MOUSE_BUTTON_UP) {
            e.type = type;
            e.button.type = type;
            e.button.button = button;
            e.button.x = x;
            e.button.y = y;
        }
        return e;
    }

    SDL_Event mouseMotionEvent(float x, float y) {
        SDL_Event e{};
        e.type = SDL_EVENT_MOUSE_MOTION;
        e.motion.type = SDL_EVENT_MOUSE_MOTION;
        e.motion.x = x;
        e.motion.y = y;
        return e;
    }

    SDL_Event wheelEvent(float x, float y, float wy) {
        SDL_Event e{};
        e.type = SDL_EVENT_MOUSE_WHEEL;
        e.wheel.type = SDL_EVENT_MOUSE_WHEEL;
        e.wheel.mouse_x = x;
        e.wheel.mouse_y = y;
        e.wheel.y = wy;
        return e;
    }
}

TEST_CASE("ui/button click requires press and release inside same button and syncs visual color") {
    ecs::Scene scene;
    UiSystem sys(1920.0f, 1080.0f, nullptr); // window=nullptr -> 1:1 逻辑坐标（无 ApplicationContext window 时安全回退）
    sys.scene = &scene;

    Entity a = ecs2d::createColorRect2D(&scene, 0, 0, 100, 50, glm::vec4(0.5f, 0.5f, 0.5f, 1.0f), 1, true);
    UiButtonComp compA;
    compA.group = "test";
    compA.userId = 1;
    compA.rect = {0, 0, 100, 50};
    compA.normalColor = {0.5f, 0.5f, 0.5f, 1.0f};
    compA.hoverColor = {1.0f, 0.9f, 0.5f, 1.0f};
    compA.pressedColor = {0.2f, 0.8f, 0.2f, 1.0f};
    ecs::setComponent<UiButtonComp>(&scene, a, compA);

    // 注意 rect 是逻辑左上原点 (0,0)，实体位置是左下角世界坐标，二者独立，由创建方保证对齐
    sys.input().handleEvent(mouseMotionEvent(50, 25));
    sys.update(0.016);
    CHECK_TRUE(ecs::getComponentPtr<UiButtonComp>(&scene, a)->hovered);
    CHECK_FALSE(ecs::getComponentPtr<UiButtonComp>(&scene, a)->clicked);
    const auto& pHover = std::any_cast<const std::array<float, 16>&>(
        ecs::getComponentPtr<Drawable2DFlag>(&scene, a)->material.passRecipeMap.at("frag_params"));
    CHECK_NEAR(pHover[0], 1.0f, 0.001f); // hover 颜色已写入材质 frag_params

    // 按下后拖到按钮外松开 -> 不算点击
    sys.input().handleEvent(mouseButtonEvent(SDL_EVENT_MOUSE_BUTTON_DOWN, 50, 25));
    sys.update(0.016);
    CHECK_TRUE(ecs::getComponentPtr<UiButtonComp>(&scene, a)->pressed);
    sys.input().handleEvent(mouseButtonEvent(SDL_EVENT_MOUSE_BUTTON_UP, 200, 200));
    sys.update(0.016);
    CHECK_FALSE(ecs::getComponentPtr<UiButtonComp>(&scene, a)->clicked);
    CHECK_TRUE(sys.clickedEntities().empty());

    // 按下与松开都在按钮内 -> 点击一次
    sys.input().handleEvent(mouseButtonEvent(SDL_EVENT_MOUSE_BUTTON_DOWN, 20, 20));
    sys.update(0.016);
    sys.input().handleEvent(mouseButtonEvent(SDL_EVENT_MOUSE_BUTTON_UP, 30, 30));
    sys.update(0.016);
    CHECK_EQ(sys.clickedEntities().size(), static_cast<size_t>(1));
    CHECK_TRUE(ecs::getComponentPtr<UiButtonComp>(&scene, a)->clicked);
}

TEST_CASE("ui/button layer priority, disabled and modal blocker filtering") {
    ecs::Scene scene;
    UiSystem sys(1920.0f, 1080.0f, nullptr);
    sys.scene = &scene;

    UiButtonComp low;
    low.layer = 0; low.rect = {0, 0, 200, 200};
    Entity lowE = ecs::createEntity(&scene);
    ecs::setComponent<UiButtonComp>(&scene, lowE, low);

    UiButtonComp high = low;
    high.layer = 10; high.rect = {50, 50, 100, 100};
    Entity highE = ecs::createEntity(&scene);
    ecs::setComponent<UiButtonComp>(&scene, highE, high);

    // 点在重叠区 -> 只有高层按钮响应
    sys.input().handleEvent(mouseMotionEvent(80, 80));
    sys.update(0.016);
    CHECK_FALSE(ecs::getComponentPtr<UiButtonComp>(&scene, lowE)->hovered);
    CHECK_TRUE(ecs::getComponentPtr<UiButtonComp>(&scene, highE)->hovered);

    // 模态阻挡层 layer=50 激活时，连 layer=10 的按钮也不能点
    UiModalBlockerComp mb{50};
    Entity mbE = ecs::createEntity(&scene);
    ecs::setComponent<UiModalBlockerComp>(&scene, mbE, mb);
    sys.input().handleEvent(mouseButtonEvent(SDL_EVENT_MOUSE_BUTTON_DOWN, 80, 80));
    sys.update(0.016);
    sys.input().handleEvent(mouseButtonEvent(SDL_EVENT_MOUSE_BUTTON_UP, 80, 80));
    sys.update(0.016);
    CHECK_TRUE(sys.clickedEntities().empty());
    CHECK_FALSE(ecs::getComponentPtr<UiButtonComp>(&scene, highE)->hovered);

    // 移除模态层后恢复点击
    ecs::destroyEntity(&scene, mbE);
    sys.input().handleEvent(mouseButtonEvent(SDL_EVENT_MOUSE_BUTTON_DOWN, 80, 80));
    sys.update(0.016);
    sys.input().handleEvent(mouseButtonEvent(SDL_EVENT_MOUSE_BUTTON_UP, 80, 80));
    sys.update(0.016);
    CHECK_EQ(sys.clickedEntities().size(), static_cast<size_t>(1));
    CHECK_EQ(sys.clickedEntities()[0], highE);

    // 禁用高层后，同位置落到下层按钮
    ecs::getComponentPtr<UiButtonComp>(&scene, highE)->enabled = false;
    sys.input().handleEvent(mouseMotionEvent(80, 80));
    sys.update(0.016);
    CHECK_TRUE(ecs::getComponentPtr<UiButtonComp>(&scene, lowE)->hovered);
}

TEST_CASE("ui/scrollview wheel clamps offset and computes srcrect clip") {
    ecs::Scene scene;
    UiSystem sys(1920.0f, 1080.0f, nullptr);
    sys.scene = &scene;

    Entity svE = ecs::createEntity(&scene);
    UiScrollViewComp sv;
    sv.viewport = {100, 200, 400, 300};
    sv.contentHeight = 900.0f;
    sv.wheelStep = 100.0f;
    ecs::setComponent<UiScrollViewComp>(&scene, svE, sv);

    // 视口外滚轮不动
    sys.input().handleEvent(wheelEvent(50, 50, -1.0f));
    sys.update(0.016);
    CHECK_NEAR(ecs::getComponentPtr<UiScrollViewComp>(&scene, svE)->scrollOffset, 0.0f, 0.001f);

    // 视口内向下滚（wheel.y 为负）两格 -> +200
    sys.input().handleEvent(wheelEvent(150, 250, -2.0f));
    sys.update(0.016);
    CHECK_NEAR(ecs::getComponentPtr<UiScrollViewComp>(&scene, svE)->scrollOffset, 200.0f, 0.001f);

    // 大量向下滚 -> 夹取到 maxScroll = 900 - 300 = 600
    sys.input().handleEvent(wheelEvent(150, 250, -20.0f));
    sys.update(0.016);
    CHECK_NEAR(ecs::getComponentPtr<UiScrollViewComp>(&scene, svE)->scrollOffset, 600.0f, 0.001f);

    // 在 offset=600 时，内容偏移 550、高 100 的项只有下半部分可见（50px）：可见顶边贴在视口顶 y=200，源偏移 srcY=50
    float sy = 0, vh = 0, srcY = 0;
    CHECK_TRUE(ecs::getComponentPtr<UiScrollViewComp>(&scene, svE)->computeVisibleClip(550.0f, 100.0f, sy, vh, srcY));
    CHECK_NEAR(sy, 200.0f, 0.001f);
    CHECK_NEAR(vh, 50.0f, 0.001f);
    CHECK_NEAR(srcY, 50.0f, 0.001f); // 从源 surface 第 50 像素开始采样
    CHECK_FALSE(ecs::getComponentPtr<UiScrollViewComp>(&scene, svE)->computeVisibleClip(10.0f, 50.0f, sy, vh, srcY));
}

TEST_CASE("ui/color-rect builtin white surface renders correctly in offscreen soft renderer") {
    ecs::Scene scene;
    // 纯 ECS 实体：surface=nullptr 借引擎白图约定，在软渲染下也应渲染成 frag_params 的颜色
    ecs2d::createColorRect2D(&scene, -960.0f, -540.0f, 960.0f, 1080.0f,
                             glm::vec4(0.8f, 0.1f, 0.2f, 1.0f), 0, true);
    Entity cam = ecs::createEntity(&scene);
    ecs::setComponent<Transform2DComp>(&scene, cam, Transform2DComp{});
    ecs::setComponent<Camera2DComp>(&scene, cam, Camera2DComp{1920.0f, 1080.0f, "default2d"});

    SoftRenderSystem soft(nullptr, 1920, 1080);
    soft.scene = &scene;
    soft.draw();
    const std::string pngPath = "ui_color_rect_test.png";
    CHECK_TRUE(soft.saveFramePng(pngPath));
    soft.scene = nullptr;

    SDL_Surface* img = IMG_Load(pngPath.c_str());
    CHECK_TRUE(img != nullptr);
    if (img != nullptr) {
        Uint8 r = 0, g = 0, b = 0, a = 0;
        // 左半屏被色块覆盖：应偏红；右半屏未被覆盖：不应是同样红色
        CHECK_TRUE(SDL_ReadSurfacePixel(img, 400, 540, &r, &g, &b, &a));
        CHECK_TRUE(r > 150 && g < 60 && b < 90);
        Uint8 r2 = 0, g2 = 0, b2 = 0, a2 = 0;
        SDL_ReadSurfacePixel(img, 1500, 540, &r2, &g2, &b2, &a2);
        CHECK_TRUE(r2 < 50);
        SDL_DestroySurface(img);
    }
}
