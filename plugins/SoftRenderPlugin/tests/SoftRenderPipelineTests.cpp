#include "TestFramework.h"

#include <SDL3_image/SDL_image.h>

#include "ecs/Scene.h"
#include "ecs/Util.h"
#include "ecs/comps/RenderComponents.h"
#include "ecs/util/TransformSceneUtil.h"
#include "ecs/systems/soft-render-blueprint/RenderComponents.h"
#include "ecs/systems/soft-render-blueprint/Shaders.h"
#include "ecs/systems/soft-render-blueprint/SoftRenderSystem.h"
#include "transform/transform2d/Transform2D.h"
#include "transform/transform3d/Transform3D.h"

#include <array>
#include <cmath>
#include <filesystem>
#include <optional>
#include <stdexcept>
#include <string>

namespace {
    SDL_Surface* makeSolidSurface(int w, int h, SDL_Color color) {
        SDL_Surface* s = SDL_CreateSurface(w, h, SDL_PIXELFORMAT_RGBA32);
        SDL_FillSurfaceRect(s, nullptr, SDL_MapSurfaceRGBA(s, color.r, color.g, color.b, color.a));
        return s;
    }

    void destroySurface(SDL_Surface* s) {
        if (s != nullptr) SDL_DestroySurface(s);
    }

    Material make2DMaterial(SDL_Surface* surf, const std::string& pipeline = "") {
        Material m;
        m.passRecipeMap["2dprocess"] = SoftRecipe{"2dprocess", {255, 255, 255, 255}, surf};
        if (!pipeline.empty()) m.passRecipeMap["shader_pipeline"] = pipeline;
        return m;
    }
}

TEST_CASE("graphics/soft 2d tint grayscale and flash match parameter semantics") {
    Uniform2D u;
    FragmentAttrib in{};
    in.color = {0.5f, 0.6f, 0.7f, 0.8f};

    Tint2DShader tint;
    u.fragParams = defaultSoftFragParams("2d_tint");
    u.fragParams[0] = 1.0f; u.fragParams[1] = 0.5f; u.fragParams[2] = 0.5f; u.fragParams[3] = 1.0f;
    const glm::vec4 cTint = tint.fragmentShader(&in, &u);
    CHECK_NEAR(cTint.r, 0.5f, 1e-4f);
    CHECK_NEAR(cTint.g, 0.3f, 1e-4f);
    CHECK_NEAR(cTint.b, 0.35f, 1e-4f);
    CHECK_NEAR(cTint.a, 0.8f, 1e-4f);

    Grayscale2DShader gray;
    in.color = {1.0f, 0.0f, 0.0f, 0.6f};
    u.fragParams = defaultSoftFragParams("2d_grayscale");
    const glm::vec4 cGray = gray.fragmentShader(&in, &u);
    CHECK_NEAR(cGray.r, 0.299f, 1e-4f);
    CHECK_NEAR(cGray.g, 0.299f, 1e-4f);
    CHECK_NEAR(cGray.b, 0.299f, 1e-4f);
    CHECK_NEAR(cGray.a, 0.6f, 1e-4f);

    Flash2DShader flash;
    in.color = {0.0f, 0.2f, 0.4f, 0.5f};
    u.fragParams = defaultSoftFragParams("2d_flash");
    u.fragParams[0] = 1.0f; u.fragParams[1] = 1.0f; u.fragParams[2] = 1.0f; u.fragParams[4] = 0.5f;
    const glm::vec4 cFlash = flash.fragmentShader(&in, &u);
    CHECK_NEAR(cFlash.r, 0.5f, 1e-4f);
    CHECK_NEAR(cFlash.g, 0.6f, 1e-4f);
    CHECK_NEAR(cFlash.b, 0.7f, 1e-4f);
    CHECK_NEAR(cFlash.a, 0.5f, 1e-4f);
}

