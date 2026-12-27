#include "TestFramework.h"

#include <cmath>
#include <limits>
#include <vector>

#include "ecs/Scene.h"
#include "ecs/Util.h"
#include "ecs/BaseComponents.h"
#include "ecs/comps/LightComponents.h"
#include "ecs/comps/RenderComponents.h"
#include "ecs/systems/render-chain/Upload3DPass.h"
#include "ecs/util/TransformSceneUtil.h"
#include "raytrace/RaySceneBuilder.h"
#include "raytrace/RayTracer.h"

namespace {
    // 独立暴力 Möller–Trumbore 最近求交（与 BVH 实现对拍）
    bool bruteClosest(const std::vector<RayTriangle>& tris, const glm::vec3& origin, const glm::vec3& dir,
                      float tMin, float& ioTMax, int& outIdx) {
        bool hit = false;
        for (size_t i = 0; i < tris.size(); ++i) {
            const auto& t = tris[i];
            const glm::vec3 e1 = t.v1 - t.v0, e2 = t.v2 - t.v0;
            const glm::vec3 p = glm::cross(dir, e2);
            const float det = glm::dot(e1, p);
            if (std::abs(det) < 1e-9f) continue;
            const float inv = 1.0f / det;
            const glm::vec3 tv = origin - t.v0;
            const float u = glm::dot(tv, p) * inv;
            if (u < 0.0f || u > 1.0f) continue;
            const glm::vec3 q = glm::cross(tv, e1);
            const float v = glm::dot(dir, q) * inv;
            if (v < 0.0f || u + v > 1.0f) continue;
            const float dist = glm::dot(e2, q) * inv;
            if (dist >= tMin && dist < ioTMax) {
                ioTMax = dist;
                outIdx = static_cast<int>(i);
                hit = true;
            }
        }
        return hit;
    }

    // 往 snapshot 加一个水平矩形平面（双三角形，法线朝上或朝下）
    void addHorizontalQuad(RaySceneSnapshot& snap, float cx, float cz, float y, float halfSize, int matIndex) {
        const glm::vec3 a(cx - halfSize, y, cz - halfSize);
        const glm::vec3 b(cx + halfSize, y, cz - halfSize);
        const glm::vec3 c(cx + halfSize, y, cz + halfSize);
        const glm::vec3 d(cx - halfSize, y, cz + halfSize);
        RayTriangle t1{};
        t1.v0 = a; t1.v1 = c; t1.v2 = b;
        t1.n0 = t1.n1 = t1.n2 = {0, 1, 0};
        t1.uv0 = {0, 0}; t1.uv1 = {1, 1}; t1.uv2 = {1, 0};
        t1.materialIndex = matIndex;
        RayTriangle t2{};
        t2.v0 = a; t2.v1 = d; t2.v2 = c;
        t2.n0 = t2.n1 = t2.n2 = {0, 1, 0};
        t2.uv0 = {0, 0}; t2.uv1 = {0, 1}; t2.uv2 = {1, 1};
        t2.materialIndex = matIndex;
        snap.triangles.push_back(t1);
        snap.triangles.push_back(t2);
    }

    // 往 snapshot 加一个竖直平面（面朝 +Z）
    void addVerticalQuad(RaySceneSnapshot& snap, float cx, float cy, float cz, float halfW, float halfH,
                         int matIndex) {
        const glm::vec3 tl(cx - halfW, cy + halfH, cz), tr(cx + halfW, cy + halfH, cz);
        const glm::vec3 br(cx + halfW, cy - halfH, cz), bl(cx - halfW, cy - halfH, cz);
        RayTriangle t1{};
        t1.v0 = tl; t1.v1 = br; t1.v2 = tr;
        t1.n0 = t1.n1 = t1.n2 = {0, 0, 1};
        t1.uv0 = {0, 0}; t1.uv1 = {1, 1}; t1.uv2 = {1, 0};
        t1.materialIndex = matIndex;
        RayTriangle t2{};
        t2.v0 = tl; t2.v1 = bl; t2.v2 = br;
        t2.n0 = t2.n1 = t2.n2 = {0, 0, 1};
        t2.uv0 = {0, 0}; t2.uv1 = {0, 1}; t2.uv2 = {1, 1};
        t2.materialIndex = matIndex;
        snap.triangles.push_back(t1);
        snap.triangles.push_back(t2);
    }

