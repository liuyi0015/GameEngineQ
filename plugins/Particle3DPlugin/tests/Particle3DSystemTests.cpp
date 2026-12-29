#include "TestFramework.h"

#include <array>
#include <cstring>
#include <string>
#include <vector>

#include "Particle3DSystem.h"
#include "ecs/BaseComponents.h"
#include "ecs/Scene.h"
#include "ecs/Util.h"
#include "ecs/comps/RenderComponents.h"
#include "ecs/systems/render-chain/Upload3DPass.h"
#include "ecs/util/TransformSceneUtil.h"

namespace {
    Entity makeEmitter(ecs::Scene& scene, const Particle3DEmitterComp& config) {
        const Entity emitter = ecs::createEntity(&scene);
        ecs::setComponent<Particle3DEmitterComp>(&scene, emitter, config);
        ecs::setComponent<Transform3DComp>(&scene, emitter,
            Transform3DComp{{{2.0f, 3.0f, 4.0f}, {0.0f, 0.0f, 0.0f}, {1.0f, 1.0f, 1.0f}}});
        return emitter;
    }

    std::vector<Vertex3D> unpackedVertices(const Mesh& mesh) {
        std::vector<Vertex3D> out(mesh.vertexCount());
        if (!out.empty()) std::memcpy(out.data(), mesh.packedVertices.data(), mesh.packedVertices.size());
        return out;
    }
}

TEST_CASE("particle3d/burst uses a fixed pool and never creates particle entities") {
    Particle3DSystem system;
    ecs::Scene scene;
    ecs::ExecutionOrders orders;
    ecs::addSystem(&scene, &system, orders);
    scene.start();

    Particle3DEmitterComp config;
    config.capacity = 4;
    const Entity emitter = makeEmitter(scene, config);
    const size_t entityCount = scene.aliveEntities.size();

    CHECK_EQ(system.burst(emitter, 3), 3u);
    CHECK_EQ(system.aliveCount(emitter), 3u);
    CHECK_EQ(system.burst(emitter, 9), 1u);
    CHECK_EQ(system.aliveCount(emitter), 4u);
    CHECK_EQ(scene.aliveEntities.size(), entityCount);
    CHECK_EQ(system.poolCount(), 1u);

    system.update(0.0);
    const auto* drawable = ecs::getComponentPtr<Drawable3DFlag>(&scene, emitter);
    CHECK_TRUE(drawable != nullptr);
    CHECK_EQ(drawable->mesh.vertexCount(), 16u);
    CHECK_EQ(drawable->mesh.indices.size(), 8u);
    CHECK_EQ(drawable->mesh.packedStride, sizeof(Vertex3D));
    CHECK_EQ(drawable->mesh.revision, 1u);

    system.clear(emitter);
    CHECK_EQ(system.aliveCount(emitter), 0u);
    CHECK_EQ(drawable->mesh.vertexCount(), 0u);
    CHECK_EQ(drawable->mesh.revision, 2u);
    scene.end();
}

TEST_CASE("particle3d/update expires particles and applies deterministic continuous emission") {
    Particle3DSystem system;
    ecs::Scene scene;
    ecs::ExecutionOrders orders;
    ecs::addSystem(&scene, &system, orders);
    scene.start();

    Particle3DEmitterComp config;
    config.capacity = 16;
    config.emissionRate = 10.0f;
    config.lifetimeMin = 0.20f;
    config.lifetimeMax = 0.20f;
    const Entity emitter = makeEmitter(scene, config);

    system.update(0.15);
    CHECK_EQ(system.aliveCount(emitter), 1u);
    CHECK_EQ(ecs::getComponentPtr<Drawable3DFlag>(&scene, emitter)->mesh.revision, 1u);
    system.update(0.05);
    CHECK_EQ(system.aliveCount(emitter), 2u); // 第一颗年龄 0.05s，新发射一颗
    system.update(0.05);
    CHECK_EQ(system.aliveCount(emitter), 2u); // 0.15s 的余数继续累计，不吞掉分数粒子
    system.update(0.15);
    CHECK_EQ(system.aliveCount(emitter), 2u); // 两颗到期，同帧按余数补发两颗

    config.emissionRate = 0.0f;
    config.playing = false;
    ecs::setComponent<Particle3DEmitterComp>(&scene, emitter, config);
    system.update(0.20);
    CHECK_EQ(system.aliveCount(emitter), 0u);
    system.update(1.0);
    CHECK_EQ(system.aliveCount(emitter), 0u);
    CHECK_EQ(system.burst(emitter, 2), 2u); // playing=false 只暂停持续发射，不禁止显式爆发
    scene.end();
}

