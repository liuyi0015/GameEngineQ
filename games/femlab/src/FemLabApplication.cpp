#include "FemLabApplication.h"

#include <algorithm>
#include <cmath>
#include <iomanip>
#include <optional>
#include <sstream>
#include <stdexcept>
#include <vector>

#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>

#include "ecs/BaseComponents.h"
#include "ecs/Util.h"
#include "ecs/comps/RenderComponents.h"
#include "ecs/util/TransformSceneUtil.h"
#include "ecs/systems/soft-render-blueprint/RenderComponents.h"
#include "ecs/systems/soft-render-blueprint/SoftRenderSystem.h"
#include "transform/transform3d/Transform3D.h"
#include "transform/transform3d/Transform3DUtil.h"

namespace {

Material softMaterial(const std::string& shader = "3d_lambert") {
    Material material;
    material.passRecipeMap["shader_pipeline"] = shader;
    return material;
}

glm::vec4 colorMap(double value) {
    const float t = static_cast<float>(std::clamp(value, 0.0, 1.0));
    const glm::vec4 blue{0.08f, 0.20f, 0.80f, 1.0f};
    const glm::vec4 cyan{0.05f, 0.75f, 0.90f, 1.0f};
    const glm::vec4 green{0.20f, 0.78f, 0.28f, 1.0f};
    const glm::vec4 yellow{0.98f, 0.82f, 0.10f, 1.0f};
    const glm::vec4 red{0.90f, 0.08f, 0.05f, 1.0f};
    if (t < 0.25f) return glm::mix(blue, cyan, t * 4.0f);
    if (t < 0.50f) return glm::mix(cyan, green, (t - 0.25f) * 4.0f);
    if (t < 0.75f) return glm::mix(green, yellow, (t - 0.50f) * 4.0f);
    return glm::mix(yellow, red, (t - 0.75f) * 4.0f);
}

Mesh makeBox(const glm::vec3& center, const glm::vec3& size, const glm::vec4& color) {
    const glm::vec3 h = size * 0.5f;
    const glm::vec3 c = center;
    const glm::vec3 normals[6] = {
        {0, 0, 1}, {0, 0, -1}, {1, 0, 0}, {-1, 0, 0}, {0, 1, 0}, {0, -1, 0},
    };
    const glm::vec3 corners[6][4] = {
        {c + glm::vec3(-h.x,-h.y,h.z), c + glm::vec3(h.x,-h.y,h.z), c + glm::vec3(h.x,h.y,h.z), c + glm::vec3(-h.x,h.y,h.z)},
        {c + glm::vec3(h.x,-h.y,-h.z), c + glm::vec3(-h.x,-h.y,-h.z), c + glm::vec3(-h.x,h.y,-h.z), c + glm::vec3(h.x,h.y,-h.z)},
        {c + glm::vec3(h.x,-h.y,h.z), c + glm::vec3(h.x,-h.y,-h.z), c + glm::vec3(h.x,h.y,-h.z), c + glm::vec3(-h.x,h.y,h.z)},
        {c + glm::vec3(-h.x,h.y,h.z), c + glm::vec3(h.x,-h.y,h.z), c + glm::vec3(h.x,h.y,-h.z), c + glm::vec3(-h.x,-h.y,h.z)},
        {c + glm::vec3(-h.x,h.y,h.z), c + glm::vec3(h.x,h.y,h.z), c + glm::vec3(h.x,h.y,-h.z), c + glm::vec3(-h.x,h.y,-h.z)},
        {c + glm::vec3(-h.x,-h.y,-h.z), c + glm::vec3(-h.x,h.y,-h.z), c + glm::vec3(-h.x,-h.y,h.z), c + glm::vec3(h.x,-h.y,h.z)},
    };
    Mesh mesh;
    for (int face = 0; face < 6; ++face) {
        const int base = static_cast<int>(mesh.vertices.size());
        for (int corner = 0; corner < 4; ++corner) {
            VertexAttrib3D vertex{};
            vertex.pos = corners[face][corner];
            vertex.normal = normals[face];
            vertex.color = color;
            mesh.vertices.emplace_back(vertex);
        }
        mesh.indices.emplace_back(base, base + 1, base + 2);
        mesh.indices.emplace_back(base, base + 2, base + 3);
    }
    return mesh;
}

Mesh makeGround() {
    Mesh mesh;
    auto quad = [&mesh](const glm::vec3& a, const glm::vec3& b,
                        const glm::vec3& c, const glm::vec3& d,
                        const glm::vec4& color) {
        const int base = static_cast<int>(mesh.vertices.size());
        for (const glm::vec3& p : {a, b, c, d}) {
            VertexAttrib3D v{};
            v.pos = p;
            v.normal = {0, 1, 0};
            v.color = color;
            mesh.vertices.emplace_back(v);
        }
        mesh.indices.emplace_back(base, base + 2, base + 1);
        mesh.indices.emplace_back(base, base + 2, base + 3);
    };
    constexpr float y = -1.05f;
    quad({-3, y, -3}, {5, y, -3}, {5, y, 3}, {-3, y, 3}, {0.075f, 0.09f, 0.12f, 1});
    const glm::vec4 lineColor{0.13f, 0.17f, 0.22f, 1};
    for (int i = -6; i <= 10; ++i) {
        const float x = i * 0.5f;
        quad({x - 0.006f, y + 0.001f, -3}, {x + 0.006f, y + 0.001f, -3},
             {x + 0.006f, y + 0.001f, 3}, {x - 0.006f, y + 0.001f, 3}, lineColor);
    }
    for (int i = -6; i <= 6; ++i) {
        const float z = i * 0.5f;
        quad({-3, y + 0.001f, z - 0.006f}, {5, y + 0.001f, z - 0.006f},
             {5, y + 0.001f, z + 0.006f}, {-3, y + 0.001f, z + 0.006f}, lineColor);
    }
    return mesh;
}

} // namespace

