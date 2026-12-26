//
// Created by abc17 on 2026/9/6.
//

#include "ecs/systems/soft-render-blueprint/Shaders.h"

#include <algorithm>
#include <cmath>
#include <stdexcept>

#include "ecs/systems/soft-render-blueprint/RenderComponents.h"
#include "ecs/systems/soft-render-blueprint/Render2DProcess.h"
#include "ecs/systems/soft-render-blueprint/RenderCompositorProcess.h"
#include "ecs/systems/render-chain/Upload3DPass.h"

namespace {
    constexpr float kEps = 1e-6f;

    glm::vec3 safeNormalize(const glm::vec3& v, const glm::vec3& fallback) {
        const float len2 = glm::dot(v, v);
        return len2 > 1e-12f ? v / std::sqrt(len2) : fallback;
    }

    // 与 Default2DShader 相同的采样/回退逻辑，供各 2D 变体取基础色
    glm::vec4 sample2D(const FragmentAttrib* in, const Uniform* uniformBase) {
        auto* uniform = static_cast<const Uniform2D*>(uniformBase);
        if (uniform->texture != nullptr) {
            return uniform->texture->at(static_cast<int>(in->uv.x * uniform->texture->width),
                                        static_cast<int>(in->uv.y * uniform->texture->height));
        }
        return in->color;
    }

    glm::vec4 sample3D(const FragmentAttrib* in, const Uniform* uniformBase) {
        auto* uniform = static_cast<const Uniform3D*>(uniformBase);
        if (uniform->texture != nullptr) {
            return uniform->texture->at(static_cast<int>(in->uv.x * uniform->texture->width),
                                        static_cast<int>(in->uv.y * uniform->texture->height));
        }
        return in->color;
    }

    glm::vec3 v3(const std::array<float, 16>& p, int offset) {
        return {p[offset], p[offset + 1], p[offset + 2]};
    }
}

std::array<float, 16> defaultSoftFragParams(const std::string& pipelineName) {
    // 数值与 Render2DPass.cpp / Render3DPass.cpp 中 kPipeline*DSpecs 默认参数保持一致
    if (pipelineName == "2d_flash") {
        return {1, 1, 1, 1, 0.8f, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0};
    }
    if (pipelineName == "3d_lambert") {
        return {0.4f, 0.8f, 0.45f, 1.0f, 0.22f, 0.22f, 0.25f, 0, 0, 5, 10, 0, 0, 0, 0, 0};
    }
    if (pipelineName == "3d_blinn_phong") {
        return {0.4f, 0.8f, 0.45f, 1.0f, 0.2f, 0.2f, 0.2f, 32.0f, 0, 5, 10, 0.5f, 0, 0, 0, 0};
    }
    if (pipelineName == "3d_rim") {
        return {0.4f, 0.8f, 0.45f, 0, 0.2f, 0.2f, 0.2f, 0, 0, 5, 10, 0, 0.3f, 0.8f, 1.0f, 3.0f};
    }
    if (pipelineName == "3d_toon") {
        return {0.4f, 0.8f, 0.45f, 0, 0.25f, 0.25f, 0.25f, 0, 0, 5, 10, 0, 0, 0, 0, 3.0f};
    }
    if (pipelineName == "3d_fog") {
        return {0.4f, 0.8f, 0.45f, 0, 0.22f, 0.22f, 0.22f, 0, 0.55f, 0.65f, 0.75f, 0, 20.0f, 80.0f, 0, 0};
    }
    if (pipelineName == "3d_depth") {
        return {50.0f, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0};
    }
    // texture / 2d_tint / 2d_grayscale 等通用默认值：tint 白，灰度权重 1.0
    return {1, 1, 1, 1, 1, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0};
}

