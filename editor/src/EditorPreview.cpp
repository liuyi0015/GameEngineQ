#include "EditorPreview.h"

#include <array>
#include <cmath>
#include <cstdint>
#include <string>
#include <vector>

#include <glm/glm.hpp>
#include <numbers>

#include "ecs/BaseComponents.h"
#include "ecs/Util.h"
#include "ecs/comps/LightComponents.h"
#include "ecs/comps/RenderComponents.h"
#include "ecs/systems/render-chain/Upload3DPass.h"
#include "ecs/util/TransformSceneUtil.h"
#include "graphics/Shape3DBuilder.h"

namespace {

Material litMaterial() {
    Material material;
    material.passRecipeMap["shader_pipeline"] = std::string("3d_tex_lambert");
    return material;
}

void appendTriangle(Mesh& mesh, const glm::vec3& a, const glm::vec3& b, const glm::vec3& c,
                    const glm::vec4& color) {
    const glm::vec3 cross = glm::cross(b - a, c - a);
    const glm::vec3 normal = glm::length(cross) > 1e-8f ? glm::normalize(cross) : glm::vec3(0.0f, 1.0f, 0.0f);
    const int base = static_cast<int>(mesh.vertices.size());
    const glm::vec2 uvs[3]{{0.0f, 0.0f}, {1.0f, 0.0f}, {0.0f, 1.0f}};
    const glm::vec3 points[3]{a, b, c};
    for (int i = 0; i < 3; ++i) {
        Vertex3D vertex;
        vertex.pos = points[i];
        vertex.color = color;
        vertex.normal = normal;
        vertex.uv = uvs[i];
        mesh.vertices.emplace_back(vertex);
    }
    mesh.indices.emplace_back(base, base + 1, base + 2);
}

Mesh boxMesh(const scene_editor::SceneObject& object) {
    Mesh mesh;
    const Shape3D shape = Shape3DBuilder::createCube({0.0f, 0.0f, 0.0f}, 1.0f);
    for (const glm::ivec3& triangle : shape.indices) {
        appendTriangle(mesh,
                       shape.points[triangle.x] * object.size,
                       shape.points[triangle.y] * object.size,
                       shape.points[triangle.z] * object.size,
                       object.color);
    }
    return mesh;
}

Mesh sphereMesh(const scene_editor::SceneObject& object) {
    Mesh mesh;
    const int segments = object.segments;
    const int rings = std::max(3, segments / 2);
    for (int ring = 0; ring <= rings; ++ring) {
        const float v = static_cast<float>(ring) / static_cast<float>(rings);
        const float phi = v * std::numbers::pi_v<float>;
        for (int segment = 0; segment <= segments; ++segment) {
            const float u = static_cast<float>(segment) / static_cast<float>(segments);
            const float theta = u * 2.0f * std::numbers::pi_v<float>;
            const glm::vec3 normal{
                std::sin(phi) * std::cos(theta),
                std::cos(phi),
                std::sin(phi) * std::sin(theta)
            };
            Vertex3D vertex;
            vertex.pos = normal * object.radius;
            vertex.normal = normal;
            vertex.color = object.color;
            vertex.uv = {u, v};
            mesh.vertices.emplace_back(vertex);
        }
    }
    for (int ring = 0; ring < rings; ++ring) {
        for (int segment = 0; segment < segments; ++segment) {
            const int a = ring * (segments + 1) + segment;
            const int b = a + segments + 1;
            mesh.indices.emplace_back(a, b, a + 1);
            mesh.indices.emplace_back(a + 1, b, b + 1);
        }
    }
    return mesh;
}

void appendGridBox(std::vector<Vertex3D>& vertices, std::vector<glm::ivec3>& indices,
                   const glm::vec3& center, const glm::vec3& size, const glm::vec4& color) {
    scene_editor::SceneObject temporary;
    temporary.size = size;
    temporary.color = color;
    Mesh box = boxMesh(temporary);
    const int base = static_cast<int>(vertices.size());
    for (const auto& value : box.vertices) {
        Vertex3D vertex = std::any_cast<Vertex3D>(value);
        vertex.pos += center;
        vertices.push_back(vertex);
    }
    for (const glm::ivec3& triangle : box.indices) {
        indices.emplace_back(triangle.x + base, triangle.y + base, triangle.z + base);
    }
}

Mesh gridMesh() {
    std::vector<Vertex3D> vertices;
    std::vector<glm::ivec3> indices;
    for (int i = -20; i <= 20; ++i) {
        const float p = static_cast<float>(i);
        const bool major = (i % 5) == 0;
        const glm::vec4 color = major ? glm::vec4(0.38f, 0.43f, 0.47f, 1.0f)
                                      : glm::vec4(0.22f, 0.26f, 0.29f, 1.0f);
        appendGridBox(vertices, indices, {p, 0.012f, 0.0f}, {0.018f, 0.018f, 40.0f}, color);
        appendGridBox(vertices, indices, {0.0f, 0.012f, p}, {40.0f, 0.018f, 0.018f}, color);
    }
    Mesh mesh;
    mesh.setPackedVertices(vertices);
    mesh.indices = std::move(indices);
    return mesh;
}

Mesh objectMesh(const scene_editor::SceneObject& object) {
    return object.shape == "sphere" ? sphereMesh(object) : boxMesh(object);
}

} // namespace