FemLabApplication::FemLabApplication(int widthValue, int heightValue,
                                     fem::CaseConditions conditions)
    : width(widthValue), height(heightValue), caseConditions(std::move(conditions)),
      renderer(std::make_unique<SoftRenderSystem>(nullptr, widthValue, heightValue)) {
}

FemLabApplication::~FemLabApplication() {
    if (font != nullptr) TTF_CloseFont(font);
    if (titleFont != nullptr) TTF_CloseFont(titleFont);
}

void FemLabApplication::init() {
    if (caseConditions.steps <= 0 || !(caseConditions.timeStep > 0.0)) {
        throw std::invalid_argument("FemLab: steps and timeStep must be positive");
    }
    solver.buildBeam(caseConditions.beam);
    solver.setGravity(caseConditions.gravity);
    font = TTF_OpenFont("assets/font/1.ttf", 17);
    titleFont = TTF_OpenFont("assets/font/1.ttf", 25);
    if (font == nullptr || titleFont == nullptr) {
        throw std::runtime_error(std::string("FemLab: cannot load assets/font/1.ttf: ") + SDL_GetError());
    }
    buildScene();
    ecs::addSystem(&scene, renderer.get(), {});
    scene.start();
    updateCamera();
    updateBeamMesh();
}

void FemLabApplication::buildScene() {
    camera3d = ecs::createEntity(&scene);
    ecs::setComponent<Transform3DComp>(&scene, camera3d,
        Transform3DComp{Transform3D{{0, 0, 5}, {0, 0, 0}, {1, 1, 1}}, std::nullopt});
    ecs::setComponent<Camera3DComp>(&scene, camera3d,
        Camera3DComp{46.0f, static_cast<float>(width) / height, 0.05f, 100.0f,
                     "fem3d", {0.025f, 0.035f, 0.055f, 1.0f}});

    beamEntity = ecs::createEntity(&scene);
    ecs::setComponent<Transform3DComp>(&scene, beamEntity,
        Transform3DComp{Transform3D{}, std::nullopt});
    ecs::setComponent<Drawable3DFlag>(&scene, beamEntity,
        Drawable3DFlag{softMaterial("3d_blinn_phong"), Mesh{}});

    groundEntity = ecs::createEntity(&scene);
    ecs::setComponent<Transform3DComp>(&scene, groundEntity,
        Transform3DComp{Transform3D{}, std::nullopt});
    ecs::setComponent<Drawable3DFlag>(&scene, groundEntity,
        Drawable3DFlag{softMaterial(), makeGround()});

    supportEntity = ecs::createEntity(&scene);
    ecs::setComponent<Transform3DComp>(&scene, supportEntity,
        Transform3DComp{Transform3D{}, std::nullopt});
    ecs::setComponent<Drawable3DFlag>(&scene, supportEntity,
        Drawable3DFlag{softMaterial("3d_blinn_phong"),
                       makeBox({-0.11f, 0.0f, 0.0f}, {0.20f, 0.86f, 0.86f},
                               {0.30f, 0.34f, 0.42f, 1.0f})});
}