VertexShaderOutput* Default2DShader::vertexShader(const std::any& in, const Uniform* uniformBase) {
    auto out = new VertexShaderOutput();
    auto vert = std::any_cast<VertexAttrib2D>(in);
    auto* uniform = static_cast<const Uniform2D*>(uniformBase);
    //把顶点从模型空间换到裁剪空间直接到ndc空间（列向量约定）
    glm::vec3 ndcPos = uniform->mvpMatrix * glm::vec3(vert.pos.x, vert.pos.y, 1.0f);
    out->pos = {ndcPos.x, ndcPos.y, 0, 1};
    out->uv = glm::vec2(vert.uv.x, vert.uv.y);
    out->color = vert.color;
    return out;
}

glm::vec4 Default2DShader::fragmentShader(const FragmentAttrib* in, const Uniform* uniformBase) {
    return sample2D(in, uniformBase);
}

glm::vec4 Tint2DShader::fragmentShader(const FragmentAttrib* in, const Uniform* uniformBase) {
    const glm::vec4 c = sample2D(in, uniformBase);
    const auto& p = uniformBase->fragParams;
    return c * glm::vec4(p[0], p[1], p[2], p[3]);
}

glm::vec4 Grayscale2DShader::fragmentShader(const FragmentAttrib* in, const Uniform* uniformBase) {
    const glm::vec4 c = sample2D(in, uniformBase);
    const float gray = c.r * 0.299f + c.g * 0.587f + c.b * 0.114f;
    const float weight = std::clamp(uniformBase->fragParams[4], 0.0f, 1.0f);
    const float r = c.r + (gray - c.r) * weight;
    const float g = c.g + (gray - c.g) * weight;
    const float b = c.b + (gray - c.b) * weight;
    return {r, g, b, c.a};
}

glm::vec4 Flash2DShader::fragmentShader(const FragmentAttrib* in, const Uniform* uniformBase) {
    const glm::vec4 c = sample2D(in, uniformBase);
    const auto& p = uniformBase->fragParams;
    const float strength = std::clamp(p[4], 0.0f, 1.0f);
    const float r = c.r + (p[0] - c.r) * strength;
    const float g = c.g + (p[1] - c.g) * strength;
    const float b = c.b + (p[2] - c.b) * strength;
    return {r, g, b, c.a};
}

VertexShaderOutput* Default3DShader::vertexShader(const std::any &in, const Uniform *uniformBase) {
    auto out = new VertexShaderOutput();
    auto* uniform = static_cast<const Uniform3D*>(uniformBase);

    glm::vec3 position(0.0f);
    glm::vec2 uv(0.0f);
    glm::vec4 color(1.0f);
    glm::vec3 normal(0.0f);
    if (const auto* vert = std::any_cast<ColorVertex3D>(&in)) {
        position = vert->pos;
        color = vert->color;
    } else if (const auto* vert = std::any_cast<VertexAttrib3D>(&in)) {
        position = vert->pos;
        uv = vert->uv;
        color = vert->color;
        normal = vert->normal;
    } else {
        delete out;
        throw std::runtime_error("Default3DShader 不支持当前顶点类型（需 ColorVertex3D 或 VertexAttrib3D）");
    }

    // 法线随模型矩阵旋转缩放（简化用法线乘 mat3(model)，非均匀缩放下已归一化）
    glm::vec3 worldNormal = glm::mat3(uniform->modelMatrix) * normal;
    if (glm::dot(worldNormal, worldNormal) < kEps) {
        worldNormal = normal;
    }

    const glm::vec4 worldPos4 = uniform->modelMatrix * glm::vec4(position, 1.0f);
    const float posW = std::abs(worldPos4.w) > kEps ? worldPos4.w : 1.0f;
    out->worldPos = glm::vec3(worldPos4) / posW;
    out->viewDepth = -(uniform->viewMatrix * worldPos4).z; // 相机正前方视空间距离

    //把顶点从模型空间换到裁剪空间并做透视除法到ndc空间
    glm::vec4 vScreenPos = uniform->mvpMatrix * glm::vec4(position, 1.0f);
    const float w = std::abs(vScreenPos.w) > kEps ? vScreenPos.w : 1.0f;
    glm::vec4 ndcPos = {vScreenPos.x / w, vScreenPos.y / w, vScreenPos.z / w, 1.0f};
    out->pos = ndcPos;
    out->uv = uv;
    out->color = color;
    out->normal = worldNormal;
    return out;
}

