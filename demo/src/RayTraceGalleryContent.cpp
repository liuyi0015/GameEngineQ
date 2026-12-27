#include "RayTraceGalleryContent.h"
#include "raytrace/RayTraceTypes.h"

#include <cmath>
#include <stdexcept>

#include <glm/common.hpp>
#include <glm/geometric.hpp>
#include <glm/trigonometric.hpp>

#include "SDL3_image/SDL_image.h"
#include "ModelLoader.h"
#include "core/ResourceManager.hpp"
#include "ecs/BaseComponents.h"
#include "ecs/Util.h"
#include "ecs/comps/LightComponents.h"
#include "ecs/comps/RenderComponents.h"
#include "ecs/systems/render-chain/Upload3DPass.h"
#include "transform/transform3d/Transform3DUtil.h"
#include "ecs/util/TransformSceneUtil.h"

namespace {
    Material makeGalleryMaterial(SDL_Surface* surface, float reflectivity, float specularStrength,
                                 const glm::vec4& tint = {1, 1, 1, 1}) {
        Material m;
        if (surface != nullptr) {
            m.passRecipeMap["3dprocess"] = SoftRecipe{"", {255, 255, 255, 255}, surface};
        }
        RayMaterial rm{};
        rm.reflectivity = reflectivity;
        rm.specularStrength = specularStrength;
        rm.shininess = 48.0f;
        rm.tint = {tint.r, tint.g, tint.b};
        m.passRecipeMap["ray_material"] = rm;
        m.passRecipeMap["shader_pipeline"] = std::string("3d_tex_blinn_phong"); // 若用 GPU 3D 画也能识别
        return m;
    }

    Material makeGlassMaterial(const glm::vec3& tint) {
        Material m;
        RayMaterial rm{};
        rm.transparency = 0.88f;
        rm.reflectivity = 0.08f;
        rm.ior = 1.52f;
        rm.specularStrength = 0.4f;
        rm.shininess = 64.0f;
        rm.tint = tint;
        m.passRecipeMap["ray_material"] = rm;
        return m;
    }

