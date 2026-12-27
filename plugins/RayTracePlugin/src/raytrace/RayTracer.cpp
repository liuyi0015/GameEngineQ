#include "../Config.h"
#include "RayTracer.h"

#include <algorithm>
#include <atomic>
#include <cmath>
#include <limits>
#include <stdexcept>
#include <thread>

#include <SDL3/SDL_surface.h>
#include <SDL3_image/SDL_image.h>

#include "glm/geometric.hpp"
#include "glm/trigonometric.hpp"

namespace {
    constexpr float kInf = std::numeric_limits<float>::infinity();
    constexpr float kPi = 3.14159265358979323846f;
    constexpr float kEpsilon = 1.0e-4f;

    // 按像素坐标独立哈希种子（与线程调度无关，保证渲染结果 100% 可复现）
    uint32_t pixelSeed(int x, int y) {
        uint32_t h = static_cast<uint32_t>(x) * 374761393u + static_cast<uint32_t>(y) * 668265263u;
        h = (h ^ (h >> 13u)) * 1274126177u;
        return h ^ (h >> 16u);
    }

    struct Rng {
        uint32_t state;
        explicit Rng(uint32_t seed) : state(seed ? seed : 0x9E3779B9u) {}
        uint32_t nextU() {
            uint32_t word = (state ^ (state >> 15u)) * 2246822519u;
            state = state * 747796405u + 2891336453u;
            word = (word ^ (word >> 13u)) * 3266489917u;
            return word ^ (word >> 16u);
        }
        float next() { return static_cast<float>(nextU() & 0xFFFFFFu) / 16777216.0f; } // [0,1)
    };

    bool intersectAABB(const glm::vec3& origin, const glm::vec3& dir,
                       const glm::vec3& bmin, const glm::vec3& bmax, float tMin, float tMax) {
        float nearT = tMin, farT = tMax;
        for (int a = 0; a < 3; ++a) {
            if (std::abs(dir[a]) < 1e-12f) {
                if (origin[a] < bmin[a] || origin[a] > bmax[a]) return false;
                continue; // 该轴平行包围盒，不缩窄区间（避免 0*inf=NaN）
            }
            const float invD = 1.0f / dir[a];
            float t1 = (bmin[a] - origin[a]) * invD;
            float t2 = (bmax[a] - origin[a]) * invD;
            if (t1 > t2) std::swap(t1, t2);
            nearT = std::max(nearT, t1);
            farT = std::min(farT, t2);
            if (nearT > farT) return false;
        }
        return true;
    }

    bool intersectTriangle(const glm::vec3& origin, const glm::vec3& dir, const RayTriangle& tri,
                           float tMin, float& ioT, float& outU, float& outV) {
        const glm::vec3 e1 = tri.v1 - tri.v0;
        const glm::vec3 e2 = tri.v2 - tri.v0;
        const glm::vec3 pvec = glm::cross(dir, e2);
        const float det = glm::dot(e1, pvec);
        if (std::abs(det) < 1e-9f) return false;
        const float invDet = 1.0f / det;
        const glm::vec3 tvec = origin - tri.v0;
        const float u = glm::dot(tvec, pvec) * invDet;
        if (u < 0.0f || u > 1.0f) return false;
        const glm::vec3 qvec = glm::cross(tvec, e1);
        const float v = glm::dot(dir, qvec) * invDet;
        if (v < 0.0f || u + v > 1.0f) return false;
        const float t = glm::dot(e2, qvec) * invDet;
        if (t < tMin || t >= ioT) return false;
        ioT = t;
        outU = u;
        outV = v;
        return true;
    }

