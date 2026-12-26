#include "PhysicsSandboxScene.h"

#include <array>
#include <cmath>
#include <iostream>
#include <stdexcept>

#include "SDL3/SDL_scancode.h"
#include "glm/common.hpp"
#include "glm/geometric.hpp"
#include "glm/trigonometric.hpp"

#include "core/Context.hpp"
#include "core/EventBus.h"
#include "core/ResourceManager.hpp"
#include "ecs/BaseComponents.h"
#include "ecs/Util.h"
#include "ecs/comps/LightComponents.h"
#include "ecs/comps/RenderComponents.h"
#include "ecs/systems/render-chain/Upload3DPass.h"
#include "ecs/systems/render-chain/SdlGpuRenderSystem.h"
#include "ecs/util/TransformSceneUtil.h"
#include "input/InputState.h"
#include "Physics3DComponents.h"
#include "SDL3_image/SDL_image.h"
#include "3d-systems/CameraControlSystem.h"
#include "transform/transform3d/Transform3DUtil.h"

namespace {
    Material makeTexMaterial(const std::string& pipeline, SDL_Surface* surface,
                             const glm::vec4& tint = {1, 1, 1, 1}) {
        Material m;
        m.passRecipeMap["shader_pipeline"] = pipeline;
        m.passRecipeMap["3dprocess"] = SoftRecipe{pipeline, {255, 255, 255, 255}, surface};
        std::array<float, 16> params{};
        params[0] = tint.r; params[1] = tint.g; params[2] = tint.b; params[3] = tint.a;
        params[7] = 24.0f;  // shininess
        params[11] = 0.25f; // 高光强度
        m.passRecipeMap["frag_params"] = params;
        return m;
    }

    // 每面独立 4 顶点立方体网格（尺寸 size，中心在原点），UV 按 uvRepeat 缩放。
    Mesh makeBoxMesh(glm::vec3 size, glm::vec2 uvScale, glm::vec4 color = {1, 1, 1, 1}) {
        const glm::vec3 h = size * 0.5f;
        const glm::vec3 normals[6] = {
            {0, 0, 1}, {0, 0, -1}, {1, 0, 0}, {-1, 0, 0}, {0, 1, 0}, {0, -1, 0}
        };
        const glm::vec3 corners[6][4] = {
            {{-h.x,-h.y,h.z}, {h.x,-h.y,h.z}, {h.x,h.y,h.z}, {-h.x,h.y,h.z}},
            {{h.x,-h.y,-h.z}, {-h.x,-h.y,-h.z}, {-h.x,h.y,-h.z}, {h.x,h.y,-h.z}},
            {{h.x,-h.y,h.z}, {h.x,-h.y,-h.z}, {h.x,h.y,-h.z}, {h.x,h.y,h.z}},
            {{-h.x,-h.y,-h.z}, {-h.x,-h.y,h.z}, {-h.x,h.y,h.z}, {-h.x,h.y,-h.z}},
            {{-h.x,h.y,h.z}, {h.x,h.y,h.z}, {h.x,h.y,-h.z}, {-h.x,h.y,-h.z}},
            {{-h.x,-h.y,-h.z}, {h.x,-h.y,-h.z}, {h.x,-h.y,h.z}, {-h.x,-h.y,h.z}}
        };
        const glm::vec2 uv[4] = {{0, 1}, {1, 1}, {1, 0}, {0, 0}};
        Mesh mesh;
        for (int f = 0; f < 6; ++f) {
            const int base = static_cast<int>(mesh.vertices.size());
            for (int k = 0; k < 4; ++k) {
                Vertex3D v{};
                v.pos = corners[f][k];
                v.color = color;
                v.normal = normals[f];
                v.uv = {uv[k].x * uvScale.x, uv[k].y * uvScale.y};
                mesh.vertices.emplace_back(v);
            }
            mesh.indices.emplace_back(base + 0, base + 1, base + 2);
            mesh.indices.emplace_back(base + 0, base + 2, base + 3);
        }
        return mesh;
    }

