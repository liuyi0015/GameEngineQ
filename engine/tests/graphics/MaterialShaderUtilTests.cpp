#include "TestFramework.h"

#include "ecs/systems/render-chain/MaterialShaderUtil.h"

#include <array>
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
