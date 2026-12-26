//
// Created by abc17 on 2026/9/6.
//

#ifndef GAMEENGINEQ_PIPELINES_H
#define GAMEENGINEQ_PIPELINES_H

#include <array>
#include <string>

#include "renderer/soft-render/GpuSimulator.h"

// 与 GPU 端 engine/assets/shader 同名管线对应的 CPU 实现（软渲染直接执行 C++，不解析 .glsl/.spv）。
// 材质约定与 GPU 统一：Material.passRecipeMap["shader_pipeline"] 选管线名，["frag_params"] 传参数数组。
// 返回与 GPU 管线表一致的默认 fragParams（16 个 float，2D 用前 8 个）：
std::array<float, 16> defaultSoftFragParams(const std::string& pipelineName);

class Default2DShader : public IShader {
public:
    VertexShaderOutput* vertexShader(const std::any& in, const Uniform* uniform) override;
    glm::vec4 fragmentShader(const FragmentAttrib* in, const Uniform* uniform) override;
};

// "2d_tint"：贴图/顶点色乘 fragParams[0..3]（RGBA）
class Tint2DShader : public Default2DShader {
public:
    glm::vec4 fragmentShader(const FragmentAttrib* in, const Uniform* uniform) override;
};

// "2d_grayscale"：灰度混合，权重为 fragParams[4]（0..1）
class Grayscale2DShader : public Default2DShader {
public:
    glm::vec4 fragmentShader(const FragmentAttrib* in, const Uniform* uniform) override;
};

// "2d_flash"：向 fragParams[0..2] 闪光色混合，强度 fragParams[4]，保留原 alpha
class Flash2DShader : public Default2DShader {
public:
    glm::vec4 fragmentShader(const FragmentAttrib* in, const Uniform* uniform) override;
};

class Default3DShader : public IShader {
public:
    VertexShaderOutput* vertexShader(const std::any& in, const Uniform* uniform) override;
    glm::vec4 fragmentShader(const FragmentAttrib* in, const Uniform* uniform) override;
};

// "3d_lambert"：使用软渲染顶点自带的 normal（比 GPU 面法线更平滑），参数语义同 3d_lambert.frag.glsl
class LambertLight3DShader : public Default3DShader {
public:
    glm::vec4 fragmentShader(const FragmentAttrib* in, const Uniform* uniform) override;
};

// "3d_blinn_phong"：补齐原空壳实现，参数语义同 3d_blinn_phong.frag.glsl
class BlinnPhongLight3DShader : public Default3DShader {
public:
    glm::vec4 fragmentShader(const FragmentAttrib* in, const Uniform* uniform) override;
};

// "3d_rim"：菲涅尔边缘光（参数同 3d_rim.frag.glsl）
class RimLight3DShader : public Default3DShader {
public:
    glm::vec4 fragmentShader(const FragmentAttrib* in, const Uniform* uniform) override;
};

// "3d_toon"：卡通阶梯光照（参数同 3d_toon.frag.glsl）
class ToonLight3DShader : public Default3DShader {
public:
    glm::vec4 fragmentShader(const FragmentAttrib* in, const Uniform* uniform) override;
};

// "3d_fog"：漫反射 + 线性距离雾（参数同 3d_fog.frag.glsl）
class FogLight3DShader : public Default3DShader {
public:
    glm::vec4 fragmentShader(const FragmentAttrib* in, const Uniform* uniform) override;
};

// "3d_normal"：法线伪彩色调试（软渲染使用插值后的顶点法线，无参数）
class NormalDebug3DShader : public Default3DShader {
public:
    glm::vec4 fragmentShader(const FragmentAttrib* in, const Uniform* uniform) override;
};

// "3d_depth"：线性视空间深度灰度（参数 p0.x = fragParams[0] 最大深度，默认 50）
class Depth3DShader : public Default3DShader {
public:
    glm::vec4 fragmentShader(const FragmentAttrib* in, const Uniform* uniform) override;
};

class ComposeShader : public IShader {
public:
    VertexShaderOutput* vertexShader(const std::any& in, const Uniform* uniform) override;
    glm::vec4 fragmentShader(const FragmentAttrib* in, const Uniform* uniform) override;
};
#endif //GAMEENGINEQ_PIPELINES_H