    // 构造一个长方体 12 个三角形的近似（用于遮挡测试盒子）
    void addBoxApprox(RaySceneSnapshot& snap, const glm::vec3& center, const glm::vec3& half, int matIndex) {
        const float x0 = center.x - half.x, x1 = center.x + half.x;
        const float y0 = center.y - half.y, y1 = center.y + half.y;
        const float z0 = center.z - half.z, z1 = center.z + half.z;
        const glm::vec3 p[8] = {
            {x0,y0,z0},{x1,y0,z0},{x1,y1,z0},{x0,y1,z0},
            {x0,y0,z1},{x1,y0,z1},{x1,y1,z1},{x0,y1,z1}
        };
        const int faces[6][4] = {
            {0,1,2,3},{5,4,7,6},{4,0,3,7},{1,5,6,2},{3,2,6,7},{4,5,1,0}
        };
        for (const auto& f : faces) {
            RayTriangle a{}, b{};
            a.v0 = p[f[0]]; a.v1 = p[f[1]]; a.v2 = p[f[2]];
            b.v0 = p[f[0]]; b.v1 = p[f[2]]; b.v2 = p[f[3]];
            glm::vec3 n = glm::normalize(glm::cross(a.v1 - a.v0, a.v2 - a.v0));
            a.n0 = a.n1 = a.n2 = n; b.n0 = b.n1 = b.n2 = n;
            a.materialIndex = b.materialIndex = matIndex;
            snap.triangles.push_back(a);
            snap.triangles.push_back(b);
        }
    }

    double regionMeanLuma(const RayImage& img, int cx, int cy, int radius) {
        double sum = 0.0;
        int n = 0;
        for (int y = std::max(0, cy - radius); y <= std::min(img.height - 1, cy + radius); ++y) {
            for (int x = std::max(0, cx - radius); x <= std::min(img.width - 1, cx + radius); ++x) {
                uint8_t r, g, b;
                img.getPixelRGB(x, y, r, g, b);
                sum += (0.299 * r + 0.587 * g + 0.114 * b);
                ++n;
            }
        }
        return n > 0 ? sum / n : 0.0;
    }
}

TEST_CASE("raytrace/BVH matches brute-force closest hit and occlusion on random triangles and rays") {
    std::vector<RayTriangle> tris;
    uint32_t seed = 987654321u;
    auto rnd = [&seed]() {
        seed = seed * 1664525u + 1013904223u;
        return static_cast<float>((seed >> 8) & 0xFFFF) / 65535.0f;
    };
    for (int i = 0; i < 80; ++i) {
        RayTriangle t{};
        t.v0 = {(rnd() - 0.5f) * 16.0f, (rnd() - 0.5f) * 16.0f, (rnd() - 0.5f) * 16.0f};
        t.v1 = t.v0 + glm::vec3(rnd() * 2.0f, rnd() * 2.0f, rnd() * 2.0f);
        t.v2 = t.v0 + glm::vec3(rnd() * 2.0f - 1.0f, rnd() * 2.0f, rnd() * 2.0f - 1.0f);
        tris.push_back(t);
    }
    RayBvh bvh(tris);
    for (int r = 0; r < 500; ++r) {
        const glm::vec3 origin((rnd() - 0.5f) * 30.0f, (rnd() - 0.5f) * 30.0f, (rnd() - 0.5f) * 30.0f);
        const glm::vec3 dir = glm::normalize(glm::vec3(rnd() - 0.5f, rnd() - 0.5f, rnd() - 0.5f) + glm::vec3(0.001f));
        float tBrute = std::numeric_limits<float>::infinity(), tBvh = std::numeric_limits<float>::infinity();
        int idxBrute = -1;
        RayHit hit{};
        const bool hitBrute = bruteClosest(tris, origin, dir, 1e-4f, tBrute, idxBrute);
        const bool hitBvh = bvh.intersectClosest(origin, dir, 1e-4f, tBvh, hit);
        CHECK_TRUE(hitBrute == hitBvh);
        if (hitBrute) {
            CHECK_NEAR(tBrute, tBvh, 1e-3);
            const bool occBrute = tBrute < 12.0f;
            CHECK_TRUE(occBrute == bvh.occluded(origin, dir, 1e-4f, 12.0f));
        }
    }
}