    Mesh boxMesh(glm::vec3 size, glm::vec2 uvScale, glm::vec3 color = {1, 1, 1}) {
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
                v.color = {color.r, color.g, color.b, 1.0f};
                v.normal = normals[f];
                v.uv = {uv[k].x * uvScale.x, uv[k].y * uvScale.y};
                mesh.vertices.emplace_back(v);
            }
            mesh.indices.emplace_back(base + 0, base + 1, base + 2);
            mesh.indices.emplace_back(base + 0, base + 2, base + 3);
        }
        return mesh;
    }

    Mesh sphereMesh(float radius, int segments = 36, int rings = 24) {
        Mesh mesh;
        for (int r = 0; r < rings; ++r) {
            for (int s = 0; s < segments; ++s) {
                auto posAt = [&](int rr, int ss) {
                    const float v = static_cast<float>(rr) / rings;
                    const float u = static_cast<float>(ss) / segments;
                    const float phi = v * 3.14159265f;
                    const float theta = u * 6.2831853f;
                    return glm::vec3(std::cos(theta) * std::sin(phi), std::cos(phi), std::sin(theta) * std::sin(phi));
                };
                const glm::vec3 n00 = posAt(r, s), n10 = posAt(r, s + 1);
                const glm::vec3 n11 = posAt(r + 1, s + 1), n01 = posAt(r + 1, s);
                const glm::vec2 uv00(s / (float)segments, r / (float)rings), uv10((s + 1) / (float)segments, r / (float)rings);
                const glm::vec2 uv11((s + 1) / (float)segments, (r + 1) / (float)rings), uv01(s / (float)segments, (r + 1) / (float)rings);
                Vertex3D verts[4] = {
                    {n00 * radius, {1,1,1,1}, n00, uv00},
                    {n11 * radius, {1,1,1,1}, n11, uv11},
                    {n10 * radius, {1,1,1,1}, n10, uv10},
                    {n01 * radius, {1,1,1,1}, n01, uv01}
                };
                const int base = static_cast<int>(mesh.vertices.size());
                mesh.vertices.push_back(verts[0]); mesh.vertices.push_back(verts[1]); mesh.vertices.push_back(verts[2]);
                mesh.vertices.push_back(verts[0]); mesh.vertices.push_back(verts[3]); mesh.vertices.push_back(verts[1]);
                mesh.indices.emplace_back(base + 0, base + 1, base + 2);
                mesh.indices.emplace_back(base + 3, base + 4, base + 5);
            }
        }
        return mesh;
    }

    Mesh bunnyMeshFromObj(const std::string& path, float targetMaxSize) {
        ModelData model;
        std::string err;
        if (!loadObjModel(path, model, &err)) {
            throw std::runtime_error("光追画廊 OBJ 加载失败：" + err);
        }
        // Stanford bunny 为 Z-up：先转 Y-up (x, z, -y) 再做圆柱 UV 与归一化
        glm::vec3 minP(1e30f), maxP(-1e30f);
        for (auto& sub : model.submeshes) {
            for (auto& v : sub.vertices) {
                v.position = {v.position.x, v.position.z, -v.position.y};
                v.normal = {v.normal.x, v.normal.z, -v.normal.y};
                minP = glm::min(minP, v.position);
                maxP = glm::max(maxP, v.position);
            }
        }
        ensureModelUVs(model, ModelUVProjection::Cylindrical);
        const float scale = targetMaxSize / std::max(glm::length(maxP - minP), 1e-5f);
        const glm::vec3 origin((minP.x + maxP.x) * 0.5f, minP.y, (minP.z + maxP.z) * 0.5f);

        Mesh mesh;
        for (const auto& sub : model.submeshes) {
            const int32_t base = static_cast<int32_t>(mesh.vertices.size());
            for (const auto& v : sub.vertices) {
                Vertex3D out{};
                out.pos = (v.position - origin) * scale;
                out.color = {1, 1, 1, 1};
                out.normal = glm::length(v.normal) > 1e-5f ? glm::normalize(v.normal) : glm::vec3(0, 1, 0);
                out.uv = v.uv;
                mesh.vertices.emplace_back(out);
            }
            for (const auto& t : sub.triangles) {
                mesh.indices.emplace_back(base + t.x, base + t.y, base + t.z);
            }
        }
        return mesh;
    }

    Entity addMeshEntity(ecs::Scene* scene, const std::string& name, Mesh mesh, Material material,
                         const glm::vec3& pos, const glm::vec3& rot = {0, 0, 0}) {
        Entity e = ecs::createEntity(scene);
        ecs::setComponent<ecs::Enabled>(scene, e, ecs::Enabled{true});
        ecs::setComponent<ecs::Name>(scene, e, ecs::Name{name});
        ecs::setComponent<Transform3DComp>(scene, e, Transform3DComp{{{pos.x, pos.y, pos.z}, {rot.x, rot.y, rot.z}, {1, 1, 1}}});
        ecs::setComponent<Drawable3DFlag>(scene, e, Drawable3DFlag{std::move(material), std::move(mesh)});
        return e;
    }
}