TEST_CASE("graphics/soft 3d lambert and blinn-phong compute directional lighting") {
    Uniform3D u;
    FragmentAttrib in{};
    in.color = {0.5f, 0.25f, 0.1f, 1.0f};
    in.normal = {0.0f, 0.0f, 1.0f};
    in.worldPos = {0.0f, 0.0f, 0.0f};

    // 光与视线都沿 +Z 正对法线：ndotl = 1，halfway = (0,0,1)，dot(n,h) = 1
    u.fragParams = defaultSoftFragParams("3d_lambert");
    u.fragParams[0] = 0.0f; u.fragParams[1] = 0.0f; u.fragParams[2] = 1.0f; u.fragParams[3] = 1.0f;
    u.fragParams[4] = 0.2f; u.fragParams[5] = 0.2f; u.fragParams[6] = 0.2f;
    u.fragParams[8] = 0.0f; u.fragParams[9] = 0.0f; u.fragParams[10] = 10.0f;

    LambertLight3DShader lambert;
    const glm::vec4 cLam = lambert.fragmentShader(&in, &u);
    CHECK_NEAR(cLam.r, 0.5f * 1.2f, 1e-4f);
    CHECK_NEAR(cLam.g, 0.25f * 1.2f, 1e-4f);
    CHECK_NEAR(cLam.b, 0.1f * 1.2f, 1e-4f);

    BlinnPhongLight3DShader bp;
    u.fragParams = defaultSoftFragParams("3d_blinn_phong"); // 自带 shininess=32、高光强度=0.5
    u.fragParams[0] = 0.0f; u.fragParams[1] = 0.0f; u.fragParams[2] = 1.0f; u.fragParams[3] = 1.0f;
    u.fragParams[4] = 0.2f; u.fragParams[5] = 0.2f; u.fragParams[6] = 0.2f;
    u.fragParams[8] = 0.0f; u.fragParams[9] = 0.0f; u.fragParams[10] = 10.0f;
    const glm::vec4 cBp = bp.fragmentShader(&in, &u);
    // p1.w = fragParams[7] 保持默认 32，p2.w = fragParams[11] 默认 0.5，dot(n,h)=1 -> spec = 0.5
    CHECK_NEAR(cBp.r, 0.5f * 1.2f + 0.5f, 1e-4f);
    CHECK_NEAR(cBp.g, 0.25f * 1.2f + 0.5f, 1e-4f);
    CHECK_NEAR(cBp.b, 0.1f * 1.2f + 0.5f, 1e-4f);
}

TEST_CASE("graphics/soft 3d rim toon fog normal depth match GLSL semantics") {
    Uniform3D u;
    FragmentAttrib in{};
    in.color = {1.0f, 1.0f, 1.0f, 1.0f};
    in.worldPos = {0, 0, 0};
    u.fragParams = defaultSoftFragParams("3d_rim");

    RimLight3DShader rim;
    // 法线正对视线：rim = 0
    in.normal = {0, 0, 1};
    u.fragParams[0] = 0; u.fragParams[1] = 1; u.fragParams[2] = 0; // 光沿 +Y 与法线垂直 -> diffuse = 0
    u.fragParams[8] = 0; u.fragParams[9] = 0; u.fragParams[10] = 10;
    u.fragParams[12] = 0.3f; u.fragParams[13] = 0.8f; u.fragParams[14] = 1.0f; u.fragParams[15] = 2.0f;
    const glm::vec4 cFront = rim.fragmentShader(&in, &u);
    CHECK_NEAR(cFront.r, 0.2f, 1e-4f); // 只剩环境光 0.2，无边缘光
    // 法线侧对视线：dot(n,v)=0 -> rim = 1^2 = 1，加边缘光色
    in.normal = {1, 0, 0};
    const glm::vec4 cEdge = rim.fragmentShader(&in, &u);
    CHECK_NEAR(cEdge.r, 0.2f + 0.3f, 1e-4f);
    CHECK_NEAR(cEdge.g, 0.2f + 0.8f, 1e-4f);

    ToonLight3DShader toon;
    u.fragParams = defaultSoftFragParams("3d_toon"); // steps = 3, ambient = 0.25
    u.fragParams[0] = 0; u.fragParams[1] = 0; u.fragParams[2] = 1;
    u.fragParams[8] = 0; u.fragParams[9] = 0; u.fragParams[10] = 10;
    // 构造法线与光夹角使 ndotl = 0.6 -> band = (floor(1.8)+0.5)/3 = 0.5
    in.normal = {0, static_cast<float>(std::sqrt(1.0 - 0.36)), 0.6f};
    const glm::vec4 cToon = toon.fragmentShader(&in, &u);
    CHECK_NEAR(cToon.r, 0.25f + 0.5f, 1e-4f);

    FogLight3DShader fog;
    u.fragParams = defaultSoftFragParams("3d_fog");
    u.fragParams[12] = 10.0f; u.fragParams[13] = 30.0f; // start=10, end=30
    u.fragParams[8] = 0.5f; u.fragParams[9] = 0.6f; u.fragParams[10] = 0.7f; // 雾色
    in.normal = {0, 0, 1};
    u.fragParams[0] = 0; u.fragParams[1] = 0; u.fragParams[2] = 1; // ndotl = 1
    in.viewDepth = 10.0f; // 起始处无雾
    const glm::vec4 cFog0 = fog.fragmentShader(&in, &u);
    CHECK_NEAR(cFog0.r, 1.0f * (0.22f + 0.85f), 1e-3f);
    in.viewDepth = 30.0f; // 远端全雾
    const glm::vec4 cFog1 = fog.fragmentShader(&in, &u);
    CHECK_NEAR(cFog1.r, 0.5f, 1e-3f);
    CHECK_NEAR(cFog1.g, 0.6f, 1e-3f);
    CHECK_NEAR(cFog1.b, 0.7f, 1e-3f);

    NormalDebug3DShader normalShader;
    in.normal = {0, 0, 1};
    const glm::vec4 cN = normalShader.fragmentShader(&in, &u);
    CHECK_NEAR(cN.r, 0.5f, 1e-4f);
    CHECK_NEAR(cN.g, 0.5f, 1e-4f);
    CHECK_NEAR(cN.b, 1.0f, 1e-4f);

    Depth3DShader depthShader;
    u.fragParams = defaultSoftFragParams("3d_depth"); // p0.x = 50
    in.viewDepth = 25.0f;
    const glm::vec4 cD = depthShader.fragmentShader(&in, &u);
    CHECK_NEAR(cD.r, 0.5f, 1e-4f);
    CHECK_NEAR(cD.g, 0.5f, 1e-4f);
}