EditorPreview::EditorPreview() {
    cameraEntity_ = ecs::createEntity(&scene_);
    ecs::setComponent<ecs::Enabled>(&scene_, cameraEntity_, ecs::Enabled{true});
    ecs::setComponent<ecs::Name>(&scene_, cameraEntity_, ecs::Name{"editor_camera"});
    ecs::setComponent<Transform3DComp>(&scene_, cameraEntity_, Transform3DComp{});
    Camera3DComp camera{};
    camera.fov = 55.0f;
    camera.a = viewportAspect_;
    camera.nearZ = 0.1f;
    camera.farZ = 300.0f;
    camera.clearColor = {0.10f, 0.12f, 0.15f, 1.0f};
    ecs::setComponent<Camera3DComp>(&scene_, cameraEntity_, camera);

    lightEntity_ = ecs::createEntity(&scene_);
    ecs::setComponent<ecs::Enabled>(&scene_, lightEntity_, ecs::Enabled{true});
    ecs::setComponent<DirectionalLightComp>(&scene_, lightEntity_, DirectionalLightComp{});

    gridEntity_ = ecs::createEntity(&scene_);
    ecs::setComponent<ecs::Enabled>(&scene_, gridEntity_, ecs::Enabled{showGrid_});
    ecs::setComponent<ecs::Name>(&scene_, gridEntity_, ecs::Name{"editor_grid"});
    ecs::setComponent<Transform3DComp>(&scene_, gridEntity_, Transform3DComp{});
    ecs::setComponent<Drawable3DFlag>(&scene_, gridEntity_, Drawable3DFlag{litMaterial(), gridMesh()});
}

void EditorPreview::rebuild(const scene_editor::EditorDocument& document) {
    for (const auto& [id, entity] : objectEntities_) {
        (void)id;
        if (ecs::isEntityAlive(&scene_, entity)) ecs::destroyEntity(&scene_, entity);
    }
    objectEntities_.clear();

    for (const scene_editor::SceneObject& object : document.objects()) {
        const Entity entity = ecs::createEntity(&scene_);
        objectEntities_[object.id] = entity;
        ecs::setComponent<ecs::Enabled>(&scene_, entity, ecs::Enabled{object.enabled});
        ecs::setComponent<ecs::Name>(&scene_, entity, ecs::Name{object.name});
        ecs::setComponent<Transform3DComp>(&scene_, entity, Transform3DComp{object.transform, std::nullopt});
        ecs::setComponent<Drawable3DFlag>(&scene_, entity, Drawable3DFlag{litMaterial(), objectMesh(object)});
    }
    for (const scene_editor::SceneObject& object : document.objects()) {
        if (object.parent.empty()) continue;
        auto* transform = ecs::getComponentPtr<Transform3DComp>(&scene_, objectEntities_.at(object.id));
        if (transform != nullptr) transform->parent = objectEntities_.at(object.parent);
    }
    sync(document, viewportAspect_);
}

void EditorPreview::sync(const scene_editor::EditorDocument& document, float viewportAspect) {
    viewportAspect_ = viewportAspect > 0.01f ? viewportAspect : 1.0f;
    for (const scene_editor::SceneObject& object : document.objects()) {
        const auto it = objectEntities_.find(object.id);
        if (it == objectEntities_.end()) continue;
        if (auto* transform = ecs::getComponentPtr<Transform3DComp>(&scene_, it->second)) {
            transform->transform = object.transform;
        }
        if (auto* enabled = ecs::getComponentPtr<ecs::Enabled>(&scene_, it->second)) enabled->value = object.enabled;
    }
    Transform3D cameraTransform;
    cameraTransform.position = document.camera().position;
    cameraTransform.rotation = document.camera().rotation;
    ecs::setComponent<Transform3DComp>(&scene_, cameraEntity_, Transform3DComp{cameraTransform, std::nullopt});
    Camera3DComp camera{};
    camera.fov = document.camera().fov;
    camera.a = viewportAspect_;
    camera.nearZ = document.camera().nearZ;
    camera.farZ = document.camera().farZ;
    camera.clearColor = {0.10f, 0.12f, 0.15f, 1.0f};
    ecs::setComponent<Camera3DComp>(&scene_, cameraEntity_, camera);
    setShowGrid(showGrid_);
}

void EditorPreview::setShowGrid(bool show) {
    showGrid_ = show;
    if (auto* enabled = ecs::getComponentPtr<ecs::Enabled>(&scene_, gridEntity_)) enabled->value = show;
}
