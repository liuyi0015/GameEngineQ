#pragma once

#include <memory>
#include <string>

#include <SDL3_ttf/SDL_ttf.h>
#include <glm/ext/matrix_double4x4.hpp>
#include <glm/ext/vector_double3.hpp>

#include "core/Application.h"
#include "ecs/Scene.h"
#include "FemCase.h"
#include "fem/FemSolver.h"

class SoftRenderSystem;

class FemLabApplication final : public Application {
public:
    FemLabApplication(int width, int height, fem::CaseConditions conditions);
    ~FemLabApplication() override;

    void init() override;
    void fixed_update(double deltaTime) override;
    void update(double) override {}
    void draw() override;

    bool saveFrame(const std::string& path);
    [[nodiscard]] const fem::Solver& results() const { return solver; }
    [[nodiscard]] const fem::CaseConditions& conditions() const { return caseConditions; }

private:
    int width = 1120;
    int height = 720;
    fem::CaseConditions caseConditions;
    fem::Solver solver;
    // Scene 必须先于 renderer 析构；Scene 只调用 end()，不拥有 System。
    std::unique_ptr<SoftRenderSystem> renderer;
    ecs::Scene scene;

    Entity camera3d = 0;
    Entity beamEntity = 0;
    Entity groundEntity = 0;
    Entity supportEntity = 0;

    TTF_Font* font = nullptr;
    TTF_Font* titleFont = nullptr;

    float yaw = 38.0f;
    float pitch = 24.0f;
    float distance = 5.3f;
    glm::dvec3 cameraTarget{1.45, -0.12, 0.0};
    glm::dvec3 cameraPosition{0.0};
    glm::dmat4 view{1.0};

    void buildScene();
    void updateCamera();
    void updateBeamMesh();
    void updateTipLoad();
    void drawHud();
    void drawText(const std::string& text, int x, int y, bool title = false);
    void blendRectangle(int x, int y, int w, int h, float r, float g, float b, float a);
};