glm::vec4 Default3DShader::fragmentShader(const FragmentAttrib* in, const Uniform* uniformBase) {
    return sample3D(in, uniformBase);
}

glm::vec4 LambertLight3DShader::fragmentShader(const FragmentAttrib* in, const Uniform* uniformBase) {
    const glm::vec4 base = sample3D(in, uniformBase);
    const auto& p = uniformBase->fragParams;
    glm::vec3 viewDir = safeNormalize(v3(p, 8) - in->worldPos, glm::vec3(0, 0, 1));
    glm::vec3 n = safeNormalize(in->normal, glm::vec3(0, 1, 0));
    if (glm::dot(n, viewDir) < 0.0f) n = -n; // 双面光照，与 GLSL 一致

    const glm::vec3 l = safeNormalize(v3(p, 0), glm::vec3(0, 1, 0));
    const float ndotl = std::max(glm::dot(n, l), 0.0f) * std::max(p[3], 0.0f);
    const glm::vec3 ambient = v3(p, 4);
    const glm::vec3 lit = glm::vec3(base) * (ambient + ndotl);
    return {lit.r, lit.g, lit.b, base.a};
}

glm::vec4 BlinnPhongLight3DShader::fragmentShader(const FragmentAttrib* in, const Uniform* uniformBase) {
    const glm::vec4 base = sample3D(in, uniformBase);
    const auto& p = uniformBase->fragParams;
    glm::vec3 viewDir = safeNormalize(v3(p, 8) - in->worldPos, glm::vec3(0, 0, 1));
    glm::vec3 n = safeNormalize(in->normal, glm::vec3(0, 1, 0));
    if (glm::dot(n, viewDir) < 0.0f) n = -n;

    const glm::vec3 l = safeNormalize(v3(p, 0), glm::vec3(0, 1, 0));
    const glm::vec3 h = safeNormalize(l + viewDir, l);
    const float diffuse = std::max(glm::dot(n, l), 0.0f) * std::max(p[3], 0.0f);
    const float shininess = std::max(p[7], 1.0f);
    const float spec = std::pow(std::max(glm::dot(n, h), 0.0f), shininess) * std::max(p[11], 0.0f) *
                       (diffuse > 0.001f ? 1.0f : 0.0f);

    const glm::vec3 lit = glm::vec3(base) * (v3(p, 4) + diffuse) + glm::vec3(spec);
    return {lit.r, lit.g, lit.b, base.a};
}

glm::vec4 RimLight3DShader::fragmentShader(const FragmentAttrib* in, const Uniform* uniformBase) {
    const glm::vec4 base = sample3D(in, uniformBase);
    const auto& p = uniformBase->fragParams;
    glm::vec3 v = safeNormalize(v3(p, 8) - in->worldPos, glm::vec3(0, 0, 1));
    glm::vec3 n = safeNormalize(in->normal, glm::vec3(0, 1, 0));
    if (glm::dot(n, v) < 0.0f) n = -n;

    const glm::vec3 l = safeNormalize(v3(p, 0), glm::vec3(0, 1, 0));
    const float diffuse = std::max(glm::dot(n, l), 0.0f);
    const float rim = std::pow(1.0f - std::clamp(glm::dot(n, v), 0.0f, 1.0f), std::max(p[15], 0.5f));

    const glm::vec3 lit = glm::vec3(base) * (v3(p, 4) + diffuse * 0.85f) + v3(p, 12) * rim;
    return {lit.r, lit.g, lit.b, base.a};
}

