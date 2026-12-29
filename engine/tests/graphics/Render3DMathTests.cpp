#include "TestFramework.h"

#include <stdexcept>

#include "ecs/systems/render-chain/Render3DMath.h"
#include "ecs/systems/render-chain/Render3DPass.h"

TEST_CASE("graphics/Render3DMath reverse Z maps near to one and far to zero") {
    const glm::mat4 projection = makeReverseZPerspective(54.0f, 16.0f / 9.0f, 0.15f, 2800.0f);
    auto depthAt = [&](float viewDistance) {
        const glm::vec4 clip = projection * glm::vec4(0.0f, 0.0f, -viewDistance, 1.0f);
        return clip.z / clip.w;
    };
    CHECK_NEAR(depthAt(0.15f), 1.0f, 1e-6f);
    CHECK_NEAR(depthAt(2800.0f), 0.0f, 1e-6f);
    CHECK_EQ(depthAt(20.0f) > depthAt(100.0f), true);

    // 500m 外仅相差 4cm 的道路与下层地面，仍应得到可区分且顺序正确的浮点深度。
    const float groundDepth = depthAt(500.0f);
    const float roadDepth = depthAt(499.96f);
    CHECK_EQ(roadDepth > groundDepth, true);
    CHECK_EQ(roadDepth - groundDepth > 1e-8f, true);
    CHECK_THROWS_AS(makeReverseZPerspective(54.0f, 16.0f / 9.0f, 0.0f, 2800.0f), std::invalid_argument);
    CHECK_THROWS_AS(makeReverseZPerspective(54.0f, 16.0f / 9.0f, 2.0f, 1.0f), std::invalid_argument);
    CHECK_EQ(sizeof(MVP), 192u); // 撤回阴影后恢复三个矩阵，与旧顶点 shader 的 std140 布局一致。
}