TEST_CASE("particle3d/reused unlit material receives particle blend intensity") {
    Particle3DSystem system;
    ecs::Scene scene;
    ecs::ExecutionOrders orders;
    ecs::addSystem(&scene, &system, orders);
    scene.start();

    Particle3DEmitterComp config;
    config.capacity = 2;
    config.blendMode = Particle3DBlendMode::Additive;
    const Entity emitter = makeEmitter(scene, config);
    std::array<float, 16> unlitParams{};
    unlitParams[0] = 0.8f;
    unlitParams[1] = 0.7f;
    unlitParams[2] = 0.6f;
    unlitParams[3] = 1.0f;
    unlitParams[4] = 0.0f; // 普通 unlit 材质常用值，但不能直接带给粒子。
    Drawable3DFlag drawable;
    drawable.material.passRecipeMap["shader_pipeline"] = std::string("3d_tex_unlit");
    drawable.material.passRecipeMap["frag_params"] = unlitParams;
    ecs::setComponent<Drawable3DFlag>(&scene, emitter, drawable);

    system.update(0.0);
    auto* material = &ecs::getComponentPtr<Drawable3DFlag>(&scene, emitter)->material;
    auto params = std::any_cast<std::array<float, 16>>(material->passRecipeMap.at("frag_params"));
    CHECK_NEAR(params[0], 0.8f, 1e-6f);
    CHECK_NEAR(params[4], 2.4f, 1e-6f);

    params[4] = 3.1f;
    material->passRecipeMap["frag_params"] = params;
    system.update(0.0);
    params = std::any_cast<std::array<float, 16>>(material->passRecipeMap.at("frag_params"));
    CHECK_NEAR(params[4], 3.1f, 1e-6f); // 同管线不覆盖运行中自定义倍率。

    config.blendMode = Particle3DBlendMode::Alpha;
    ecs::setComponent<Particle3DEmitterComp>(&scene, emitter, config);
    system.update(0.0);
    material = &ecs::getComponentPtr<Drawable3DFlag>(&scene, emitter)->material;
    params = std::any_cast<std::array<float, 16>>(material->passRecipeMap.at("frag_params"));
    CHECK_NEAR(params[4], 1.0f, 1e-6f);
    scene.end();
}

TEST_CASE("particle3d/same seed produces identical billboard mesh and advances revision") {
    Particle3DSystem systemA;
    Particle3DSystem systemB;
    ecs::Scene sceneA;
    ecs::Scene sceneB;
    ecs::ExecutionOrders orders;
    ecs::addSystem(&sceneA, &systemA, orders);
    ecs::addSystem(&sceneB, &systemB, orders);
    sceneA.start();
    sceneB.start();

    Particle3DEmitterComp config;
    config.capacity = 8;
    config.seed = 42;
    const Entity emitterA = makeEmitter(sceneA, config);
    const Entity emitterB = makeEmitter(sceneB, config);
    CHECK_EQ(systemA.burst(emitterA, 3), 3u);
    CHECK_EQ(systemB.burst(emitterB, 3), 3u);
    systemA.update(0.0);
    systemB.update(0.0);

    const auto* drawableA = ecs::getComponentPtr<Drawable3DFlag>(&sceneA, emitterA);
    const auto* drawableB = ecs::getComponentPtr<Drawable3DFlag>(&sceneB, emitterB);
    CHECK_TRUE(drawableA->mesh.packedVertices == drawableB->mesh.packedVertices);
    CHECK_TRUE(drawableA->mesh.indices == drawableB->mesh.indices);
    const std::vector<Vertex3D> vertices = unpackedVertices(drawableA->mesh);
    CHECK_NEAR(vertices[0].pos.x, 2.0f - config.sizeStart * 0.5f, 1e-5f);
    CHECK_NEAR(vertices[0].pos.y, 3.0f - config.sizeStart * 0.5f, 1e-5f);
    CHECK_NEAR(vertices[0].pos.z, 4.0f, 1e-5f);

    const uint64_t oldRevision = drawableA->mesh.revision;
    systemA.update(0.016);
    CHECK_TRUE(drawableA->mesh.revision > oldRevision);

    ecs::destroyEntity(&sceneA, emitterA);
    systemA.update(0.0);
    CHECK_EQ(systemA.poolCount(), 0u);
    sceneA.end();
    sceneB.end();
}