    // 经纬 UV 球网格（中心在原点，与物理 Sphere 碰撞体完全同心）。
    Mesh makeSphereMesh(float radius, int segments = 24, int rings = 16, glm::vec4 color = {1, 1, 1, 1}) {
        std::vector<std::vector<Vertex3D>> grid(rings + 1, std::vector<Vertex3D>(segments + 1));
        for (int r = 0; r <= rings; ++r) {
            const float v = static_cast<float>(r) / rings;
            const float phi = v * 3.14159265f; // 0 北极 -> pi 南极
            for (int s = 0; s <= segments; ++s) {
                const float u = static_cast<float>(s) / segments;
                const float theta = u * 6.2831853f;
                const glm::vec3 n(std::cos(theta) * std::sin(phi), std::cos(phi), std::sin(theta) * std::sin(phi));
                Vertex3D vert{};
                vert.pos = n * radius;
                vert.normal = n;
                vert.uv = {u, v}; // v=0 在球顶，与引擎贴图顶部一致
                vert.color = color;
                grid[r][s] = vert;
            }
        }
        Mesh mesh;
        for (int r = 0; r < rings; ++r) {
            for (int s = 0; s < segments; ++s) {
                const int base = static_cast<int>(mesh.vertices.size());
                mesh.vertices.push_back(grid[r][s]);
                mesh.vertices.push_back(grid[r][s + 1]);
                mesh.vertices.push_back(grid[r + 1][s + 1]);
                mesh.vertices.push_back(grid[r + 1][s]);
                mesh.indices.emplace_back(base + 0, base + 2, base + 1);
                mesh.indices.emplace_back(base + 0, base + 3, base + 2);
            }
        }
        return mesh;
    }

    Entity addStaticBox(ecs::Scene* scene, const glm::vec3& pos, glm::vec3 size,
                        SDL_Surface* surface, float friction = 0.7f) {
        Entity e = ecs::createEntity(scene);
        ecs::setComponent<ecs::Enabled>(scene, e, ecs::Enabled{true});
        ecs::setComponent<Transform3DComp>(scene, e, Transform3DComp{{{pos.x, pos.y, pos.z}, {0, 0, 0}, {1, 1, 1}}});
        RigidBody3DComp rb{};
        rb.bodyType = b3_staticBody;
        rb.shape = PhysicsShape3D::Box;
        rb.halfExtents = size * 0.5f;
        rb.friction = friction;
        ecs::setComponent<RigidBody3DComp>(scene, e, rb);
        ecs::setComponent<Drawable3DFlag>(scene, e, Drawable3DFlag{
            makeTexMaterial("3d_tex_lambert", surface), makeBoxMesh(size, {size.x * 0.18f, size.z * 0.18f})});
        return e;
    }
}

PhysicsCannonSystem::PhysicsCannonSystem(Physics3DSystem* physicsSystem, Entity cameraEntity)
    : physics(physicsSystem), cameraEntity(cameraEntity) {}

void PhysicsCannonSystem::start() {
    fireRequested = false;
    mouseSubscribeId = EventBus::getInstance().subscribe("input.mousebutton", [this](std::any param) {
        const auto& event = std::any_cast<const SDL_MouseButtonEvent&>(param);
        if (event.type == SDL_EVENT_MOUSE_BUTTON_DOWN && event.button == SDL_BUTTON_LEFT) {
            fireRequested = true;
        }
    });
}

void PhysicsCannonSystem::end() {
    EventBus::getInstance().unsubscribe(mouseSubscribeId);
    mouseSubscribeId = 0;
    fireRequested = false;
}

void PhysicsCannonSystem::clearDynamicBodies() {
    // 显式立即清理：先当刻销毁 box3d 刚体，再立即销毁 ECS 实体（不留幽灵碰撞体、不走延迟队列）。
    for (Entity entity : dynamicEntities) {
        physics->removeBody(entity);
        ecs::destroyEntity(scene, entity);
    }
    dynamicEntities.clear();
}