TEST_CASE("raytrace/parallel light shadow darkens ground and disappears when occluder removed") {
    RaySceneSnapshot snap;
    addHorizontalQuad(snap, 0.0f, 0.0f, 0.0f, 20.0f, 0); // 地面 mat 0
    RayMaterialData groundMat{};
    groundMat.params.tint = {0.8f, 0.8f, 0.8f};
    groundMat.params.specularStrength = 0.0f;
    snap.materials[0] = groundMat;

    addBoxApprox(snap, {0.0f, 4.0f, 0.0f}, {2.2f, 0.3f, 2.2f}, 0); // 悬空挡板盒子
    RayLight sun{};
    sun.type = 0;
    sun.direction = glm::normalize(glm::vec3(0.0f, -1.0f, 0.0f));
    sun.intensity = 1.6f;
    snap.lights.push_back(sun);

    snap.settings.width = 160;
    snap.settings.height = 120;
    snap.settings.cameraPos = {0.0f, 10.0f, 12.0f};
    snap.settings.cameraForward = glm::normalize(glm::vec3(0.0f, -10.0f, -12.0f));
    snap.settings.ambient = {0.08f, 0.08f, 0.08f};
    snap.settings.shadowSamples = 8;
    snap.settings.threadCount = 2;

    RayImage withShadow = renderRayTrace(snap);
    // 阴影中心在原点 (0,0,0) 对应画面中央 (80,60) 附近；对比删除挡板后的同位置亮度
    snap.triangles.resize(2); // 只保留地面
    RayImage withoutOccluder = renderRayTrace(snap);

    const double shadowLuma = regionMeanLuma(withShadow, 80, 60, 4);
    const double openLuma = regionMeanLuma(withoutOccluder, 80, 60, 4);
    CHECK_TRUE(shadowLuma < openLuma * 0.5); // 阴影区亮度不到无遮挡一半
    CHECK_TRUE(openLuma > 80.0);             // 无遮挡地面被平行光充分照亮
}

TEST_CASE("raytrace/mirror reflection shows red object that diffuse-only floor cannot show") {
    RaySceneSnapshot snap;
    addHorizontalQuad(snap, 0.0f, 0.0f, 0.0f, 12.0f, 0); // 镜面地面 mat 0
    RayMaterialData mirrorMat{};
    mirrorMat.params.reflectivity = 1.0f; // 纯镜子：着色完全来自反射射线
    mirrorMat.params.specularStrength = 0.0f;
    snap.materials[0] = mirrorMat;

    // 纯红色竖直卡片（只用颜色材质，顶点色在收集器填；这里直接写 c 值）
    addVerticalQuad(snap, 0.0f, 3.0f, -6.0f, 1.6f, 1.6f, 1);
    snap.materials.push_back(RayMaterialData{});
    RayMaterial cardMat{};
    cardMat.tint = {1.0f, 0.0f, 0.0f}; // 纯红 albedo
    cardMat.specularStrength = 0.0f;
    snap.materials[1].params = cardMat;
    for (size_t i = 2; i < snap.triangles.size(); ++i) {
        snap.triangles[i].c0 = snap.triangles[i].c1 = snap.triangles[i].c2 = {1, 0, 0};
    }

    RayLight point{};
    point.type = 1;
    point.position = {0.0f, 5.0f, -3.5f}; // 照亮红卡片
    point.color = {1, 1, 1};
    point.intensity = 12.0f;
    point.range = 25.0f;
    snap.lights.push_back(point);

    snap.settings.width = 120;
    snap.settings.height = 100;
    snap.settings.cameraPos = {0.0f, 4.0f, 9.0f};
    snap.settings.cameraForward = glm::normalize(glm::vec3(0.0f, -2.0f, -12.0f));
    snap.settings.ambient = {0.0f, 0.0f, 0.0f}; // 环境光关闭，排除环境光干扰
    snap.settings.skyTop = snap.settings.skyBottom = {0.0f, 0.0f, 0.0f};
    snap.settings.threadCount = 1;

    auto countStrongRed = [](const RayImage& img) {
        int count = 0;
        for (int y = img.height / 2 + 10; y < img.height; ++y) {
            for (int x = 0; x < img.width; ++x) {
                uint8_t r, g, b;
                img.getPixelRGB(x, y, r, g, b);
                if (r > 120 && r > g * 3 && r > b * 3) ++count;
            }
        }
        return count;
    };

    const RayImage mirrorImg = renderRayTrace(snap);
    CHECK_TRUE(countStrongRed(mirrorImg) > 15); // 镜子反射出明显红色像块

    // 对照：镜子 reflectivity=0（普通漫反射地面，反射为 0）不应出现镜面里的红色像块
    snap.materials[0].params.reflectivity = 0.0f;
    const RayImage diffuseImg = renderRayTrace(snap);
    CHECK_TRUE(countStrongRed(diffuseImg) < countStrongRed(mirrorImg) / 4);
}