glm::vec4 ToonLight3DShader::fragmentShader(const FragmentAttrib* in, const Uniform* uniformBase) {
    const glm::vec4 base = sample3D(in, uniformBase);
    const auto& p = uniformBase->fragParams;
    glm::vec3 viewDir = safeNormalize(v3(p, 8) - in->worldPos, glm::vec3(0, 0, 1));
    glm::vec3 n = safeNormalize(in->normal, glm::vec3(0, 1, 0));
    if (glm::dot(n, viewDir) < 0.0f) n = -n;

    const glm::vec3 l = safeNormalize(v3(p, 0), glm::vec3(0, 1, 0));
    const float ndotl = std::max(glm::dot(n, l), 0.0f);
    const float steps = std::max(p[15], 1.0f);
    const float band = (std::floor(ndotl * steps) + 0.5f) / steps;

    const glm::vec3 lit = glm::vec3(base) * (v3(p, 4) + band);
    return {std::clamp(lit.r, 0.0f, 1.0f), std::clamp(lit.g, 0.0f, 1.0f), std::clamp(lit.b, 0.0f, 1.0f), base.a};
}

glm::vec4 FogLight3DShader::fragmentShader(const FragmentAttrib* in, const Uniform* uniformBase) {
    const glm::vec4 base = sample3D(in, uniformBase);
    const auto& p = uniformBase->fragParams;
    const glm::vec3 n = safeNormalize(in->normal, glm::vec3(0, 1, 0));
    const glm::vec3 l = safeNormalize(v3(p, 0), glm::vec3(0, 1, 0));
    const float ndotl = std::abs(glm::dot(n, l));

    const glm::vec3 lit = glm::vec3(base) * (v3(p, 4) + ndotl * 0.85f);
    const float start = std::max(p[12], 0.0f);
    const float end = std::max(p[13], start + 0.001f);
    const float fogFactor = std::clamp((in->viewDepth - start) / (end - start), 0.0f, 1.0f);
    const glm::vec3 fogColor = v3(p, 8);
    return {lit.r + (fogColor.r - lit.r) * fogFactor,
            lit.g + (fogColor.g - lit.g) * fogFactor,
            lit.b + (fogColor.b - lit.b) * fogFactor, base.a};
}

glm::vec4 NormalDebug3DShader::fragmentShader(const FragmentAttrib* in, const Uniform*) {
    const glm::vec3 n = safeNormalize(in->normal, glm::vec3(0, 1, 0));
    return {n.x * 0.5f + 0.5f, n.y * 0.5f + 0.5f, n.z * 0.5f + 0.5f, 1.0f};
}

glm::vec4 Depth3DShader::fragmentShader(const FragmentAttrib* in, const Uniform* uniformBase) {
    const float maxDist = std::max(uniformBase->fragParams[0], 0.001f);
    const float t = std::clamp(in->viewDepth / maxDist, 0.0f, 1.0f);
    return {t, t, t, 1.0f};
}

VertexShaderOutput* ComposeShader::vertexShader(const std::any& in, const Uniform *uniform) {
    auto out = new VertexShaderOutput();
    auto vert = std::any_cast<VertexCompose>(in);
    out->pos = {vert.pos.x, vert.pos.y, 0, 1};
    out->uv = vert.uv;
    out->color = {1, 1, 1, 1};
    return out;
}

glm::vec4 ComposeShader::fragmentShader(const FragmentAttrib* in, const Uniform *uniformBase) {
    glm::vec4 out;
    auto* uniform = static_cast<const UniformCompositor*>(uniformBase);
    //混合
    out = in->color;
    for (ColorBuffer* src : uniform->textures) {
        glm::vec4 srcColor = src->at(static_cast<int>(in->uv.x * src->width), static_cast<int>(in->uv.y * src->height));
        float a = 1 - (1 - out.a) * (1 - srcColor.a);
        if (a < 1e-6f) {
            out = {0, 0, 0, 0};
            continue;
        }
        out.r = (srcColor.r * srcColor.a + out.r * (1 - out.a)) / a;
        out.g = (srcColor.g * srcColor.a + out.g * (1 - out.a)) / a;
        out.b = (srcColor.b * srcColor.a + out.b * (1 - out.a)) / a;
        out.a = a;
    }
    return out;
}