void PhysicsCannonSystem::rebuildSceneBodies() {
    clearDynamicBodies();

    // 叠叠乐积木塔：8 层交替 90° 叠放，每层 3 根彩色大理石长条
    const glm::vec4 palette[6] = {
        {1.0f, 0.38f, 0.36f, 1.0f}, // 珊瑚红
        {0.35f, 0.72f, 1.0f, 1.0f}, // 天蓝
        {0.38f, 0.95f, 0.52f, 1.0f},// 翠绿
        {1.0f, 0.82f, 0.28f, 1.0f}, // 金黄
        {0.75f, 0.48f, 1.0f, 1.0f}, // 紫罗兰
        {1.0f, 0.58f, 0.25f, 1.0f}  // 暖橙
    };
    SDL_Surface* marble = ResourceManager::getInstance().getCache<SDL_Surface*>().get("marble-tex");
    const glm::vec3 center(0.0f, 0.0f, -14.0f);
    const float blockLen = 3.2f, blockH = 0.7f, blockW = 0.82f;
    const glm::vec3 halfSize(blockLen * 0.5f, blockH * 0.5f, blockW * 0.5f);

    for (int layer = 0; layer < 8; ++layer) {
        const bool alongX = (layer % 2 == 0);
        const float y = blockH * 0.5f + layer * (blockH + 0.01f);
        for (int k = -1; k <= 1; ++k) {
            Entity e = ecs::createEntity(scene);
            ecs::setComponent<ecs::Enabled>(scene, e, ecs::Enabled{true});
            ecs::setComponent<ecs::Name>(scene, e, ecs::Name{"tower_block"});
            const glm::vec3 pos = center + (alongX ? glm::vec3(0, y, k * (blockW + 0.01f))
                                                  : glm::vec3(k * (blockW + 0.01f), y, 0));
            const float yaw = alongX ? 0.0f : 90.0f;
            ecs::setComponent<Transform3DComp>(scene, e,
                Transform3DComp{{{pos.x, pos.y, pos.z}, {0, yaw, 0}, {1, 1, 1}}});

            RigidBody3DComp rb{};
            rb.bodyType = b3_dynamicBody;
            rb.shape = PhysicsShape3D::Box;
            rb.halfExtents = halfSize;
            rb.mass = 1.2f;
            rb.friction = 0.45f;
            rb.restitution = 0.08f;
            rb.linearDamping = 0.02f;
            ecs::setComponent<RigidBody3DComp>(scene, e, rb);

            const glm::vec4 col = palette[(layer + k + 6) % 6];
            // 旋转 90° 时本地长轴仍在 X，网格与碰撞盒尺寸一致
            Mesh mesh = makeBoxMesh(halfSize * 2.0f, {1.0f, 1.0f}, col);
            ecs::setComponent<Drawable3DFlag>(scene, e,
                Drawable3DFlag{makeTexMaterial("3d_tex_blinn_phong", marble, col), std::move(mesh)});
            dynamicEntities.push_back(e);
        }
    }
}