    // 双线性采样（REPEAT 平铺寻址），返回线性前的 RGB（0~1）
    glm::vec3 sampleTexture(const RayTexture& tex, glm::vec2 uv) {
        if (!tex.valid()) return glm::vec3(1.0f);
        uv.x -= std::floor(uv.x);
        uv.y -= std::floor(uv.y);
        const float fx = uv.x * tex.width - 0.5f;
        const float fy = uv.y * tex.height - 0.5f;
        const int ix0 = static_cast<int>(std::floor(fx));
        const int iy0 = static_cast<int>(std::floor(fy));
        const float tx = fx - ix0, ty = fy - iy0;
        auto fetch = [&](int ix, int iy) -> glm::vec3 {
            ix = ((ix % tex.width) + tex.width) % tex.width;
            iy = ((iy % tex.height) + tex.height) % tex.height;
            const size_t off = static_cast<size_t>(iy * tex.width + ix) * 4;
            return {tex.rgba[off] / 255.0f, tex.rgba[off + 1] / 255.0f, tex.rgba[off + 2] / 255.0f};
        };
        const glm::vec3 c00 = fetch(ix0, iy0), c10 = fetch(ix0 + 1, iy0);
        const glm::vec3 c01 = fetch(ix0, iy0 + 1), c11 = fetch(ix0 + 1, iy0 + 1);
        return (c00 * (1.0f - tx) + c10 * tx) * (1.0f - ty) + (c01 * (1.0f - tx) + c11 * tx) * ty;
    }

    // 以 n 为 Z 轴构建正交切线基
    void makeBasis(const glm::vec3& n, glm::vec3& t, glm::vec3& b) {
        const glm::vec3 up = std::abs(n.z) < 0.99f ? glm::vec3(0, 0, 1) : glm::vec3(1, 0, 0);
        t = glm::normalize(glm::cross(up, n));
        b = glm::cross(n, t);
    }

    uint8_t toByteToneMapped(float c, float exposure) {
        c = std::max(0.0f, c) * exposure;
        c = 1.0f - std::exp(-c); // 指数色调映射，保留高光色彩不硬截断
        c = std::pow(std::clamp(c, 0.0f, 1.0f), 1.0f / 2.2f);
        return static_cast<uint8_t>(std::lround(c * 255.0f));
    }
}

RayBvh::RayBvh(const std::vector<RayTriangle>& triangles) : tris(triangles) {
    indices.resize(tris.size());
    for (size_t i = 0; i < tris.size(); ++i) indices[i] = static_cast<int>(i);
    if (!tris.empty()) {
        nodes.reserve(tris.size());
        buildNode(0, static_cast<int>(tris.size()));
    }
}

int RayBvh::buildNode(int start, int count) {
    const int nodeIndex = static_cast<int>(nodes.size());
    nodes.push_back(Node{});
    glm::vec3 bmin(kInf), bmax(-kInf), cmin(kInf), cmax(-kInf);
    for (int i = start; i < start + count; ++i) {
        const auto& t = tris[static_cast<size_t>(indices[i])];
        const glm::vec3 tmin = glm::min(t.v0, glm::min(t.v1, t.v2));
        const glm::vec3 tmax = glm::max(t.v0, glm::max(t.v1, t.v2));
        const glm::vec3 centroid = (t.v0 + t.v1 + t.v2) / 3.0f;
        bmin = glm::min(bmin, tmin);
        bmax = glm::max(bmax, tmax);
        cmin = glm::min(cmin, centroid);
        cmax = glm::max(cmax, centroid);
    }
    nodes[nodeIndex].bmin = bmin - glm::vec3(1e-5f);
    nodes[nodeIndex].bmax = bmax + glm::vec3(1e-5f);

    if (count <= raytrace::config::kBvhLeafTriangles) {
        nodes[nodeIndex].start = start;
        nodes[nodeIndex].count = count;
        return nodeIndex;
    }

    const glm::vec3 extent = cmax - cmin;
    int axis = 0;
    if (extent.y > extent[axis]) axis = 1;
    if (extent.z > extent[axis]) axis = 2;
    const int mid = start + count / 2;
    std::nth_element(indices.begin() + start, indices.begin() + mid, indices.begin() + start + count,
        [&](int a, int b) {
            const auto& ta = tris[static_cast<size_t>(a)];
            const auto& tb = tris[static_cast<size_t>(b)];
            const float ca = (ta.v0[axis] + ta.v1[axis] + ta.v2[axis]);
            const float cb = (tb.v0[axis] + tb.v1[axis] + tb.v2[axis]);
            if (ca == cb) return a < b; // 严格弱序保证 nth_element 确定性
            return ca < cb;
        });

    nodes[nodeIndex].left = buildNode(start, mid - start);
    nodes[nodeIndex].right = buildNode(mid, start + count - mid);
    nodes[nodeIndex].start = -1;
    nodes[nodeIndex].count = 0;
    return nodeIndex;
}

