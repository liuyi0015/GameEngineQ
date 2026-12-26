#ifndef GAMEENGINEQ_MATERIALSHADERUTIL_H
#define GAMEENGINEQ_MATERIALSHADERUTIL_H

#include <array>
#include <string>

#include "../../comps/RenderComponents.h"

// GPU 管线的 Material 约定（与软渲染 SoftRecipe.pipeline_name 无关，互不干扰）：
//   passRecipeMap["shader_pipeline"] : std::string，指定 2D 或 3D 管线名（缺省或空串用默认管线）。
//   passRecipeMap["frag_params"]     : std::array<float, 16>，传给片元 uniform buffer(slot 0) 的参数；
//                                      2D 参数块为前 8 个 float（32B），3D 参数块为全部 16 个 float（64B）。
// 类型不匹配时直接抛 std::bad_any_cast（由 std::any_cast 抛出），不静默降级掩盖配置错误。

inline std::string resolveShaderPipelineName(const Material& material, const std::string& defaultName) {
    const auto it = material.passRecipeMap.find("shader_pipeline");
    if (it == material.passRecipeMap.end()) {
        return defaultName;
    }
    const std::string& name = std::any_cast<const std::string&>(it->second);
    return name.empty() ? defaultName : name;
}

inline std::array<float, 16> resolveFragParams(
    const Material& material, const std::array<float, 16>& defaultParams) {
    const auto it = material.passRecipeMap.find("frag_params");
    if (it == material.passRecipeMap.end()) {
        return defaultParams;
    }
    return std::any_cast<std::array<float, 16>>(it->second);
}

#endif // GAMEENGINEQ_MATERIALSHADERUTIL_H
