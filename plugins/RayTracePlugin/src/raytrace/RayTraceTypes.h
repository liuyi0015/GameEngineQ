//
// RayTracePlugin：CPU 多线程光线追踪（Whitted 风格：软阴影 + 镜面反射 + 玻璃折射 + AO）。
// 纯数据结构定义：渲染器不依赖 ECS / 窗口 / GPU，所有贴图在收集阶段拷贝为只读 RGBA 缓冲。
//

#ifndef GAMEENGINEQ_RAYTRACETYPES_H
#define GAMEENGINEQ_RAYTRACETYPES_H

#include <cstdint>
#include <string>
#include <vector>

#include "glm/vec2.hpp"
#include "glm/vec3.hpp"

// 材质可选配置：放在 Material.passRecipeMap["ray_material"] 中（值类型为该结构体，非 std::array）。
// 缺省时使用默认构造值（纯漫反射 + 常规高光）。
struct RayMaterial {
    float reflectivity = 0.0f;       // 镜面反射率 [0,1]：1 为纯镜子（镀铬金属可设 0.85~0.95）
    float transparency = 0.0f;       // 折射透明度 [0,1]：>0 时按玻璃处理
    float ior = 1.5f;                // 折射率（玻璃约 1.5，水约 1.33）
    float shininess = 32.0f;         // Blinn-Phong 高光锐度
    float specularStrength = 0.25f;  // 高光强度
    glm::vec3 tint{1.0f, 1.0f, 1.0f};// 材质额外颜色乘子（如玻璃淡青 tint={0.85,1.0,0.95}）
};

// 渲染参数：显式指定分辨率、相机与采样质量。
struct RayRenderSettings {
    int width = 640;
    int height = 360;
    float fovDegrees = 45.0f;        // 垂直视场角（度）
    glm::vec3 cameraPos{0.0f, 5.0f, 12.0f};
    glm::vec3 cameraForward{0.0f, -0.2f, -1.0f}; // 非单位向量亦可，内部归一化
    glm::vec3 cameraUp{0.0f, 1.0f, 0.0f};

    glm::vec3 ambient{0.18f, 0.19f, 0.22f};      // 基础环境光颜色
    glm::vec3 skyTop{0.22f, 0.36f, 0.62f};       // 天空背景顶部色（未命中任何几何时）
    glm::vec3 skyBottom{0.09f, 0.10f, 0.13f};    // 天空背景底部色

    int shadowSamples = 4;   // 每盏灯的阴影射线数（>1 时产生软阴影半影；1 为硬阴影）
    int aoSamples = 0;       // 环境光遮蔽采样数（0 关闭 AO）
    float aoDistance = 3.5f; // AO 探测最大距离（米）
    float aoStrength = 0.85f;// AO 强度（0~1）
    int maxDepth = 4;        // 最大反射/折射递归深度
    float exposure = 1.0f;   // 曝光系数（指数色调映射 + 2.2 gamma 校正前）
    int threadCount = 0;     // 渲染线程数（0 = 自动取硬件并发数）
};

struct RayTriangle {
    glm::vec3 v0{0.0f}, v1{0.0f}, v2{0.0f};
    glm::vec3 n0{0.0f, 1.0f, 0.0f}, n1{0.0f, 1.0f, 0.0f}, n2{0.0f, 1.0f, 0.0f};
    glm::vec2 uv0{0.0f}, uv1{0.0f}, uv2{0.0f};
    glm::vec3 c0{1.0f}, c1{1.0f}, c2{1.0f}; // 顶点颜色（插值后与贴图相乘）
    int materialIndex = 0;                  // 指向 RaySceneSnapshot::materials
};

// 已拷贝到插件内部的贴图数据（紧凑 RGBA 字节，非拥有外部指针，多线程只读安全）
struct RayTexture {
    int width = 0;
    int height = 0;
    std::vector<uint8_t> rgba; // width*height*4，左上原点（v=0 为第一行）

    bool valid() const { return width > 0 && height > 0 && rgba.size() >= static_cast<size_t>(width * height * 4); }
};

struct RayMaterialData {
    RayMaterial params{};
    int textureIndex = -1; // -1 表示纯颜色材质（仅用三角形顶点色乘 tint）
};

// 收集后的场景光源（类型与引擎 LightComponents 对齐：0=平行光, 1=点光, 2=聚光）
struct RayLight {
    int type = 0;
    glm::vec3 position{0.0f};   // 点光/聚光世界位置
    glm::vec3 direction{0.0f, -1.0f, 0.0f}; // 平行/聚光的光线传播方向（已归一化）
    glm::vec3 color{1.0f, 1.0f, 1.0f};
    float intensity = 1.0f;
    float range = 20.0f;
    float cosInner = 1.0f;
    float cosOuter = 0.8f;
};

struct RaySceneSnapshot {
    std::vector<RayTriangle> triangles;
    std::vector<RayMaterialData> materials; // 至少保留一个默认材质（索引 0），避免空材质数组
    std::vector<RayTexture> textures;
    std::vector<RayLight> lights;
    RayRenderSettings settings{};

    RaySceneSnapshot() { materials.emplace_back(); }
};

// 渲染输出图像：RGBA 8bit 像素（与 SDL_Surface RGBA32 兼容），支持写 PNG。
struct RayImage {
    int width = 0;
    int height = 0;
    std::vector<uint8_t> pixels; // width*height*4，RGBA 字节序

    // 按像素坐标取 RGB（0~255），便于单元测试断言亮度/颜色
    bool getPixelRGB(int x, int y, uint8_t& r, uint8_t& g, uint8_t& b) const;
    bool savePng(const std::string& path) const;
};

#endif //GAMEENGINEQ_RAYTRACETYPES_H