bool RayBvh::intersectClosest(const glm::vec3& origin, const glm::vec3& dir,
                              float tMin, float& ioTMax, RayHit& outHit) const {
    if (nodes.empty()) return false;
    int stack[raytrace::config::kBvhTraversalStackSize];
    int sp = 0;
    stack[sp++] = 0;
    bool found = false;
    while (sp > 0) {
        const Node& node = nodes[stack[--sp]];
        if (!intersectAABB(origin, dir, node.bmin, node.bmax, tMin, ioTMax)) continue;
        if (node.left < 0) {
            for (int i = node.start; i < node.start + node.count; ++i) {
                const int triIdx = indices[i];
                float u = 0.0f, v = 0.0f;
                float t = ioTMax;
                if (intersectTriangle(origin, dir, tris[static_cast<size_t>(triIdx)], tMin, t, u, v)) {
                    ioTMax = t;
                    outHit.t = t;
                    outHit.u = u;
                    outHit.v = v;
                    outHit.triangleIndex = triIdx;
                    found = true;
                }
            }
        } else {
            stack[sp++] = node.left;
            stack[sp++] = node.right;
        }
    }
    return found;
}

bool RayBvh::occluded(const glm::vec3& origin, const glm::vec3& dir, float tMin, float maxDist) const {
    if (nodes.empty()) return false;
    int stack[raytrace::config::kBvhTraversalStackSize];
    int sp = 0;
    stack[sp++] = 0;
    while (sp > 0) {
        const Node& node = nodes[stack[--sp]];
        if (!intersectAABB(origin, dir, node.bmin, node.bmax, tMin, maxDist)) continue;
        if (node.left < 0) {
            for (int i = node.start; i < node.start + node.count; ++i) {
                float t = maxDist, u = 0.0f, v = 0.0f;
                if (intersectTriangle(origin, dir, tris[static_cast<size_t>(indices[i])], tMin, t, u, v) &&
                    t < maxDist) {
                    return true;
                }
            }
        } else {
            stack[sp++] = node.left;
            stack[sp++] = node.right;
        }
    }
    return false;
}

bool RayImage::getPixelRGB(int x, int y, uint8_t& r, uint8_t& g, uint8_t& b) const {
    if (x < 0 || y < 0 || x >= width || y >= height || pixels.size() < static_cast<size_t>(width * height * 4)) {
        return false;
    }
    const size_t off = static_cast<size_t>(y * width + x) * 4;
    r = pixels[off];
    g = pixels[off + 1];
    b = pixels[off + 2];
    return true;
}

bool RayImage::savePng(const std::string& path) const {
    if (width <= 0 || height <= 0 || pixels.size() < static_cast<size_t>(width * height * 4)) {
        return false;
    }
    SDL_Surface* surface = SDL_CreateSurface(width, height, SDL_PIXELFORMAT_RGBA32);
    if (surface == nullptr) return false;
    for (int y = 0; y < height; ++y) {
        const uint8_t* src = &pixels[static_cast<size_t>(y * width) * 4];
        uint32_t* dst = reinterpret_cast<uint32_t*>(static_cast<uint8_t*>(surface->pixels) + y * surface->pitch);
        for (int x = 0; x < width; ++x) {
            dst[x] = SDL_MapSurfaceRGBA(surface, src[x * 4], src[x * 4 + 1], src[x * 4 + 2], src[x * 4 + 3]);
        }
    }
    const bool ok = IMG_SavePNG(surface, path.c_str());
    SDL_DestroySurface(surface);
    return ok;
}

namespace {
    struct LightSampleDir {
        glm::vec3 dir;
        float maxDist;
    };