void buildRayTraceGalleryContent(ecs::Scene* scene, Entity& outCameraEntity) {
    auto& surfCache = ResourceManager::getInstance().getCache<SDL_Surface*>();
    auto loadSurf = [&surfCache](const char* key, const char* path) {
        if (surfCache.contains(key)) return surfCache.get(key);
        SDL_Surface* s = IMG_Load(path);
        if (s == nullptr) throw std::runtime_error(std::string("光追画廊贴图加载失败: ") + path);
        surfCache.set(key, s);
        return s;
    };
    SDL_Surface* marble = loadSurf("marble-tex", "assets/texture/marble.png");
    SDL_Surface* tile = loadSurf("tile-tex", "assets/texture/tile_floor.png");

    // 地面：微反射石砖地面（reflectivity 0.14 映出物体倒影与软阴影）
    Material groundMat = makeGalleryMaterial(tile, 0.14f, 0.18f);
    addMeshEntity(scene, "gallery_ground", boxMesh({40, 0.4f, 40}, {8.0f, 8.0f}),
                  groundMat, {0, -0.2f, 0});

    // 主角：Stanford 大理石兔子（微抛光石材，脚底在 y=0）
    Material bunnyMat = makeGalleryMaterial(marble, 0.08f, 0.35f);
    addMeshEntity(scene, "gallery_bunny", bunnyMeshFromObj("assets/obj/bunny.obj", 5.0f),
                  bunnyMat, {-2.4f, 0.0f, 0.0f}, {0, 32.0f, 0});

    // 镀铬镜面球：高反射率，清晰映出兔子、地面与玻璃球
    Material chrome = makeGalleryMaterial(nullptr, 0.95f, 0.6f, {0.96f, 0.98f, 1.0f, 1.0f});
    addMeshEntity(scene, "chrome_sphere", sphereMesh(1.45f), chrome, {2.6f, 1.45f, 0.8f});

    // 玻璃球：折射率 1.52 透明青玻璃（放中前方，避免与镜面球重叠）
    Material glass = makeGlassMaterial({0.86f, 0.97f, 1.0f});
    addMeshEntity(scene, "glass_sphere", sphereMesh(1.05f), glass, {-0.3f, 1.05f, 3.0f});

    // 暖橙色抛光方块（展示漫反射+高光+微反射的材质层次）
    Material orangeMat = makeGalleryMaterial(marble, 0.22f, 0.3f, {1.0f, 0.55f, 0.25f, 1.0f});
    addMeshEntity(scene, "orange_cube", boxMesh({1.6f, 1.6f, 1.6f}, {1.0f, 1.0f}),
                  orangeMat, {2.2f, 0.8f, 3.6f}, {0, -24.0f, 0});

    // 后排两个装饰圆柱感球体（远处形成层次与软阴影）
    Material blueMat = makeGalleryMaterial(marble, 0.1f, 0.3f, {0.35f, 0.65f, 1.0f, 1.0f});
    addMeshEntity(scene, "blue_orb", sphereMesh(0.85f), blueMat, {-5.8f, 0.85f, -1.6f});

    // 暖色主平行光（软阴影）+ 一盏冷色补光点光
    {
        Entity sun = ecs::createEntity(scene);
        ecs::setComponent<ecs::Enabled>(scene, sun, ecs::Enabled{true});
        DirectionalLightComp dl{};
        dl.direction = glm::normalize(glm::vec3(-0.55f, -0.85f, -0.4f));
        dl.color = {1.0f, 0.95f, 0.88f};
        dl.intensity = 1.45f;
        ecs::setComponent<DirectionalLightComp>(scene, sun, dl);

        Entity fill = ecs::createEntity(scene);
        ecs::setComponent<ecs::Enabled>(scene, fill, ecs::Enabled{true});
        ecs::setComponent<Transform3DComp>(scene, fill, Transform3DComp{{{-6.0f, 5.5f, 5.0f}, {0, 0, 0}, {1, 1, 1}}});
        PointLightComp pl{};
        pl.color = {0.45f, 0.72f, 1.0f};
        pl.intensity = 2.2f;
        pl.range = 28.0f;
        ecs::setComponent<PointLightComp>(scene, fill, pl);
    }

    // 光追相机实体（仅 Transform3DComp，供 buildRaySceneSnapshot 计算视角）
    Entity cam = ecs::createEntity(scene);
    ecs::setComponent<ecs::Enabled>(scene, cam, ecs::Enabled{true});
    ecs::setComponent<ecs::Name>(scene, cam, ecs::Name{"raytrace_camera"});
    // 位置 (4.8, 5.2, 12.8) 看向目标 (0, 1.8, 0)
    const glm::vec3 camPos(4.8f, 5.2f, 12.8f), target(0.0f, 1.8f, 0.0f);
    const glm::vec3 f = glm::normalize(target - camPos);
    const float rx = glm::asin(f.y); // 弧度
    const float ry = std::atan2(-f.x, -f.z);
    ecs::setComponent<Transform3DComp>(scene, cam, Transform3DComp{{
        {camPos.x, camPos.y, camPos.z},
        {glm::degrees(rx), glm::degrees(ry), 0.0f},
        {1, 1, 1}
    }});
    outCameraEntity = cam;
}

