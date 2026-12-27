#include "ChunkMeshBuilder.h"

#include <glm/vec3.hpp>
#include <glm/vec4.hpp>

#include "MeshBuilder.h"

namespace {
    glm::vec4 col4(float r, float g, float b, float a = 1.0f) { return {r, g, b, a}; }
}

Mesh buildBuildingInteriorMesh(const city::BuildingInstance& b) {
    MeshBuilder mb;
    for (const auto& cb : b.interiorBoxes) {
        const auto& bx = cb.box;
        mb.addBox({(bx.minX + bx.maxX) * 0.5f, (bx.minY + bx.maxY) * 0.5f, (bx.minZ + bx.maxZ) * 0.5f},
                  {bx.maxX - bx.minX, bx.maxY - bx.minY, bx.maxZ - bx.minZ},
                  col4(cb.r, cb.g, cb.b, cb.a), 2.6f, 2.6f, 63);
    }
    return mb.toPackedMesh();
}

void buildPlayerCarMeshes(Mesh& bodyOut, Mesh& lightsOut) {
    MeshBuilder body, lights;
    const glm::vec4 paint{0.14f, 0.55f, 0.60f, 1.0f};
    const glm::vec4 glass{0.09f, 0.13f, 0.19f, 1.0f};
    const glm::vec4 dark{0.14f, 0.15f, 0.17f, 1.0f};
    const glm::vec4 chrome{0.72f, 0.74f, 0.78f, 1.0f};

    body.addBox({0, 0.68f, 0}, {2.0f, 0.64f, 4.5f}, paint, 0, 0, 63);
    body.addBox({0, 1.28f, 0.25f}, {1.72f, 0.62f, 2.25f}, glass, 0, 0, 15);
    body.addBox({0, 1.60f, 0.25f}, {1.64f, 0.08f, 2.1f}, paint, 0, 0, 31);
    body.addBox({0, 0.36f, -2.26f}, {2.08f, 0.24f, 0.16f}, dark, 0, 0, 63);
    body.addBox({0, 0.36f, 2.26f}, {2.08f, 0.24f, 0.16f}, dark, 0, 0, 63);
    body.addBox({0, 0.86f, -2.27f}, {1.0f, 0.26f, 0.06f}, chrome, 0, 0, 4 | 1 | 2);

    for (float sx : {-1.0f, 1.0f}) {
        for (float sz : {-1.42f, 1.42f}) {
            body.addBox({sx * 0.96f, 0.35f, sz}, {0.30f, 0.70f, 0.72f}, dark, 0, 0, 63);
            body.addBox({sx * 1.12f, 0.35f, sz}, {0.04f, 0.36f, 0.36f}, chrome, 0, 0, 63);
        }
        body.addBox({sx * 1.08f, 1.12f, -0.85f}, {0.18f, 0.14f, 0.26f}, paint, 0, 0, 63);
    }
    body.addBox({0, 1.24f, 1.68f}, {0.86f, 0.46f, 0.76f}, {0.78f, 0.57f, 0.33f, 1.0f}, 0, 0, 63);

    lights.addBox({-0.68f, 0.80f, -2.27f}, {0.42f, 0.22f, 0.06f}, {1.0f, 0.95f, 0.80f, 1.0f}, 0, 0, 2);
    lights.addBox({0.68f, 0.80f, -2.27f}, {0.42f, 0.22f, 0.06f}, {1.0f, 0.95f, 0.80f, 1.0f}, 0, 0, 2);
    lights.addBox({-0.72f, 0.82f, 2.27f}, {0.38f, 0.20f, 0.06f}, {1.0f, 0.20f, 0.16f, 1.0f}, 0, 0, 1);
    lights.addBox({0.72f, 0.82f, 2.27f}, {0.38f, 0.20f, 0.06f}, {1.0f, 0.20f, 0.16f, 1.0f}, 0, 0, 1);

    bodyOut = body.toMesh();
    lightsOut = lights.toMesh();
}