    // 为一个光源生成单条采样射线（平行光立体角内扰动，点/聚光在灯周小圆盘偏移）
    LightSampleDir makeLightRay(const RayLight& light, const glm::vec3& hitPos, Rng& rng) {
        if (light.type == 0) {
            glm::vec3 toLight = glm::normalize(-light.direction);
            glm::vec3 t, b;
            makeBasis(toLight, t, b);
            const float spread = 0.04f; // 约 2.3° 平行光立体角，产生柔和边缘半影
            const glm::vec3 offset = t * ((rng.next() - 0.5f) * 2.0f * spread) +
                                     b * ((rng.next() - 0.5f) * 2.0f * spread);
            return {glm::normalize(toLight + offset), kInf};
        }
        const float r = std::max(0.12f, light.range * 0.025f) * std::sqrt(rng.next());
        const float phi = 2.0f * kPi * rng.next();
        glm::vec3 t, b;
        makeBasis(glm::normalize(hitPos - light.position), t, b);
        const glm::vec3 lightPos = light.position + t * (r * std::cos(phi)) + b * (r * std::sin(phi));
        const glm::vec3 delta = lightPos - hitPos;
        const float dist = glm::length(delta);
        return {dist > 1e-5f ? delta / dist : glm::vec3(0, 1, 0), std::max(0.0f, dist - 0.05f)};
    }

    float lightAttenuation(const RayLight& light, const glm::vec3& hitPos, const glm::vec3& toLight) {
        if (light.type == 0) return 1.0f;
        const float d = glm::length(light.position - hitPos);
        if (d >= light.range) return 0.0f;
        float r = d / std::max(light.range, 1e-4f);
        float atten = std::max(0.0f, 1.0f - r * r);
        atten *= atten;
        if (light.type == 2) {
            const float cosAngle = glm::dot(light.direction, -toLight);
            float spot = std::clamp((cosAngle - light.cosOuter) /
                                    std::max(light.cosInner - light.cosOuter, 1e-4f), 0.0f, 1.0f);
            atten *= spot * spot;
        }
        return atten;
    }