TEST_CASE("raytrace/texture UV orientation maps left of texture to left of quad") {
    RaySceneSnapshot snap;
    addVerticalQuad(snap, 0.0f, 2.0f, 0.0f, 2.0f, 2.0f, 0); // x in [-2,2], y in [0,4], z=0
    RayTexture tex{};
    tex.width = 8; tex.height = 8;
    tex.rgba.assign(8 * 8 * 4, 255);
    for (int y = 0; y < 8; ++y) {
        for (int x = 0; x < 8; ++x) {
            const size_t off = static_cast<size_t>(y * 8 + x) * 4;
            if (x < 4) { tex.rgba[off] = 255; tex.rgba[off + 1] = 0; tex.rgba[off + 2] = 0; } // 左半红
            else { tex.rgba[off] = 0; tex.rgba[off + 1] = 0; tex.rgba[off + 2] = 255; }        // 右半蓝
        }
    }
    snap.textures.push_back(tex);
    RayMaterialData mat{};
    mat.textureIndex = 0;
    mat.params.specularStrength = 0.0f;
    snap.materials[0] = mat;

    snap.settings.width = 160;
    snap.settings.height = 120;
    snap.settings.cameraPos = {0.0f, 2.0f, 8.0f};
    snap.settings.cameraForward = {0.0f, 0.0f, -1.0f};
    snap.settings.cameraUp = {0.0f, 1.0f, 0.0f};
    snap.settings.ambient = {1.0f, 1.0f, 1.0f}; // 纯环境光：颜色完全由贴图决定
    snap.settings.threadCount = 1;

    const RayImage img = renderRayTrace(snap);
    uint8_t r1, g1, b1, r2, g2, b2;
    CHECK_TRUE(img.getPixelRGB(55, 60, r1, g1, b1));   // 画面偏左（对应 u<0.5）
    CHECK_TRUE(img.getPixelRGB(105, 60, r2, g2, b2));  // 画面偏右（对应 u>0.5）
    CHECK_TRUE(r1 > 180 && b1 < 60);
    CHECK_TRUE(b2 > 180 && r2 < 60);
}

