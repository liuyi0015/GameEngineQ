#include "TestFramework.h"

#include "transform/transform3d/Transform3DUtil.h"

#include "glm/glm.hpp"

namespace {
    void checkIdentity(const glm::mat4& matrix) {
        for (int column = 0; column < 4; ++column) {
            for (int row = 0; row < 4; ++row) {
                const float expected = column == row ? 1.0f : 0.0f;
                CHECK_NEAR(matrix[column][row], expected, 1e-4f);
            }
        }
    }
}

TEST_CASE("transform/3d matrix round trip preserves the transform") {
    Transform3D original;
    original.position = {3.0f, -7.0f, 2.0f};
    original.rotation = {20.0f, 35.0f, -15.0f};
    original.scale = {2.0f, 3.0f, 4.0f};

    const auto restored = Transform3DUtil::matrixToTransform(
        Transform3DUtil::transformToMatrix(original));
    CHECK_NEAR(restored.position.x, original.position.x, 1e-4f);
    CHECK_NEAR(restored.position.y, original.position.y, 1e-4f);
    CHECK_NEAR(restored.position.z, original.position.z, 1e-4f);
    CHECK_NEAR(restored.rotation.x, original.rotation.x, 1e-3f);
    CHECK_NEAR(restored.rotation.y, original.rotation.y, 1e-3f);
    CHECK_NEAR(restored.rotation.z, original.rotation.z, 1e-3f);
    CHECK_NEAR(restored.scale.x, original.scale.x, 1e-4f);
    CHECK_NEAR(restored.scale.y, original.scale.y, 1e-4f);
    CHECK_NEAR(restored.scale.z, original.scale.z, 1e-4f);
}

TEST_CASE("transform/3d reverse matrix undoes the world matrix") {
    Transform3D transform;
    transform.position = {5.0f, -2.0f, 8.0f};
    transform.rotation = {25.0f, 40.0f, -10.0f};
    transform.scale = {2.0f, 3.0f, 4.0f};

    const auto identity = Transform3DUtil::getReverseTransformToMatrix(transform)
        * Transform3DUtil::transformToMatrix(transform);
    checkIdentity(identity);
}

TEST_CASE("transform/3d camera matrix is the inverse camera world matrix") {
    Transform3D camera;
    camera.position = {1.0f, 2.0f, 3.0f};
    camera.rotation = {10.0f, 20.0f, 30.0f};

    const auto identity = Transform3DUtil::matCamera(camera)
        * Transform3DUtil::transformToMatrix(camera);
    checkIdentity(identity);
}

TEST_CASE("transform/3d projection maps near and far planes to NDC") {
    constexpr float nearZ = 0.1f;
    constexpr float farZ = 100.0f;
    const auto projection = Transform3DUtil::matProject(60.0f, 16.0f / 9.0f, nearZ, farZ);

    const auto nearPoint = projection * glm::vec4(0, 0, -nearZ, 1);
    const auto farPoint = projection * glm::vec4(0, 0, -farZ, 1);
    CHECK_NEAR(nearPoint.z / nearPoint.w, -1.0f, 1e-4f);
    CHECK_NEAR(farPoint.z / farPoint.w, 1.0f, 1e-4f);
}

TEST_CASE("transform/3d viewport maps NDC corners to pixel corners") {
    const auto viewport = Transform3DUtil::matViewport(800.0f, 600.0f);
    const auto topLeft = viewport * glm::vec4(-1, 1, 0, 1);
    const auto bottomRight = viewport * glm::vec4(1, -1, 0, 1);

    CHECK_NEAR(topLeft.x, 0.0f, 1e-5f);
    CHECK_NEAR(topLeft.y, 0.0f, 1e-5f);
    CHECK_NEAR(bottomRight.x, 800.0f, 1e-5f);
    CHECK_NEAR(bottomRight.y, 600.0f, 1e-5f);
}