    glm::vec3 traceRay(const RaySceneSnapshot& snap, const RayBvh& bvh,
                       const glm::vec3& origin, const glm::vec3& dir, int depth, Rng& rng) {
        const RayRenderSettings& s = snap.settings;
        float tMax = kInf;
        RayHit hit{};
        if (!bvh.intersectClosest(origin, dir, kEpsilon, tMax, hit)) {
            const float t = std::clamp(dir.y * 0.5f + 0.5f, 0.0f, 1.0f);
            return s.skyBottom * (1.0f - t) + s.skyTop * t; // 天空渐变背景
        }

        const RayTriangle& tri = snap.triangles[static_cast<size_t>(hit.triangleIndex)];
        const float w = 1.0f - hit.u - hit.v;
        const glm::vec3 hitPos = origin + dir * hit.t;

        glm::vec3 N = tri.n0 * w + tri.n1 * hit.u + tri.n2 * hit.v;
        if (glm::length(N) < 1e-6f) N = glm::cross(tri.v1 - tri.v0, tri.v2 - tri.v0);
        N = glm::normalize(N);

        const glm::vec3 vCol = tri.c0 * w + tri.c1 * hit.u + tri.c2 * hit.v;
        const RayMaterialData& mat = (tri.materialIndex >= 0 &&
                                      tri.materialIndex < static_cast<int>(snap.materials.size()))
                                         ? snap.materials[static_cast<size_t>(tri.materialIndex)]
                                         : snap.materials[0];
        const RayMaterial& mp = mat.params;
        glm::vec3 albedo = vCol * mp.tint;
        if (mat.textureIndex >= 0 && mat.textureIndex < static_cast<int>(snap.textures.size())) {
            const glm::vec2 uv = tri.uv0 * w + tri.uv1 * hit.u + tri.uv2 * hit.v;
            albedo = albedo * sampleTexture(snap.textures[static_cast<size_t>(mat.textureIndex)], uv);
        }

        // 着色法线朝向入射侧（用于漫反射/高光/AO），折射法线单独按内外处理
        const bool entering = glm::dot(dir, N) < 0.0f;
        glm::vec3 Ns = entering ? N : -N;
        const glm::vec3 viewDir = -dir; // 由交点指向观察者/上一反射点

        glm::vec3 diffuseSum(0.0f);
        glm::vec3 specSum(0.0f);
        // 仅主相机光线做多采样软阴影与 AO；递归反射/折射子光线用单条阴影且不做 AO，避免指数级采样爆炸
        const int shadowSamples = (depth == 0) ? std::max(1, s.shadowSamples) : 1;

        for (const RayLight& light : snap.lights) {
            if (light.intensity <= 0.0f) continue;
            // 按阴影采样数累加各采样方向的可见光照贡献（软阴影：部分光线被挡形成平滑半影）
            glm::vec3 lightAccumD(0.0f), lightAccumS(0.0f);
            for (int si = 0; si < shadowSamples; ++si) {
                const LightSampleDir lr = makeLightRay(light, hitPos, rng);
                const glm::vec3 toLight = lr.dir;
                const float ndotl = glm::dot(Ns, toLight);
                if (ndotl <= 0.0f) continue;
                const float atten = lightAttenuation(light, hitPos, toLight);
                if (atten <= 0.0001f) continue;
                // 阴影射线发向光源：maxDist 用距离衰减对应的距离限制，平行光 inf
                const float maxShadowDist = (light.type == 0) ? kInf : lr.maxDist;
                if (bvh.occluded(hitPos + Ns * 1.5e-3f, toLight, kEpsilon, maxShadowDist - 0.05f)) continue;

                const glm::vec3 radiance = light.color * (light.intensity * atten);
                lightAccumD += radiance * ndotl;
                const glm::vec3 h = glm::normalize(toLight + viewDir);
                const float spec = std::pow(std::max(glm::dot(Ns, h), 0.0f), std::max(1.0f, mp.shininess)) *
                                   mp.specularStrength * ndotl;
                lightAccumS += radiance * spec;
            }
            diffuseSum += lightAccumD / static_cast<float>(shadowSamples);
            specSum += lightAccumS / static_cast<float>(shadowSamples);
        }

        // 环境光 + AO（余弦加权半球采样，可见度均值即无偏环境光遮蔽系数）
        glm::vec3 ambientFactor = s.ambient;
        if (depth == 0 && s.aoSamples > 0) {
            glm::vec3 t, b;
            makeBasis(Ns, t, b);
            int unoccluded = 0;
            const float aoDist = std::max(0.1f, s.aoDistance);
            for (int ai = 0; ai < s.aoSamples; ++ai) {
                const float u1 = rng.next(), u2 = rng.next();
                const float phi = 2.0f * kPi * u1;
                const float cosTheta = std::sqrt(1.0f - u2);
                const float sinTheta = std::sqrt(u2);
                const glm::vec3 localDir(std::cos(phi) * sinTheta, std::sin(phi) * sinTheta, cosTheta);
                const glm::vec3 worldDir = glm::normalize(t * localDir.x + b * localDir.y + Ns * localDir.z);
                if (!bvh.occluded(hitPos + Ns * 1.5e-3f, worldDir, kEpsilon, aoDist)) {
                    ++unoccluded;
                }
            }
            const float visibility = static_cast<float>(unoccluded) / static_cast<float>(s.aoSamples);
            ambientFactor *= (1.0f - std::clamp(s.aoStrength, 0.0f, 1.0f) * (1.0f - visibility));
        }

        const glm::vec3 localColor = albedo * (ambientFactor + diffuseSum) + specSum;
        if (depth >= std::max(1, s.maxDepth)) {
            return localColor;
        }

        glm::vec3 result = localColor;
        const float cosTheta = std::clamp(glm::dot(viewDir, Ns), 0.0f, 1.0f);
        if (mp.transparency > 0.0f) {
            const float ior = std::max(1.0f, mp.ior);
            const float eta = entering ? (1.0f / ior) : ior;
            glm::vec3 refrDir = glm::refract(dir, Ns, eta);
            glm::vec3 refrOrigin;
            if (glm::length(refrDir) < 1e-5f) {
                // 全内反射：退化为内部反射射线
                refrDir = glm::reflect(dir, Ns);
                refrOrigin = hitPos + Ns * kEpsilon;
            } else {
                refrDir = glm::normalize(refrDir);
                refrOrigin = hitPos - Ns * kEpsilon;
            }
            glm::vec3 refrCol = traceRay(snap, bvh, refrOrigin, refrDir, depth + 1, rng);
            // 玻璃颜色由 tint 与 albedo 微调
            refrCol *= (albedo * 0.5f + glm::vec3(0.5f));

            const float r0 = std::pow((ior - 1.0f) / (ior + 1.0f), 2.0f);
            const float F = r0 + (1.0f - r0) * std::pow(1.0f - cosTheta, 5.0f);
            glm::vec3 transCol = refrCol * std::clamp(mp.transparency, 0.0f, 1.0f) +
                                 localColor * (1.0f - std::clamp(mp.transparency, 0.0f, 1.0f));
            result = transCol * (1.0f - F) + traceRay(snap, bvh, hitPos + Ns * kEpsilon,
                         glm::normalize(glm::reflect(dir, Ns)), depth + 1, rng) * F;
        } else if (mp.reflectivity > 0.0f) {
            const float r = std::clamp(mp.reflectivity, 0.0f, 1.0f);
            const float F = r + (1.0f - r) * std::pow(1.0f - cosTheta, 5.0f) * 0.5f; // 菲涅尔掠射增强
            const float mixF = std::clamp(F, 0.0f, 1.0f);
            const glm::vec3 reflCol = traceRay(snap, bvh, hitPos + Ns * kEpsilon,
                glm::normalize(glm::reflect(dir, Ns)), depth + 1, rng);
            result = localColor * (1.0f - mixF) + reflCol * mixF;
        }
        return result;
    }
}

