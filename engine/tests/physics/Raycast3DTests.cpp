#include "TestFramework.h"

#include <vector>

#include "physics/Raycast3D.h"

namespace {
    struct TestBox {
        float minX = 0.0f, minY = 0.0f, minZ = 0.0f;
        float maxX = 0.0f, maxY = 0.0f, maxZ = 0.0f;
    };
}

TEST_CASE("physics3d/raycast returns closest hit point distance normal and source index") {
    const std::vector<TestBox> boxes{
        {8.0f, 0.0f, -1.0f, 9.0f, 2.0f, 1.0f},
        {4.0f, 0.0f, -1.0f, 5.0f, 2.0f, 1.0f}
    };
    const auto ray = gameengine::makeRay3f({0.0f, 1.0f, 0.0f}, {2.0f, 0.0f, 0.0f}, 20.0f);
    const auto hit = gameengine::raycastClosestAabb(ray, boxes);
    CHECK_TRUE(hit.hit);
    CHECK_EQ(hit.colliderIndex, static_cast<std::size_t>(1));
    CHECK_NEAR(hit.distance, 4.0f, 1e-5);
    CHECK_NEAR(hit.point.x, 4.0f, 1e-5);
    CHECK_NEAR(hit.point.y, 1.0f, 1e-5);
    CHECK_NEAR(hit.normal.x, -1.0f, 1e-5);
    CHECK_NEAR(hit.normal.y, 0.0f, 1e-5);
    CHECK_NEAR(hit.normal.z, 0.0f, 1e-5);
}

TEST_CASE("physics3d/raycast ignores target colliders without losing original indices") {
    const std::vector<TestBox> boxes{
        {2.0f, -1.0f, -1.0f, 3.0f, 1.0f, 1.0f},
        {5.0f, -1.0f, -1.0f, 6.0f, 1.0f, 1.0f}
    };
    const auto ray = gameengine::makeSegmentRay3f({0.0f, 0.0f, 0.0f}, {10.0f, 0.0f, 0.0f});
    const auto hit = gameengine::raycastClosestAabb(ray, boxes, [](const TestBox& box) {
        return box.minX == 2.0f;
    });
    CHECK_TRUE(hit.hit);
    CHECK_EQ(hit.colliderIndex, static_cast<std::size_t>(1));
    CHECK_NEAR(hit.distance, 5.0f, 1e-5);
}

TEST_CASE("physics3d/raycast respects segment length and rejects invalid geometry") {
    const std::vector<TestBox> boxes{{4.0f, -1.0f, -1.0f, 5.0f, 1.0f, 1.0f}};
    CHECK_FALSE(gameengine::raycastClosestAabb(
        gameengine::makeSegmentRay3f({0.0f, 0.0f, 0.0f}, {3.0f, 0.0f, 0.0f}), boxes).hit);
    CHECK_FALSE(gameengine::raycastClosestAabb(
        gameengine::makeSegmentRay3f({0.0f, 2.0f, 0.0f}, {10.0f, 2.0f, 0.0f}), boxes).hit);
    CHECK_FALSE(gameengine::raycastClosestAabb(
        gameengine::makeSegmentRay3f({0.0f, 0.0f, 0.0f}, {-10.0f, 0.0f, 0.0f}), boxes).hit);
    CHECK_FALSE(gameengine::raycastClosestAabb(
        gameengine::makeSegmentRay3f({0.0f, 0.0f, 0.0f}, {0.0f, 0.0f, 0.0f}), boxes).hit);

    const std::vector<TestBox> inverted{{5.0f, 0.0f, 0.0f, 4.0f, 1.0f, 1.0f}};
    CHECK_FALSE(gameengine::raycastClosestAabb(
        gameengine::makeSegmentRay3f({0.0f, 0.5f, 0.5f}, {10.0f, 0.5f, 0.5f}), inverted).hit);
}

TEST_CASE("physics3d/raycast starting inside a collider reports immediate occlusion") {
    const TestBox box{-1.0f, -1.0f, -1.0f, 1.0f, 1.0f, 1.0f};
    const auto hit = gameengine::raycastAabb(
        gameengine::makeSegmentRay3f({0.0f, 0.0f, 0.0f}, {5.0f, 0.0f, 0.0f}), box);
    CHECK_TRUE(hit.hit);
    CHECK_NEAR(hit.distance, 0.0f, 1e-6);
    CHECK_NEAR(hit.point.x, 0.0f, 1e-6);
    CHECK_NEAR(hit.normal.x, 0.0f, 1e-6);
}
