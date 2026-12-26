#include "TestFramework.h"

#include <cstdio>
#include <fstream>
#include <string>

#include "ModelLoader.h"

namespace {
    struct TempObjFile {
        std::string path;
        explicit TempObjFile(const std::string& content, const std::string& filename = "model_plugin_test_tmp.obj")
            : path(filename) {
            std::ofstream out(path, std::ios::binary);
            out << content;
        }
        ~TempObjFile() { std::remove(path.c_str()); }
    };
}

TEST_CASE("model/loads quad OBJ triangulated with positions normals and uvs") {
    const char* objText =
        "o Quad\n"
        "v 0 0 0\n"
        "v 1 0 0\n"
        "v 1 1 0\n"
        "v 0 1 0\n"
        "vt 0 0\n"
        "vt 1 0\n"
        "vt 1 1\n"
        "vt 0 1\n"
        "vn 0 0 1\n"
        "f 1/1/1 2/2/1 3/3/1 4/4/1\n";
    TempObjFile tmp(objText, "model_quad_test.obj");

    ModelData model;
    std::string err;
    CHECK_TRUE(loadObjModel(tmp.path, model, &err));
    CHECK_FALSE(model.submeshes.empty());

    const auto& sub = model.submeshes.front();
    CHECK_EQ(sub.name, std::string("Quad"));
    CHECK_EQ(sub.vertices.size(), 6u);       // 四边形三角化为 2 个三角形 = 6 个展开角点
    CHECK_EQ(sub.triangles.size(), 2u);
    CHECK_EQ(sub.faceMaterialIds.size(), 2u);
    CHECK_EQ(sub.faceMaterialIds[0], -1);

    // 第一个三角形引用原点与 (1,0,0) 等真实顶点坐标，法线 (0,0,1)
    CHECK_NEAR(sub.vertices[0].position.x, 0.0f, 1e-5);
    CHECK_NEAR(sub.vertices[0].position.y, 0.0f, 1e-5);
    CHECK_NEAR(sub.vertices[0].normal.z, 1.0f, 1e-5);
    bool foundUv11 = false;
    for (const auto& v : sub.vertices) {
        if (std::abs(v.uv.x - 1.0f) < 1e-5 && std::abs(v.uv.y - 1.0f) < 1e-5) foundUv11 = true;
    }
    CHECK_TRUE(foundUv11);
}

TEST_CASE("model/multiple shapes produce separate submeshes") {
    const char* objText =
        "o A\n"
        "v 0 0 0\nv 1 0 0\nv 0 1 0\n"
        "f 1 2 3\n"
        "o B\n"
        "v 5 5 5\nv 6 5 5\nv 5 6 5\n"
        "f 4 5 6\n";
    TempObjFile tmp(objText, "model_two_shapes_test.obj");

    ModelData model;
    CHECK_TRUE(loadObjModel(tmp.path, model));
    CHECK_EQ(model.submeshes.size(), 2u);
    CHECK_EQ(model.submeshes[0].triangles.size(), 1u);
    CHECK_NEAR(model.submeshes[1].vertices[0].position.x, 5.0f, 1e-5);
}

TEST_CASE("model/returns false with message for missing or invalid OBJ without crashing") {
    ModelData model;
    std::string err;
    CHECK_FALSE(loadObjModel("definitely_missing_model_98765.obj", model, &err));
    CHECK_FALSE(err.empty());
    CHECK_TRUE(model.submeshes.empty());

    TempObjFile bad("not a valid obj content\n", "model_invalid_test.obj");
    err.clear();
    const bool ok = loadObjModel(bad.path, model, &err);
    CHECK_FALSE(ok); // 无有效面网格返回 false 并给出原因，不崩溃
    CHECK_FALSE(err.empty());
}

TEST_CASE("model/ensureModelUVs fills uvless OBJ with cylindrical UVs and fixes seams") {
    // 绕 Z 轴一圈四根立柱围成的方形环带，故意不提供 vt
    const char* objText =
        "o Ring\n"
        "v -1 0 -1\n"
        "v 1 0 -1\n"
        "v 1 2 -1\n"
        "v -1 2 -1\n"
        "v -1 0 1\n"
        "v 1 0 1\n"
        "v 1 2 1\n"
        "v -1 2 1\n"
        "f 1 2 3 4\n"
        "f 5 6 7 8\n";
    TempObjFile tmp(objText, "model_uv_ring_test.obj");

    ModelData model;
    CHECK_TRUE(loadObjModel(tmp.path, model));
    CHECK_EQ(ensureModelUVs(model, ModelUVProjection::Cylindrical), 1u);

    const auto& sub = model.submeshes[0];
    bool hasNonZeroU = false;
    for (size_t i = 0; i < sub.vertices.size(); ++i) {
        const auto& uv = sub.vertices[i].uv;
        CHECK_TRUE(uv.x >= -0.5f && uv.x <= 1.5f);
        if (std::abs(uv.x) > 0.01f) hasNonZeroU = true;
        // 同一高度的顶点 v 一致，顶部（y=2）对应 v=0，底部（y=0）对应 v=1
        const float expectedV = (sub.vertices[i].position.y > 1.0f) ? 0.0f : 1.0f;
        CHECK_NEAR(uv.y, expectedV, 1e-4);
    }
    CHECK_TRUE(hasNonZeroU);

    // 接缝三角形内任意两顶点的 u 差不应超过 0.5（防止跨 0/1 边界整片拉伸）
    for (const auto& tri : sub.triangles) {
        const float u0 = sub.vertices[static_cast<size_t>(tri.x)].uv.x;
        const float u1 = sub.vertices[static_cast<size_t>(tri.y)].uv.x;
        const float u2 = sub.vertices[static_cast<size_t>(tri.z)].uv.x;
        CHECK_TRUE(std::abs(u1 - u0) <= 0.5f + 1e-4f);
        CHECK_TRUE(std::abs(u2 - u0) <= 0.5f + 1e-4f);
    }

    // 再次调用幂等：已有 UV 不再覆盖
    const glm::vec2 firstUV = sub.vertices[0].uv;
    CHECK_EQ(ensureModelUVs(model), 0u);
    CHECK_NEAR(model.submeshes[0].vertices[0].uv.x, firstUV.x, 1e-6);
    CHECK_NEAR(model.submeshes[0].vertices[0].uv.y, firstUV.y, 1e-6);
}

TEST_CASE("model/generateSubmeshUVs supports spherical and planar projections") {
    ModelSubmesh sub;
    ModelVertex a; a.position = {0, 1, 0};   // 正北极（包围盒中心为原点）
    ModelVertex b; b.position = {-1, -1, -1};
    ModelVertex c; c.position = {1, -1, 1};
    ModelVertex d; d.position = {0, -1, 0};  // 正南极
    sub.vertices = {a, b, c, d};
    sub.triangles = {{0, 1, 2}, {3, 2, 1}};

    generateSubmeshUVs(sub, ModelUVProjection::Spherical);
    CHECK_NEAR(sub.vertices[0].uv.y, 0.0f, 1e-4); // 北极 v=0
    CHECK_NEAR(sub.vertices[3].uv.y, 1.0f, 1e-4); // 南极 v=1

    generateSubmeshUVs(sub, ModelUVProjection::PlanarXZ);
    CHECK_NEAR(sub.vertices[1].uv.x, 0.0f, 1e-4);
    CHECK_NEAR(sub.vertices[2].uv.x, 1.0f, 1e-4);
    CHECK_NEAR(sub.vertices[1].uv.y, 0.0f, 1e-4);
    CHECK_NEAR(sub.vertices[2].uv.y, 1.0f, 1e-4);
}