RayImage renderRayTrace(const RaySceneSnapshot& snapshot) {
    RayImage image;
    image.width = std::max(1, snapshot.settings.width);
    image.height = std::max(1, snapshot.settings.height);
    image.pixels.assign(static_cast<size_t>(image.width) * image.height * 4, 0);
    if (snapshot.triangles.empty()) {
        // 空场景直接画背景渐变（仍走并行路径保持简单：直接填背景）
    }

    RayBvh bvh(snapshot.triangles);
    const RayRenderSettings& s = snapshot.settings;
    const float aspect = static_cast<float>(image.width) / static_cast<float>(image.height);
    const glm::vec3 fwd = glm::normalize(s.cameraForward);
    glm::vec3 right = glm::cross(fwd, s.cameraUp);
    right = glm::length(right) < 1e-5f ? glm::vec3(1, 0, 0) : glm::normalize(right);
    const glm::vec3 up = glm::cross(right, fwd);
    const float tanHalfFov = std::tan(glm::radians(s.fovDegrees) * 0.5f);

    unsigned int threads = s.threadCount > 0 ? static_cast<unsigned int>(s.threadCount)
                                             : std::max(1u, std::thread::hardware_concurrency());
    threads = std::max(1u, std::min(threads, 64u));

    std::atomic<int> nextRow{0};
    const int totalRows = image.height;
    auto worker = [&]() {
        while (true) {
            const int y = nextRow.fetch_add(1, std::memory_order_relaxed);
            if (y >= totalRows) break;
            Rng rng(pixelSeed(y, 1337)); // 每行内按像素重设种子，与并行行分配无关
            for (int x = 0; x < image.width; ++x) {
                const float px = (2.0f * (static_cast<float>(x) + 0.5f) / image.width - 1.0f) * aspect;
                const float py = 1.0f - 2.0f * (static_cast<float>(y) + 0.5f) / image.height;
                const glm::vec3 dir = glm::normalize(fwd + right * (px * tanHalfFov) + up * (py * tanHalfFov));
                Rng pixelRng(pixelSeed(x, y));
                const glm::vec3 col = traceRay(snapshot, bvh, s.cameraPos, dir, 0, pixelRng);
                const size_t off = static_cast<size_t>(y * image.width + x) * 4;
                image.pixels[off] = toByteToneMapped(col.r, s.exposure);
                image.pixels[off + 1] = toByteToneMapped(col.g, s.exposure);
                image.pixels[off + 2] = toByteToneMapped(col.b, s.exposure);
                image.pixels[off + 3] = 255;
            }
        }
    };

    if (threads <= 1) {
        worker();
    } else {
        std::vector<std::thread> pool;
        pool.reserve(threads - 1);
        for (unsigned int i = 1; i < threads; ++i) pool.emplace_back(worker);
        worker(); // 主线程同样参与计算，减少一线程空等
        for (auto& t : pool) t.join();
    }
    return image;
}
