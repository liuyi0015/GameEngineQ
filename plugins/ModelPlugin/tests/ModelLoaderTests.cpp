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

namespace {
    struct TempMtlFile {
        std::string path;
        explicit TempMtlFile(const std::string& content, const std::string& filename) : path(filename) {
            std::ofstream out(path, std::ios::binary);
            out << content;
        }
        ~TempMtlFile() { std::remove(path.c_str()); }
    };
}

TEST_CASE("model/mtllib loads diffuse color and map_Kd through resolver") {
    TempMtlFile mtl(
        "newmtl BrickWall\n"
        "Kd 0.75 0.25 0.15\n"
        "Ks 0.1 0.1 0.1\n"
        "Ns 24.0\n"
        "map_Kd textures/brick_diffuse.png\n"
        "newmtl GlassBlue\n"
        "Kd 0.2 0.5 0.8\n",
        "model_loader_pair_test.mtl");
    TempObjFile obj(
        "mtllib model_loader_pair_test.mtl\n"
        "o Wall\n"
        "v 0 0 0\nv 2 0 0\nv 2 3 0\nv 0 3 0\n"
        "vt 0 0\nvt 2 0\nvt 2 1\nvt 0 1\n"
        "usemtl BrickWall\n"
        "f 1/1 2/2 3/3\n"
        "usemtl GlassBlue\n"
        "f 1/1 3/3 4/4\n",
        "model_loader_pair_test.obj");

    ModelData model;
    std::string err;
    CHECK_TRUE(loadObjModel(obj.path, model, &err));
    CHECK_EQ(model.materials.size(), 2u);
    CHECK_EQ(model.materials[0].name, std::string("BrickWall"));
    CHECK_NEAR(model.materials[0].diffuse.x, 0.75f, 1e-4);
    CHECK_NEAR(model.materials[0].diffuse.y, 0.25f, 1e-4);
    CHECK_NEAR(model.materials[0].shininess, 24.0f, 1e-4);
    CHECK_EQ(model.materials[0].diffuseTexName, std::string("textures/brick_diffuse.png"));
    CHECK_TRUE(model.materials[0].diffuseTexPath.size() > 0);
    CHECK_TRUE(model.materials[0].diffuseTexPath.find("textures/brick_diffuse.png") != std::string::npos);
    CHECK_EQ(model.materials[1].name, std::string("GlassBlue"));
    CHECK_NEAR(model.materials[1].diffuse.z, 0.8f, 1e-4);

    CHECK_EQ(model.submeshes.size(), 1u);
    const auto& faces = model.submeshes[0].faceMaterialIds;
    CHECK_EQ(faces.size(), 2u);
    CHECK_TRUE(faces[0] >= 0 && static_cast<size_t>(faces[0]) < model.materials.size());
    CHECK_EQ(model.materials[static_cast<size_t>(faces[0])].name, std::string("BrickWall"));
    CHECK_EQ(model.materials[static_cast<size_t>(faces[1])].name, std::string("GlassBlue"));

    const auto split = splitModelByMaterial(model);
    CHECK_EQ(split.size(), 2u);
    CHECK_EQ(split[0].materialId, faces[0]);
    CHECK_EQ(split[0].triangles.size(), 1u);
    CHECK_EQ(split[0].vertices.size(), 3u);
    CHECK_EQ(split[1].materialId, faces[1]);
    CHECK_EQ(split[1].triangles.size(), 1u);
}

TEST_CASE("model/loadMtlFile standalone parses relative texture path") {
    TempMtlFile mtl(
        "newmtl ShopFront\n"
        "Kd 0.9 0.8 0.7\n"
        "map_Kd ./shop.png\n",
        "model_standalone_mtl_test.mtl");
    std::vector<ModelMaterial> mats;
    std::string err;
    CHECK_TRUE(loadMtlFile(mtl.path, mats, &err));
    CHECK_EQ(mats.size(), 1u);
    CHECK_EQ(mats[0].name, std::string("ShopFront"));
    CHECK_NEAR(mats[0].diffuse.x, 0.9f, 1e-4);
    CHECK_EQ(mats[0].diffuseTexName, std::string("./shop.png"));
    CHECK_TRUE(mats[0].diffuseTexPath.find("shop.png") != std::string::npos);

    std::vector<ModelMaterial> missing;
    CHECK_FALSE(loadMtlFile("no_such_mtl_12345.mtl", missing, &err));
    CHECK_FALSE(err.empty());
}