TEST_CASE("raytrace/ECS snapshot collects transform lights texture copies and validates errors") {
    ecs::Scene scene;
    Entity cam = ecs::createEntity(&scene);
    ecs::setComponent<Transform3DComp>(&scene, cam, Transform3DComp{{{0, 2, 8}, {0, 0, 0}, {1, 1, 1}}});
    Entity sun = ecs::createEntity(&scene);
    ecs::setComponent<DirectionalLightComp>(&scene, sun, DirectionalLightComp{});

    SDL_Surface* surf = SDL_CreateSurface(4, 4, SDL_PIXELFORMAT_RGBA32);
    SDL_FillSurfaceRect(surf, nullptr, SDL_MapSurfaceRGBA(surf, 10, 200, 30, 255));

    Entity quad = ecs::createEntity(&scene);
    ecs::setComponent<Transform3DComp>(&scene, quad, Transform3DComp{{{0, 2, -3}, {0, 0, 0}, {1, 1, 1}}});
    Mesh mesh;
    for (int i = 0; i < 4; ++i) {
        Vertex3D v{};
        v.pos = {i % 2 == 0 ? -1.0f : 1.0f, i < 2 ? -0.5f : 0.5f, 0.0f};
        v.uv = {i % 2 == 0 ? 0.0f : 1.0f, i < 2 ? 0.0f : 1.0f};
        v.normal = {0, 0, 1};
        mesh.vertices.push_back(v);
    }
    mesh.indices = {{0, 2, 1}, {1, 2, 3}};
    Drawable3DFlag flag{};
    flag.mesh = mesh;
    flag.material.passRecipeMap["3dprocess"] = SoftRecipe{"", {255, 255, 255, 255}, surf};
    RayMaterial rm{};
    rm.reflectivity = 0.4f;
    flag.material.passRecipeMap["ray_material"] = rm;
    ecs::setComponent<Drawable3DFlag>(&scene, quad, flag);

    RayRenderSettings settings;
    settings.width = 64; settings.height = 48;
    RaySceneSnapshot snapshot;
    std::string err;
    CHECK_TRUE(buildRaySceneSnapshot(&scene, cam, settings, snapshot, &err));
    CHECK_EQ(snapshot.triangles.size(), 2u);
    CHECK_EQ(snapshot.lights.size(), 1u);
    CHECK_NEAR(snapshot.settings.cameraPos.z, 8.0f, 1e-4f);
    CHECK_NEAR(snapshot.triangles[0].v0.x, -1.0f, 1e-4f); // 局部 x=-1 加实体平移 0 = -1
    CHECK_NEAR(snapshot.triangles[0].v0.y, 1.5f, 1e-4f);  // 局部 y=-0.5 加实体平移 2 = 1.5
    CHECK_NEAR(snapshot.materials.back().params.reflectivity, 0.4f, 1e-4f);
    CHECK_TRUE(snapshot.materials.back().textureIndex >= 0);

    // 快照自带贴图拷贝：销毁外部 SDL_Surface 后依然能正常渲染
    SDL_DestroySurface(surf);
    snapshot.settings.ambient = {1, 1, 1};
    snapshot.lights.clear();
    const RayImage img = renderRayTrace(snapshot);
    uint8_t r = 0, g = 0, b = 0;
    CHECK_TRUE(img.getPixelRGB(32, 24, r, g, b));
    CHECK_TRUE(g > r && g > b); // 采到贴图的绿色

    // Enabled{false} 的几何不参与收集
    ecs::setComponent<ecs::Enabled>(&scene, quad, ecs::Enabled{false});
    CHECK_TRUE(buildRaySceneSnapshot(&scene, cam, settings, snapshot, &err));
    CHECK_EQ(snapshot.triangles.size(), 0u);
    ecs::setComponent<ecs::Enabled>(&scene, quad, ecs::Enabled{true});

    // 不支持的顶点类型直接抛 std::runtime_error
    Drawable3DFlag badFlag{};
    badFlag.mesh.vertices.push_back(123);
    badFlag.mesh.indices = {{0, 0, 0}};
    Entity badE = ecs::createEntity(&scene);
    ecs::setComponent<Drawable3DFlag>(&scene, badE, badFlag);
    CHECK_THROWS_AS(buildRaySceneSnapshot(&scene, cam, settings, snapshot, &err), std::runtime_error);
    ecs::destroyEntity(&scene, badE);

    // 相机实体不存在返回 false 并带错误信息
    CHECK_FALSE(buildRaySceneSnapshot(&scene, 9999, settings, snapshot, &err));
    CHECK_FALSE(err.empty());
}

TEST_CASE("raytrace/multithread rendering is bit-identical to single thread") {
    RaySceneSnapshot snap;
    addHorizontalQuad(snap, 0.0f, 0.0f, 0.0f, 10.0f, 0);
    RayMaterialData mirror{};
    mirror.params.reflectivity = 0.6f;
    snap.materials[0] = mirror;
    addBoxApprox(snap, {1.0f, 1.2f, -2.0f}, {0.8f, 1.2f, 0.8f}, 1);
    snap.materials.push_back(RayMaterialData{});
    RayLight sun{};
    sun.direction = glm::normalize(glm::vec3(0.4f, -1.0f, 0.3f));
    sun.intensity = 1.5f;
    snap.lights.push_back(sun);
    snap.settings.width = 96;
    snap.settings.height = 72;
    snap.settings.shadowSamples = 4;
    snap.settings.aoSamples = 8;
    snap.settings.cameraPos = {0.0f, 5.0f, 9.0f};
    snap.settings.cameraForward = {0.0f, -0.45f, -1.0f};

    snap.settings.threadCount = 1;
    const RayImage single = renderRayTrace(snap);
    snap.settings.threadCount = 4;
    const RayImage multi = renderRayTrace(snap);
    CHECK_TRUE(single.pixels == multi.pixels); // 逐字节完全一致
}
