#include "TestFramework.h"

#include "ecs/systems/render-chain/MaterialShaderUtil.h"
#include "ecs/systems/render-chain/Upload3DPass.h"

#include <array>
#include <cstddef>
#include <string>
#include <vector>

namespace {
    const std::array<float, 16> kDefaults = {
        1.0f, 1.0f, 1.0f, 1.0f,
        0.5f, 0.0f, 0.0f, 0.0f,
        0.0f, 5.0f, 10.0f, 0.0f,
        0.2f, 20.0f, 80.0f, 0.0f
    };
}

TEST_CASE("graphics/material shader pipeline falls back to default name when unset or empty") {
    Material material;
    CHECK_EQ(resolveShaderPipelineName(material, "texture"), std::string("texture"));

    material.passRecipeMap["shader_pipeline"] = std::string("");
    CHECK_EQ(resolveShaderPipelineName(material, "texture"), std::string("texture"));
}

TEST_CASE("graphics/material shader pipeline uses explicit shader_pipeline string") {
    Material material;
    material.passRecipeMap["shader_pipeline"] = std::string("2d_tint");
    CHECK_EQ(resolveShaderPipelineName(material, "texture"), std::string("2d_tint"));

    material.passRecipeMap["shader_pipeline"] = std::string("3d_blinn_phong");
    CHECK_EQ(resolveShaderPipelineName(material, "3d_color"), std::string("3d_blinn_phong"));
}

TEST_CASE("graphics/material shader pipeline rejects non-string pipeline name") {
    Material material;
    material.passRecipeMap["shader_pipeline"] = 123; // 类型写错应显式报错而非静默忽略
    CHECK_THROWS_AS(resolveShaderPipelineName(material, "texture"), std::bad_any_cast);
}

TEST_CASE("graphics/material frag_params returns default params when unset") {
    Material material;
    const auto params = resolveFragParams(material, kDefaults);
    CHECK_TRUE(params == kDefaults);
}

TEST_CASE("graphics/material frag_params uses explicit 16-float array and rejects wrong type") {
    Material material;
    std::array<float, 16> custom{};
    for (int i = 0; i < 16; ++i) custom[static_cast<size_t>(i)] = static_cast<float>(i);
    material.passRecipeMap["frag_params"] = custom;
    CHECK_TRUE(resolveFragParams(material, kDefaults) == custom);

    material.passRecipeMap["frag_params"] = std::vector<float>(16, 1.0f); // 容器类型不符也应报错
    CHECK_THROWS_AS(resolveFragParams(material, kDefaults), std::bad_any_cast);
}

TEST_CASE("graphics/resolveMaterialTextureRevision defaults to zero and reads explicit uint64_t") {
    Material material;
    CHECK_EQ(resolveMaterialTextureRevision(material), uint64_t(0));
    material.passRecipeMap["texture_revision"] = uint64_t(7);
    CHECK_EQ(resolveMaterialTextureRevision(material), uint64_t(7));
    material.passRecipeMap["texture_revision"] = 7; // 错误类型（int 而非 uint64_t）直接抛 bad_any_cast
    CHECK_THROWS_AS(resolveMaterialTextureRevision(material), std::bad_any_cast);
}

TEST_CASE("graphics/resolveMaterialSurface resolves SoftRecipe or direct SDL_Surface and validates types") {
    Material material;
    CHECK_TRUE(resolveMaterialSurface(material) == nullptr);

    SDL_Surface* fakeSurface = reinterpret_cast<SDL_Surface*>(0x1234);
    material.passRecipeMap["texture_surface"] = fakeSurface;
    CHECK_TRUE(resolveMaterialSurface(material) == fakeSurface);

    SDL_Surface* recipeSurface = reinterpret_cast<SDL_Surface*>(0x5678);
    SoftRecipe recipe{"3d_tex_lambert", {255, 255, 255, 255}, recipeSurface};
    material.passRecipeMap["3dprocess"] = recipe; // 3dprocess 优先级高于 texture_surface
    CHECK_TRUE(resolveMaterialSurface(material) == recipeSurface);

    // SoftRecipe 内 surface 为 nullptr 时返回 nullptr（交由渲染端白图兜底）
    material.passRecipeMap["3dprocess"] = SoftRecipe{"3d_tex_lambert", {255, 255, 255, 255}, nullptr};
    CHECK_TRUE(resolveMaterialSurface(material) == nullptr);

    // 类型写错直接抛 bad_any_cast
    material.passRecipeMap["3dprocess"] = 42;
    CHECK_THROWS_AS(resolveMaterialSurface(material), std::bad_any_cast);
    material.passRecipeMap.erase("3dprocess");
    material.passRecipeMap["texture_surface"] = 123;
    CHECK_THROWS_AS(resolveMaterialSurface(material), std::bad_any_cast);
}

TEST_CASE("graphics/Vertex3D layout matches 48-byte GPU stride") {
    Vertex3D v{};
    v.pos = {1, 2, 3};
    v.color = {0.5f, 0.5f, 0.5f, 1.0f};
    v.normal = {0, 1, 0};
    v.uv = {0.25f, 0.75f};
    CHECK_EQ(sizeof(Vertex3D), 48u);
    CHECK_EQ(offsetof(Vertex3D, pos), 0u);
    CHECK_EQ(offsetof(Vertex3D, color), 12u);
    CHECK_EQ(offsetof(Vertex3D, normal), 28u);
    CHECK_EQ(offsetof(Vertex3D, uv), 40u);
}
