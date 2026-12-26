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