void PhysicsCannonSystem::fireBall() {
    if (scene == nullptr || physics == nullptr) return;
    const auto* camTransform = ecs::getComponentPtr<Transform3DComp>(scene, cameraEntity);
    if (camTransform == nullptr) return;

    const glm::mat4 camRot = Transform3DUtil::matRotate(glm::radians(camTransform->transform.rotation));
    const glm::vec3 forward = glm::normalize(glm::vec3(camRot * glm::vec4(0, 0, -1, 0)));
    const glm::vec3 spawnPos = camTransform->transform.position + forward * 2.2f - glm::vec3(0, 0.8f, 0);

    SDL_Surface* marble = ResourceManager::getInstance().getCache<SDL_Surface*>().get("marble-tex");
    Entity ball = ecs::createEntity(scene);
    ecs::setComponent<ecs::Enabled>(scene, ball, ecs::Enabled{true});
    ecs::setComponent<ecs::Name>(scene, ball, ecs::Name{"cannon_ball"});
    ecs::setComponent<Transform3DComp>(scene, ball,
        Transform3DComp{{{spawnPos.x, spawnPos.y, spawnPos.z}, {0, 0, 0}, {1, 1, 1}}});

    const float radius = 0.72f;
    RigidBody3DComp rb{};
    rb.bodyType = b3_dynamicBody;
    rb.shape = PhysicsShape3D::Sphere;
    rb.radius = radius;
    rb.mass = 8.0f; // 重球冲击塔
    rb.friction = 0.4f;
    rb.restitution = 0.35f; // 弹力大理石球
    rb.linearDamping = 0.01f;
    ecs::setComponent<RigidBody3DComp>(scene, ball, rb);

    ecs::setComponent<Drawable3DFlag>(scene, ball, Drawable3DFlag{
        makeTexMaterial("3d_tex_blinn_phong", marble, {1.0f, 0.92f, 0.7f, 1.0f}),
        makeSphereMesh(radius, 24, 16)});

    // 立即施加初速度（内部确保刚体当刻创建，不等下一帧）
    physics->setLinearVelocity(ball, forward * 46.0f);
    dynamicEntities.push_back(ball);

    // 场上最多保留 40 颗球：超出时显式销毁最早发射的球
    int ballCount = 0;
    for (Entity e : dynamicEntities) {
        const auto* n = ecs::getComponentPtr<ecs::Name>(scene, e);
        if (n != nullptr && n->value == "cannon_ball") ++ballCount;
    }
    while (ballCount > 40) {
        // 找最早一颗球移除
        auto it = dynamicEntities.begin();
        for (; it != dynamicEntities.end(); ++it) {
            const auto* n = ecs::getComponentPtr<ecs::Name>(scene, *it);
            if (n != nullptr && n->value == "cannon_ball") break;
        }
        if (it == dynamicEntities.end()) break;
        physics->removeBody(*it);
        ecs::destroyEntity(scene, *it);
        dynamicEntities.erase(it);
        --ballCount;
    }
}

void PhysicsCannonSystem::update(double deltaTime) {
    (void)deltaTime;
    if (InputState::isPressed(SDL_SCANCODE_R)) {
        rebuildSceneBodies();
        return;
    }
    if (fireRequested || InputState::isPressed(SDL_SCANCODE_SPACE)) {
        fireRequested = false;
        fireBall();
    }
}

