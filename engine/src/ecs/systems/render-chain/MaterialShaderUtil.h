#ifndef GAMEENGINEQ_MATERIALSHADERUTIL_H
#define GAMEENGINEQ_MATERIALSHADERUTIL_H

#include <array>
#include <cstdint>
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

// GPU 材质贴图解析（3D/2D 通用）：返回 SDL_Surface* 借用指针，不转移所有权。
// 约定按键优先级依次查找（命中键即严格校验类型，类型错误直接抛 std::bad_any_cast）：
//   passRecipeMap["3dprocess"]      : SoftRecipe，取其中的 surface（与 demo/2D 现有写法一致；其 pipeline_name 字段 GPU 端忽略，以 shader_pipeline 为准）
//   passRecipeMap["texture_surface"]: SDL_Surface*，直接指定贴图 surface
// 都找不到或 surface 为 nullptr 时返回 nullptr（由渲染 Pass 使用白图兜底或跳过）。
inline SDL_Surface* resolveMaterialSurface(const Material& material) {
    if (const auto it = material.passRecipeMap.find("3dprocess"); it != material.passRecipeMap.end()) {
        return std::any_cast<SoftRecipe>(it->second).surface;
    }
    if (const auto it = material.passRecipeMap.find("texture_surface"); it != material.passRecipeMap.end()) {
        return std::any_cast<SDL_Surface*>(it->second);
    }
    return nullptr;
}

// 可选 3D 贴图显式版本号：passRecipeMap["texture_revision"] = uint64_t。
// 返回 0（默认，未设置）时 Render3DPass 保持旧行为（每帧对 surface 像素做 hash 以自动检测修改）；
// 返回非 0 时跳过每帧像素哈希，仅当该版本号或贴图尺寸变化时才重新上传 GPU 纹理（适合静态大图集，省 CPU）。
inline uint64_t resolveMaterialTextureRevision(const Material& material) {
    const auto it = material.passRecipeMap.find("texture_revision");
    if (it == material.passRecipeMap.end()) return 0;
    return std::any_cast<uint64_t>(it->second);
}

#endif // GAMEENGINEQ_MATERIALSHADERUTIL_H