void FemLabApplication::updateCamera() {
    const float yawRadians = glm::radians(yaw);
    const float pitchRadians = glm::radians(pitch);
    const glm::dvec3 offset(
        distance * std::cos(pitchRadians) * std::sin(yawRadians),
        distance * std::sin(pitchRadians),
        distance * std::cos(pitchRadians) * std::cos(yawRadians));
    cameraPosition = cameraTarget + offset;
    view = glm::lookAt(cameraPosition, cameraTarget, glm::dvec3(0, 1, 0));
    auto* transform = ecs::getComponentPtr<Transform3DComp>(&scene, camera3d);
    if (transform != nullptr) {
        transform->transform = Transform3DUtil::matrixToTransform(glm::mat4(glm::inverse(view)));
    }
}

void FemLabApplication::updateBeamMesh() {
    auto* drawable = ecs::getComponentPtr<Drawable3DFlag>(&scene, beamEntity);
    if (drawable == nullptr) return;
    const auto& positions = solver.positions();
    const auto& rest = solver.restPositions();
    std::vector<double> nodeMetric(positions.size(), 0.0);
    std::vector<int> nodeWeights(positions.size(), 0);
    for (const fem::TetraElement& element : solver.elements()) {
        for (const int node : element.nodes) {
            nodeMetric[node] += caseConditions.displacementColor
                ? glm::length(positions[node] - rest[node]) : element.vonMises;
            ++nodeWeights[node];
        }
    }
    double maximum = 1.0e-30;
    for (std::size_t i = 0; i < nodeMetric.size(); ++i) {
        if (nodeWeights[i] > 0) nodeMetric[i] /= nodeWeights[i];
        maximum = std::max(maximum, nodeMetric[i]);
    }

    Mesh mesh;
    mesh.vertices.reserve(solver.surface().size() * 3);
    mesh.indices.reserve(solver.surface().size());
    for (const fem::SurfaceTriangle& triangle : solver.surface()) {
        const glm::ivec3& ids = triangle.nodes;
        const glm::vec3 a(positions[ids.x]);
        const glm::vec3 b(positions[ids.y]);
        const glm::vec3 c(positions[ids.z]);
        glm::vec3 normal = glm::cross(b - a, c - a);
        if (glm::length(normal) > 1.0e-8f) normal = glm::normalize(normal);
        else normal = {0, 1, 0};
        const int base = static_cast<int>(mesh.vertices.size());
        for (const int node : {ids.x, ids.y, ids.z}) {
            VertexAttrib3D vertex{};
            vertex.pos = glm::vec3(positions[node]);
            vertex.normal = normal;
            vertex.color = colorMap(nodeMetric[node] / maximum);
            mesh.vertices.emplace_back(vertex);
        }
        mesh.indices.emplace_back(base, base + 1, base + 2);
    }
    drawable->material.passRecipeMap["wireframe"] = caseConditions.wireframe;
    drawable->mesh = std::move(mesh);
}

void FemLabApplication::updateTipLoad() {
    solver.clearNodeForces();
    const auto& rest = solver.restPositions();
    const auto tipIt = std::max_element(rest.begin(), rest.end(), [](const auto& a, const auto& b) {
        return a.x < b.x;
    });
    const double tipX = tipIt->x;
    std::vector<int> tip;
    for (std::size_t i = 0; i < rest.size(); ++i) {
        if (rest[i].x >= tipX - 1e-9) tip.push_back(static_cast<int>(i));
    }
    if (tip.empty()) return;
    const glm::dvec3 force = caseConditions.totalTipForce / static_cast<double>(tip.size());
    for (const int node : tip) solver.setNodeForce(node, force);
}

void FemLabApplication::fixed_update(double deltaTime) {
    updateTipLoad();
    solver.step(deltaTime);
    if (!solver.finite()) {
        throw std::runtime_error("FemLab: non-finite state detected; case aborted");
    }
}