TEST_CASE("graphics/soft headless 2D renders mesh-less sprites with z_order layering and shader_pipeline") {
    ecs::Scene scene;
    const Entity cam = ecs::createEntity(&scene);
    ecs::setComponent<Transform2DComp>(&scene, cam, Transform2DComp{Transform2D{{0, 0}, 0.0f, {1, 1}}, nullptr});
    ecs::setComponent<Camera2DComp>(&scene, cam, Camera2DComp{128.0f, 96.0f, "soft2d"});

    // 贴图 16x16 纯蓝；放在相机左侧 x=-32（屏幕中心 x=64-32=32），位置即精灵中心
    SDL_Surface* blueSurf = makeSolidSurface(16, 16, {0, 0, 255, 255});
    const Entity e1 = ecs::createEntity(&scene);
    ecs::setComponent<Transform2DComp>(&scene, e1, Transform2DComp{Transform2D{{-32, 0}, 0.0f, {1, 1}}, nullptr});
    ecs::setComponent<Drawable2DFlag>(&scene, e1, Drawable2DFlag{1, make2DMaterial(blueSurf), Mesh{}});

    // 同位置更高 z_order 的精灵：白贴图经 2d_tint 染成纯红（p0=(1,0,0,1)），应盖住低 z 的蓝块
    SDL_Surface* whiteSurf = makeSolidSurface(16, 16, {255, 255, 255, 255});
    Material tintMat = make2DMaterial(whiteSurf, "2d_tint");
    std::array<float, 16> redParams{};
    redParams[0] = 1.0f; redParams[1] = 0.0f; redParams[2] = 0.0f; redParams[3] = 1.0f;
    tintMat.passRecipeMap["frag_params"] = redParams;
    const Entity e2 = ecs::createEntity(&scene);
    ecs::setComponent<Transform2DComp>(&scene, e2, Transform2DComp{Transform2D{{-32, 0}, 0.0f, {1, 1}}, nullptr});
    ecs::setComponent<Drawable2DFlag>(&scene, e2, Drawable2DFlag{5, tintMat, Mesh{}});

    // 另一位置 (x=+32 -> 屏幕 x=96) 的 2d_grayscale 精灵：彩色贴图置灰后 R=G=B
    SDL_Surface* colorSurf = makeSolidSurface(16, 16, {200, 40, 60, 255});
    Material grayMat = make2DMaterial(colorSurf, "2d_grayscale");
    const Entity e3 = ecs::createEntity(&scene);
    ecs::setComponent<Transform2DComp>(&scene, e3, Transform2DComp{Transform2D{{32, 0}, 0.0f, {1, 1}}, nullptr});
    ecs::setComponent<Drawable2DFlag>(&scene, e3, Drawable2DFlag{2, grayMat, Mesh{}});

    // Enabled=false 的隐藏精灵不应出现（放在 (0,0) 中心处）
    SDL_Surface* greenSurf = makeSolidSurface(16, 16, {0, 255, 0, 255});
    const Entity eHidden = ecs::createEntity(&scene);
    ecs::setComponent<ecs::Enabled>(&scene, eHidden, ecs::Enabled{false});
    ecs::setComponent<Transform2DComp>(&scene, eHidden, Transform2DComp{Transform2D{{0, 0}, 0.0f, {1, 1}}, nullptr});
    ecs::setComponent<Drawable2DFlag>(&scene, eHidden, Drawable2DFlag{9, make2DMaterial(greenSurf), Mesh{}});

    {
        SoftRenderSystem sys(nullptr, 128, 96); // 纯离屏，无窗口
        sys.scene = &scene;
        sys.draw();

        ColorBuffer* target = sys.renderTarget("soft2d");
        CHECK_TRUE(target != nullptr);
        const glm::vec4 cLeft = target->at(32, 48);
        CHECK_NEAR(cLeft.r, 1.0f, 0.03f); // 被 2d_tint 染红的高 z 块覆盖
        CHECK_NEAR(cLeft.g, 0.0f, 0.03f);
        CHECK_NEAR(cLeft.b, 0.0f, 0.03f);

        const glm::vec4 cRight = target->at(96, 48);
        CHECK_NEAR(cRight.r, cRight.g, 0.01f); // 灰度化 R=G=B
        CHECK_NEAR(cRight.g, cRight.b, 0.01f);
        CHECK_TRUE(cRight.r > 0.1f);

        const glm::vec4 cCenter = target->at(64, 48);
        CHECK_NEAR(cCenter.g, 0.0f, 0.02f); // Enabled=false 的绿色块未画出

        // 无窗口离屏落盘闭环：写 PNG 到临时文件 -> 读回校验尺寸 -> 删除临时产物
        const std::string pngPath = "soft_headless_roundtrip_test.png";
        CHECK_TRUE(sys.saveFramePng(pngPath));
        SDL_Surface* reloaded = IMG_Load(pngPath.c_str());
        CHECK_TRUE(reloaded != nullptr);
        if (reloaded != nullptr) {
            CHECK_EQ(reloaded->w, 128);
            CHECK_EQ(reloaded->h, 96);
            SDL_DestroySurface(reloaded);
        }
        std::error_code ec;
        std::filesystem::remove(pngPath, ec);

        // 未注册管线名应明确抛异常而非静默画默认色
        auto* d2 = ecs::getComponentPtr<Drawable2DFlag>(&scene, e1);
        d2->material.passRecipeMap["shader_pipeline"] = std::string("not_exist_soft_pipeline");
        CHECK_THROWS_AS(sys.draw(), std::runtime_error);
    }

    destroySurface(blueSurf);
    destroySurface(whiteSurf);
    destroySurface(colorSurf);
    destroySurface(greenSurf);
}

