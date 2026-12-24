#include "TestFramework.h"

#include "graphics/Shape2DBuilder.h"
#include "graphics/Shape3DBuilder.h"

#include "glm/glm.hpp"

TEST_CASE("graphics/2d rectangle has four corners and two triangles") {
    const auto rectangle = Shape2DBuilder::createRect({10.0f, 20.0f}, {4.0f, 6.0f});

    CHECK_EQ(rectangle.points.size(), 4u);
    CHECK_EQ(rectangle.indices.size(), 2u);
    CHECK_NEAR(rectangle.points[0].x, 8.0f, 1e-5f);
    CHECK_NEAR(rectangle.points[0].y, 23.0f, 1e-5f);
    CHECK_NEAR(rectangle.points[2].x, 12.0f, 1e-5f);
    CHECK_NEAR(rectangle.points[2].y, 17.0f, 1e-5f);
}

TEST_CASE("graphics/2d circle applies its pivot to every vertex") {
    constexpr glm::vec2 pivot = {10.0f, 20.0f};
    constexpr float radius = 3.0f;
    const auto circle = Shape2DBuilder::createCircle(pivot, radius, 16);

    CHECK_EQ(circle.points.size(), 17u);
    CHECK_EQ(circle.indices.size(), 16u);
    CHECK_TRUE(circle.points[0] == pivot);
    for (std::size_t i = 1; i < circle.points.size(); ++i) {
        CHECK_NEAR(glm::length(circle.points[i] - pivot), radius, 1e-4f);
    }
}

TEST_CASE("graphics/2d triangle area ignores winding") {
    const PointTriangle2D clockwise{{0, 0}, {0, 2}, {4, 0}};
    const PointTriangle2D counterClockwise{{0, 0}, {4, 0}, {0, 2}};

    CHECK_NEAR(clockwise.area(), 4.0f, 1e-5f);
    CHECK_NEAR(counterClockwise.area(), 4.0f, 1e-5f);
}

TEST_CASE("graphics/3d cube has eight corners and twelve triangles") {
    const auto cube = Shape3DBuilder::createCube({1.0f, 2.0f, 3.0f}, 4.0f);

    CHECK_EQ(cube.points.size(), 8u);
    CHECK_EQ(cube.indices.size(), 12u);
    CHECK_TRUE(cube.points[0] == glm::vec3(-1.0f, 0.0f, 1.0f));
    CHECK_TRUE(cube.points[7] == glm::vec3(3.0f, 4.0f, 5.0f));
    for (const auto& triangle : cube.indices) {
        CHECK_TRUE(triangle.x >= 0 && triangle.x < 8);
        CHECK_TRUE(triangle.y >= 0 && triangle.y < 8);
        CHECK_TRUE(triangle.z >= 0 && triangle.z < 8);
    }
}