void FemLabApplication::blendRectangle(int x, int y, int w, int h,
                                       float r, float g, float b, float a) {
    ColorBuffer* target = renderer->swapchainBuffer();
    for (int py = std::max(0, y); py < std::min(height, y + h); ++py) {
        for (int px = std::max(0, x); px < std::min(width, x + w); ++px) {
            const glm::vec4 background = target->at(px, py);
            target->set(px, py, {r * a + background.r * (1 - a),
                                 g * a + background.g * (1 - a),
                                 b * a + background.b * (1 - a), 1.0f});
        }
    }
}

void FemLabApplication::drawText(const std::string& text, int x, int y, bool title) {
    SDL_Surface* surface = TTF_RenderText_Blended(title ? titleFont : font,
        text.c_str(), text.size(), title ? SDL_Color{225, 238, 255, 255}
                                         : SDL_Color{190, 207, 225, 255});
    if (surface == nullptr) return;
    const ColorBuffer source(surface);
    ColorBuffer* target = renderer->swapchainBuffer();
    for (int sy = 0; sy < source.height; ++sy) {
        for (int sx = 0; sx < source.width; ++sx) {
            const glm::vec4 foreground = source.at(sx, sy);
            const glm::vec4 background = target->at(x + sx, y + sy);
            const float alpha = foreground.a;
            target->set(x + sx, y + sy,
                        glm::mix(background, foreground, alpha));
        }
    }
    SDL_DestroySurface(surface);
}

void FemLabApplication::drawHud() {
    blendRectangle(18, 16, 460, 188, 0.025f, 0.04f, 0.065f, 0.88f);
    drawText("FemLab  |  Offline FEM result", 32, 24, true);
    std::ostringstream line;
    line << std::fixed;
    line << solver.material().name << "   E = " << std::setprecision(2)
         << solver.material().youngModulus / 1.0e6 << " MPa   nu = "
         << solver.material().poissonRatio;
    drawText(line.str(), 32, 62);
    line.str(""); line.clear();
    line << solver.restPositions().size() << " nodes  |  " << solver.elements().size()
         << " tetrahedra  |  " << solver.stepCount() << " steps";
    drawText(line.str(), 32, 88);
    line.str(""); line.clear();
    line << "max von Mises  " << std::setprecision(3) << solver.maxVonMises() / 1.0e6
         << " MPa   |   max displacement " << solver.maxDisplacement() * 1000.0 << " mm";
    drawText(line.str(), 32, 114);
    line.str(""); line.clear();
    line << "Cholesky direct   residual " << std::scientific << std::setprecision(2) << solver.residual()
         << "   " << std::fixed << std::setprecision(2) << solver.lastSolveMilliseconds() << " ms";
    drawText(line.str(), 32, 140);
    line.str(""); line.clear();
    line << "tip resultant " << glm::length(caseConditions.totalTipForce) / 1.0e6
         << " MN   |   gravity " << (glm::length(caseConditions.gravity) > 0.0 ? "ON" : "OFF")
         << "   |   " << (caseConditions.displacementColor ? "DISPLACEMENT" : "STRESS") << " color";
    drawText(line.str(), 32, 166);

    blendRectangle(18, height - 82, 800, 64, 0.025f, 0.04f, 0.065f, 0.88f);
    drawText("Fixed x=0 face   |   resultant load distributed over x=max face", 32, height - 72);
    drawText("Linear isotropic / small strain   |   conditions: FemCase.h", 32, height - 44);

    const int legendX = width - 230;
    blendRectangle(legendX - 14, 18, 214, 84, 0.025f, 0.04f, 0.065f, 0.85f);
    drawText(caseConditions.displacementColor ? "Displacement (normalized)" : "von Mises (normalized)", legendX, 24);
    for (int x = 0; x < 180; ++x) {
        const glm::vec4 color = colorMap(x / 179.0);
        blendRectangle(legendX + x, 55, 1, 12, color.r, color.g, color.b, 1.0f);
    }
    drawText("0", legendX, 72);
    drawText("max", legendX + 158, 72);
}

void FemLabApplication::draw() {
    updateCamera();
    updateBeamMesh();
    renderer->drawFrame(false);
    drawHud();
}

bool FemLabApplication::saveFrame(const std::string& path) {
    return renderer->saveFramePng(path);
}