TEST_CASE("graphics/soft headless 3D renders lit vertex mesh without window") {
    ecs::Scene scene;
    const Entity cam = ecs::createEntity(&scene);
    ecs::setComponent<Transform3DComp>(&scene, cam, Transform3DComp{Transform3D{{0, 0, 5}, {0, 0, 0}, {1, 1, 1}}, std::nullopt});
    ecs::setComponent<Camera3DComp>(&scene, cam, Camera3DComp{60.0f, 128.0f / 96.0f, 0.1f, 100.0f, "3d"});

    const Entity tri = ecs::createEntity(&scene);
    ecs::setComponent<Transform3DComp>(&scene, tri, Transform3DComp{Transform3D{{0, 0, 0}, {0, 0, 0}, {1, 1, 1}}, std::nullopt});
    Mesh mesh;
    VertexAttrib3D v0{{-1, -1, 0}, {0, 0}, {0.8f, 0.3f, 0.2f, 1.0f}, {0, 0, 1}};
    VertexAttrib3D v1{{1, -1, 0}, {1, 0}, {0.8f, 0.3f, 0.2f, 1.0f}, {0, 0, 1}};
    VertexAttrib3D v2{{0, 1, 0}, {0.5f, 1}, {0.8f, 0.3f, 0.2f, 1.0f}, {0, 0, 1}};
    mesh.vertices = {v0, v1, v2};
    mesh.indices = {{0, 1, 2}};
    Material m3d;
    m3d.passRecipeMap["3dprocess"] = SoftRecipe{"3d_pipeline", {255, 255, 255, 255}, nullptr};
    ecs::setComponent<Drawable3DFlag>(&scene, tri, Drawable3DFlag{m3d, mesh});

    SoftRenderSystem sys(nullptr, 128, 96);
    sys.scene = &scene;
    sys.draw();

    ColorBuffer* t3d = sys.renderTarget("3d");
    CHECK_TRUE(t3d != nullptr);
    const glm::vec4 center = t3d->at(64, 48);
    CHECK_NEAR(center.r, 0.8f, 0.05f);
    CHECK_NEAR(center.g, 0.3f, 0.05f);
    CHECK_NEAR(center.b, 0.2f, 0.05f);
}
