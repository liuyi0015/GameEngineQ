#include "TestFramework.h"

#include "transform/transform2d/Transform2DUtil.h"

#include "glm/glm.hpp"

namespace {
    void checkIdentity(const glm::mat3& matrix) {
        for (int column = 0; column < 3; ++column) {
            for (int row = 0; row < 3; ++row) {
                const float expected = column == row ? 1.0f : 0.0f;
                CHECK_NEAR(matrix[column][row], expected, 1e-5f);
            }
        }
    }
}

TEST_CASE("transform/2d composes translation rotation and scale") {
    Transform2D transform;
    transform.position = {10.0f, 20.0f};
    transform.rotation = 90.0f;
    transform.scale = {2.0f, 3.0f};

    const auto point = Transform2DUtil::transformToMatrix(transform) * glm::vec3(1, 0, 1);
    CHECK_NEAR(point.x, 10.0f, 1e-4f);
    CHECK_NEAR(point.y, 22.0f, 1e-4f);
}

TEST_CASE("transform/2d matrix round trip preserves the transform") {
    Transform2D original;
    original.position = {3.0f, -7.0f};
    original.rotation = 30.0f;
    original.scale = {2.0f, 4.0f};

    const auto restored = Transform2DUtil::matrixToTransform(
        Transform2DUtil::transformToMatrix(original));
    CHECK_NEAR(restored.position.x, original.position.x, 1e-4f);
    CHECK_NEAR(restored.position.y, original.position.y, 1e-4f);
    CHECK_NEAR(restored.rotation, original.rotation, 1e-3f);
    CHECK_NEAR(restored.scale.x, original.scale.x, 1e-4f);
    CHECK_NEAR(restored.scale.y, original.scale.y, 1e-4f);
}

TEST_CASE("transform/2d reverse matrix undoes the world matrix") {
    Transform2D transform;
    transform.position = {5.0f, -2.0f};
    transform.rotation = 25.0f;
    transform.scale = {2.0f, 3.0f};

    const auto identity = Transform2DUtil::getReverseTransformToMatrix(transform)
        * Transform2DUtil::transformToMatrix(transform);
    checkIdentity(identity);
}

TEST_CASE("transform/2d rotate rotates around the requested pivot") {
    Transform2D transform;
    transform.position = {2.0f, 0.0f};

    const auto rotated = Transform2DUtil::rotate(transform, 90.0f, {0.0f, 0.0f});
    CHECK_NEAR(rotated.position.x, 0.0f, 1e-4f);
    CHECK_NEAR(rotated.position.y, 2.0f, 1e-4f);
    CHECK_NEAR(rotated.rotation, 90.0f, 1e-3f);
}