PhysicsSandboxScene::PhysicsSandboxScene(PhysicsCannonSystem* cannonSystem,
                                         Physics3DSystem* physicsSystem,
                                         SdlGpuRenderSystem* renderSystem,
                                         CameraControlSystem* cameraControlSystem,
                                         Entity& outCameraEntity) {
    // 显式顺序：cannon 逻辑(fixed 0) -> 相机控制(fixed 5) -> 物理步进(fixed 10) -> 渲染(draw)
    ecs::addSystem(this, cannonSystem, {0, 0, 0, 0, 0});
    ecs::addSystem(this, cameraControlSystem, {0, 0, 5, 5, 0});
    ecs::addSystem(this, physicsSystem, {0, 0, 0, 10, 0});
    ecs::addSystem(this, renderSystem, {});

    // 资源：大理石贴图若未加载则加载进 ResourceManager
    auto& surfCache = ResourceManager::getInstance().getCache<SDL_Surface*>();
    if (!surfCache.contains("marble-tex")) {
        SDL_Surface* s = IMG_Load("assets/texture/marble.png");
        if (s == nullptr) throw std::runtime_error(std::string("贴图加载失败 marble.png: ") + SDL_GetError());
        surfCache.set("marble-tex", s);
    }
    if (!surfCache.contains("tile-tex")) {
        SDL_Surface* s = IMG_Load("assets/texture/tile_floor.png");
        if (s == nullptr) throw std::runtime_error(std::string("贴图加载失败 tile_floor.png: ") + SDL_GetError());
        surfCache.set("tile-tex", s);
    }
    SDL_Surface* tile = surfCache.get("tile-tex");

    // 静态地面：顶面恰好 y=0（碰撞体半尺寸 {25,0.5,25} 中心 y=-0.5，网格尺寸 50×1×50 中心一致）
    {
        Entity ground = ecs::createEntity(this);
        ecs::setComponent<ecs::Enabled>(this, ground, ecs::Enabled{true});
        ecs::setComponent<ecs::Name>(this, ground, ecs::Name{"physics_ground"});
        ecs::setComponent<Transform3DComp>(this, ground, Transform3DComp{{{0, -0.5f, -5.0f}, {0, 0, 0}, {1, 1, 1}}});
        RigidBody3DComp rb{};
        rb.bodyType = b3_staticBody;
        rb.shape = PhysicsShape3D::Box;
        rb.halfExtents = {25.0f, 0.5f, 25.0f};
        rb.friction = 0.8f;
        ecs::setComponent<RigidBody3DComp>(this, ground, rb);
        ecs::setComponent<Drawable3DFlag>(this, ground,
            Drawable3DFlag{makeTexMaterial("3d_tex_lambert", tile), makeBoxMesh({50, 1, 50}, {10.0f, 10.0f})});
    }
    // 四周矮围栏（挡住滚远的球和积木）
    addStaticBox(this, {-24.5f, 1.0f, -5.0f}, {1.0f, 2.0f, 50.0f}, tile);
    addStaticBox(this, { 24.5f, 1.0f, -5.0f}, {1.0f, 2.0f, 50.0f}, tile);
    addStaticBox(this, {0.0f, 1.0f, -29.5f}, {50.0f, 2.0f, 1.0f}, tile);
    addStaticBox(this, {0.0f, 1.0f, 19.5f}, {50.0f, 2.0f, 1.0f}, tile);

    // 平行光 + 一盏淡蓝补光
    {
        Entity sun = ecs::createEntity(this);
        ecs::setComponent<ecs::Enabled>(this, sun, ecs::Enabled{true});
        DirectionalLightComp dir{};
        dir.direction = {-0.45f, -0.85f, -0.3f};
        dir.color = {1.0f, 0.96f, 0.9f};
        dir.intensity = 1.1f;
        ecs::setComponent<DirectionalLightComp>(this, sun, dir);

        Entity fill = ecs::createEntity(this);
        ecs::setComponent<ecs::Enabled>(this, fill, ecs::Enabled{true});
        ecs::setComponent<Transform3DComp>(this, fill, Transform3DComp{{{0, 10, 10}, {0, 0, 0}, {1, 1, 1}}});
        PointLightComp pl{};
        pl.color = {0.55f, 0.75f, 1.0f};
        pl.intensity = 1.5f;
        pl.range = 50.0f;
        ecs::setComponent<PointLightComp>(this, fill, pl);
    }

    // 相机：看向积木塔中心
    Entity camera = ecs::createEntity(this);
    ecs::setComponent<ecs::Enabled>(this, camera, ecs::Enabled{true});
    ecs::setComponent<Transform3DComp>(this, camera, Transform3DComp{{{0.0f, 13.0f, 15.0f}, {-17.5f, 0, 0}, {1, 1, 1}}});
    float aspect = 1200.0f / 900.0f;
    try {
        SDL_Window* win = ApplicationContext::getInstance().get<SDL_Window*>("window");
        int ww = 0, wh = 0;
        SDL_GetWindowSize(win, &ww, &wh);
        if (ww > 0 && wh > 0) aspect = static_cast<float>(ww) / static_cast<float>(wh);
    } catch (const std::exception&) {
    }
    ecs::setComponent<Camera3DComp>(this, camera, {50.0f, aspect, 0.1f, 300.0f, "swapchain"});
    cameraControlSystem->camera = camera;
    outCameraEntity = camera;
    cannonSystem->cameraEntity = camera;

    // 搭塔（在 scene.start 之前生成所有实体，保证 Physics3DSystem::start 一次性建齐刚体）
    cannonSystem->scene = this;
    cannonSystem->rebuildSceneBodies();
}

PhysicsSandboxScene::~PhysicsSandboxScene() {
    std::cout << "析构PhysicsSandboxScene" << std::endl;
}
