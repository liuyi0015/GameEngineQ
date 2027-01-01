#include "TownExterior.h"

#include "../Config.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <utility>
#include <vector>

#include <glm/geometric.hpp>
#include <glm/vec3.hpp>
#include <glm/vec4.hpp>

#include "MeshBuilder.h"

namespace {

    constexpr float PI = 3.14159265f;
    glm::vec4 C(float r, float g, float b, float a = 1.0f) { return {r, g, b, a}; }
    glm::vec4 scaleCol(glm::vec4 c, float s) { return {c.r * s, c.g * s, c.b * s, c.a}; }

    void addWorldBox(MeshBuilder& mb, const city::Box3& b, glm::vec4 c) {
        mb.addBox({(b.minX + b.maxX) * 0.5f, (b.minY + b.maxY) * 0.5f, (b.minZ + b.maxZ) * 0.5f},
                  {b.maxX - b.minX, b.maxY - b.minY, b.maxZ - b.minZ}, c, 3.2f, 3.4f, 63);
    }

    glm::vec3 faceNormal(const glm::vec3& a, const glm::vec3& b, const glm::vec3& c) {
        const glm::vec3 n = glm::cross(b - a, c - a);
        const float l = glm::length(n);
        return l > 1e-6f ? n / l : glm::vec3(0, 1, 0);
    }

    // 楼栋规范局部坐标辅助：所有局部盒在 90° 整数倍旋转下仍是世界轴对齐盒，斜屋顶则用 localToWorld 变换四角
    struct LocalGeo {
        const city::BuildingInstance& b;
        float halfT = city::WALL_T * 0.5f;

        glm::vec3 pt(float lx, float y, float lz) const {
            float wx, wz;
            b.localToWorld(lx, lz, wx, wz);
            return {wx, y, wz};
        }

        void box(MeshBuilder& mb, float lx0, float lz0, float lx1, float lz1, float y0, float y1, glm::vec4 c) const {
            if (lx1 < lx0) std::swap(lx0, lx1);
            if (lz1 < lz0) std::swap(lz0, lz1);
            if (lx1 - lx0 < 0.005f || lz1 - lz0 < 0.005f || y1 - y0 < 0.005f) return;
            addWorldBox(mb, b.localBoxToWorld(lx0, lz0, lx1, lz1, y0, y1), c);
        }

        // side: 0=local z=id 正立面(+Z), 1=local z=0 北立面(-Z), 2=local x=0 西立面(-X), 3=local x=iw 东立面(+X)
        void faceBox(MeshBuilder& mb, int side, float uc, float off, float halfSpanU, float halfThick,
                     float y0, float y1, glm::vec4 c) const {
            const float fixed = (side == 0) ? b.id : (side == 1 ? 0.0f : (side == 2 ? 0.0f : b.iw));
            if (side <= 1) box(mb, uc - halfSpanU, fixed + off - halfThick, uc + halfSpanU, fixed + off + halfThick, y0, y1, c);
            else box(mb, fixed + off - halfThick, uc - halfSpanU, fixed + off + halfThick, uc + halfSpanU, y0, y1, c);
        }

        void quadL(MeshBuilder& mb, float x0, float y0, float z0, float x1, float y1, float z1,
                   float x2, float y2, float z2, float x3, float y3, float z3, glm::vec4 c) const {
            const glm::vec3 a = pt(x0, y0, z0), bb = pt(x1, y1, z1), cc = pt(x2, y2, z2), d = pt(x3, y3, z3);
            mb.addQuad(a, bb, cc, d, faceNormal(a, bb, cc), c, 1.5f, 1.5f);
        }

        void triL(MeshBuilder& mb, float x0, float y0, float z0, float x1, float y1, float z1,
                  float x2, float y2, float z2, glm::vec4 c) const {
            const glm::vec3 a = pt(x0, y0, z0), bb = pt(x1, y1, z1), cc = pt(x2, y2, z2);
            mb.addTri(a, bb, cc, faceNormal(a, bb, cc), c);
        }

        std::vector<std::pair<float, float>> intervalsFor(int side, int m) const {
            float u0 = 0.3f, u1 = (side <= 1) ? b.iw - 0.3f : b.id - 0.3f;
            std::vector<std::pair<float, float>> ops;
            if (m == 0) {
                if (side == 0 || side == 1) ops.push_back({city::CORR_W * 0.5f - 1.0f, city::CORR_W * 0.5f + 1.0f});
                else if (side == 2) {
                    const float zs = city::STAIR_SD + (b.id - city::STAIR_SD) * 0.5f;
                    ops.push_back({zs - 1.0f, zs + 1.0f});
                }
            }
            std::vector<std::pair<float, float>> out;
            float cur = u0;
            for (const auto& o : ops) {
                if (o.first > cur) out.push_back({cur, o.first});
                cur = std::max(cur, o.second);
            }
            if (u1 > cur) out.push_back({cur, u1});
            return out;
        }
    };

    uint32_t hash3(uint32_t a, uint32_t b, uint32_t c) {
        uint32_t h = a * 374761393u + b * 668265263u + c * 2147483647u;
        h = (h ^ (h >> 13)) * 1274126177u;
        return h ^ (h >> 16);
    }

    const glm::vec4 kWarmWindowColors[4] = {
        {1.00f, 0.80f, 0.47f, 1.0f}, {1.00f, 0.88f, 0.63f, 1.0f},
        {0.96f, 0.72f, 0.40f, 1.0f}, {1.00f, 0.93f, 0.76f, 1.0f}
    };

    void addGableRoof(const LocalGeo& g, MeshBuilder& solid, float roofY, glm::vec4 roofC, bool ridgeAlongX, uint32_t seed) {
        const float e = 0.68f; // 屋檐出挑
        const glm::vec4 wallC(g.b.wallR, g.b.wallG, g.b.wallB, 1.0f);
        const float rise = 2.6f + static_cast<float>(seed % 3u) * 0.45f;
        if (ridgeAlongX) {
            const float zA = -g.halfT - e, zB = g.b.id + g.halfT + e, zMid = (zA + zB) * 0.5f;
            const float xA = -g.halfT - e, xB = g.b.iw + g.halfT + e;
            // 前坡（zA -> zMid）与后坡（zMid -> zB）
            g.quadL(solid, xA, roofY, zA, xB, roofY, zA, xB, roofY + rise, zMid, xA, roofY + rise, zMid, roofC);
            g.quadL(solid, xA, roofY + rise, zMid, xB, roofY + rise, zMid, xB, roofY, zB, xA, roofY, zB, scaleCol(roofC, 0.92f));
            // 山墙三角填充（左右两端）
            g.triL(solid, -g.halfT, roofY, 0.0f, -g.halfT, roofY, g.b.id, -g.halfT, roofY + rise * 0.92f, g.b.id * 0.5f, wallC);
            g.triL(solid, g.b.iw, roofY, 0.0f, g.b.iw, roofY, g.b.id, g.b.iw, roofY + rise * 0.92f, g.b.id * 0.5f, wallC);
            // 封檐板与屋脊
            g.box(solid, xA - 0.05f, zA - 0.08f, xB + 0.05f, zA + 0.08f, roofY - 0.16f, roofY + 0.04f, C(0.92f, 0.89f, 0.84f));
            g.box(solid, xA - 0.05f, zB - 0.08f, xB + 0.05f, zB + 0.08f, roofY - 0.16f, roofY + 0.04f, C(0.92f, 0.89f, 0.84f));
            g.box(solid, xA, zMid - 0.14f, xB, zMid + 0.14f, roofY + rise - 0.05f, roofY + rise + 0.12f, scaleCol(roofC, 0.78f));
            // 老虎窗（前坡）与砖烟囱
            const float dx = g.b.iw * 0.62f;
            g.box(solid, dx - 0.9f, zA + 0.5f, dx + 0.9f, zA + 2.0f, roofY + 0.45f, roofY + 1.65f, wallC);
            g.box(solid, dx - 0.65f, zA + 0.42f, dx + 0.65f, zA + 0.50f, roofY + 0.62f, roofY + 1.45f, C(0.14f, 0.20f, 0.26f));
            g.quadL(solid, dx - 1.05f, roofY + 1.65f, zA + 0.35f, dx + 1.05f, roofY + 1.65f, zA + 0.35f,
                    dx + 0.9f, roofY + 2.2f, zA + 1.6f, dx - 0.9f, roofY + 2.2f, zA + 1.6f, scaleCol(roofC, 0.85f));
            const float cxL = g.b.iw * 0.22f;
            g.box(solid, cxL - 0.42f, g.b.id * 0.72f - 0.42f, cxL + 0.42f, g.b.id * 0.72f + 0.42f,
                  roofY + 1.0f, roofY + rise + 1.1f, C(0.62f, 0.33f, 0.26f));
            g.box(solid, cxL - 0.52f, g.b.id * 0.72f - 0.52f, cxL + 0.52f, g.b.id * 0.72f + 0.52f,
                  roofY + rise + 1.1f, roofY + rise + 1.28f, C(0.85f, 0.82f, 0.78f));
        } else {
            // 屋脊沿局部 Z 方向（旋转 90° 写法：x/z 对调）
            const float xA = -g.halfT - e, xB = g.b.iw + g.halfT + e, xMid = (xA + xB) * 0.5f;
            const float zA = -g.halfT - e, zB = g.b.id + g.halfT + e;
            g.quadL(solid, xA, roofY, zA, xMid, roofY + rise, zA, xMid, roofY + rise, zB, xA, roofY, zB, roofC);
            g.quadL(solid, xMid, roofY + rise, zA, xB, roofY, zA, xB, roofY, zB, xMid, roofY + rise, zB, scaleCol(roofC, 0.92f));
            g.triL(solid, 0.0f, roofY, -g.halfT, g.b.iw, roofY, -g.halfT, g.b.iw * 0.5f, roofY + rise * 0.92f, -g.halfT, wallC);
            g.triL(solid, 0.0f, roofY, g.b.id, g.b.iw, roofY, g.b.id, g.b.iw * 0.5f, roofY + rise * 0.92f, g.b.id, wallC);
            g.box(solid, xMid - 0.14f, zA, xMid + 0.14f, zB, roofY + rise - 0.05f, roofY + rise + 0.12f, scaleCol(roofC, 0.78f));
            const float dz = g.b.id * 0.62f;
            g.box(solid, xA + 0.5f, dz - 0.9f, xA + 2.0f, dz + 0.9f, roofY + 0.45f, roofY + 1.65f, wallC);
            g.box(solid, xA + 0.42f, dz - 0.65f, xA + 0.50f, dz + 0.65f, roofY + 0.62f, roofY + 1.45f, C(0.14f, 0.20f, 0.26f));
            g.quadL(solid, xA + 0.35f, roofY + 1.65f, dz - 1.05f, xA + 1.6f, roofY + 2.2f, dz - 0.9f,
                    xA + 1.6f, roofY + 2.2f, dz + 0.9f, xA + 0.35f, roofY + 1.65f, dz + 1.05f, scaleCol(roofC, 0.85f));
            const float czL = g.b.id * 0.22f;
            g.box(solid, g.b.iw * 0.72f - 0.42f, czL - 0.42f, g.b.iw * 0.72f + 0.42f, czL + 0.42f,
                  roofY + 1.0f, roofY + rise + 1.1f, C(0.62f, 0.33f, 0.26f));
        }
    }

    void buildOneBuildingExterior(const city::BuildingInstance& b, MeshBuilder& solid, MeshBuilder& emissive) {
        LocalGeo g{b};
        const glm::vec4 wallC(b.wallR, b.wallG, b.wallB, 1.0f);
        const glm::vec4 accent(b.accentR, b.accentG, b.accentB, 1.0f);
        const glm::vec4 trimC(0.93f, 0.91f, 0.86f, 1.0f);
        const glm::vec4 darkGlass(0.13f, 0.20f, 0.27f, 1.0f);
        const glm::vec4 frameC = (b.facadeStyle == city::FacadeStyle::CourtyardLoft) ? C(0.22f, 0.20f, 0.21f, 1.0f) : trimC;

        // 结构墙盒（含真实门洞）
        for (const auto& cb : b.wallBoxes) {
            addWorldBox(solid, cb.box, C(cb.r, cb.g, cb.b, cb.a));
        }

        const float roofY = city::INTERIOR_FLOOR_Y0 + static_cast<float>(b.floors) * city::FLOOR_H;
        const city::FacadeStyle st = b.facadeStyle;

        // 基座勒脚与层间腰线（腰线高于门楣 2.6m，不遮任何门洞）
        const float baseY = city::INTERIOR_FLOOR_Y0;
        for (int side = 0; side < 4; ++side) {
            const float span = (side <= 1) ? b.iw : b.id;
            g.faceBox(solid, side, span * 0.5f, (side == 0 || side == 3 ? 1.0f : -1.0f) * (g.halfT + 0.03f),
                      span * 0.5f, 0.04f, baseY - 0.1f, baseY + 0.32f, C(0.48f, 0.46f, 0.44f, 1.0f));
        }
        for (int m = 1; m <= b.floors; ++m) {
            const float yb = city::INTERIOR_FLOOR_Y0 + m * city::FLOOR_H - 0.08f;
            const glm::vec4 bc = (m == b.floors) ? trimC : C(0.87f, 0.85f, 0.80f, 1.0f);
            for (int side = 0; side < 4; ++side) {
                const float span = (side <= 1) ? b.iw : b.id;
                const float outS = (side == 0 || side == 3) ? 1.0f : -1.0f;
                g.faceBox(solid, side, span * 0.5f, outS * (g.halfT + 0.08f), span * 0.5f + 0.12f, 0.14f,
                          yb - 0.07f, yb + 0.09f, bc);
            }
        }

        // 立面窗户、阳台、骑楼与工业窗
        for (int m = 0; m < b.floors; ++m) {
            const float fy = city::INTERIOR_FLOOR_Y0 + m * city::FLOOR_H;
            for (int side = 0; side < 4; ++side) {
                const float span = (side <= 1) ? b.iw : b.id;
                const float outS = (side == 0 || side == 3) ? 1.0f : -1.0f;
                const auto intervals = g.intervalsFor(side, m);

                // 一层骑楼前廊：外挑 1.35m 骑楼楼板 + 立柱（让开正门轴线 ±1.3m）
                if (st == city::FacadeStyle::ShopArcade && m == 0 && side == 0) {
                    const float zCol = b.id + g.halfT + 1.15f;
                    for (float u = 0.35f; u <= b.iw - 0.2f; u += std::max(2.6f, (b.iw - 0.7f) / 5.0f)) {
                        if (std::fabs(u - city::CORR_W * 0.5f) < 1.35f) continue;
                        g.box(solid, u - 0.18f, zCol - 0.18f, u + 0.18f, zCol + 0.18f, city::SIDEWALK_Y, baseY + 2.95f, trimC);
                    }
                    g.box(solid, -0.2f, b.id, b.iw + 0.2f, zCol + 0.35f, baseY + 2.95f, baseY + 3.20f, accent);
                    // 骑楼前沿奶油/主色相间条纹垂幔
                    const float valW = (b.iw + 0.4f) / 12.0f;
                    for (int k = 0; k < 12; ++k) {
                        const float ua = -0.2f + k * valW;
                        g.box(solid, ua, zCol + 0.33f, ua + valW, zCol + 0.40f, baseY + 2.72f, baseY + 2.95f,
                              (k % 2 == 0) ? accent : C(0.96f, 0.94f, 0.88f, 1.0f));
                    }
                }

                for (size_t ii = 0; ii < intervals.size(); ++ii) {
                    const float s0 = intervals[ii].first, s1 = intervals[ii].second;
                    const float segLen = s1 - s0;
                    if (segLen < 1.5f) continue;

                    if (st == city::FacadeStyle::RibbonOffice) {
                        // 横向通长玻璃幕墙带 + 细竖梃
                        const float sill = (m == 0) ? 0.35f : 1.02f;
                        const float wh = (m == 0) ? 2.35f : 1.42f;
                        const float wyA = fy + sill, wyB = wyA + wh;
                        const float wOff = outS * (g.halfT + 0.02f);
                        const uint32_t h = hash3(b.uid, static_cast<uint32_t>(side * 13 + m), static_cast<uint32_t>(ii));
                        const bool lit = (h % 100u) < (m == 0 ? 72u : 34u);
                        if (lit) g.faceBox(emissive, side, (s0 + s1) * 0.5f, wOff, segLen * 0.5f, 0.04f, wyA, wyB, kWarmWindowColors[h % 4u]);
                        else g.faceBox(solid, side, (s0 + s1) * 0.5f, wOff, segLen * 0.5f, 0.04f, wyA, wyB, C(0.15f, 0.23f, 0.32f, 1.0f));
                        const int nMul = std::max(1, static_cast<int>(segLen / 1.35f));
                        for (int k = 0; k <= nMul; ++k) {
                            const float u = s0 + segLen * static_cast<float>(k) / static_cast<float>(nMul);
                            g.faceBox(solid, side, u, outS * (g.halfT + 0.05f), 0.04f, 0.03f, wyA, wyB, frameC);
                        }
                        continue;
                    }

                    const float spacing = (st == city::FacadeStyle::TownhouseGable) ? 3.1f
                                        : (st == city::FacadeStyle::CourtyardLoft) ? 4.2f
                                        : (st == city::FacadeStyle::Pavilion) ? 2.6f : 3.2f;
                    const int nWin = std::max(1, static_cast<int>(segLen / spacing));
                    const float bay = segLen / static_cast<float>(nWin);

                    for (int wI = 0; wI < nWin; ++wI) {
                        const float uc = s0 + (static_cast<float>(wI) + 0.5f) * bay;
                        const bool groundPavilionGlass = (st == city::FacadeStyle::Pavilion && m == 0);
                        const float ww = std::min(groundPavilionGlass ? 2.2f : (st == city::FacadeStyle::CourtyardLoft ? 2.7f : 1.55f), bay - 0.65f);
                        if (ww < 0.55f) continue;
                        const float sill = (m == 0) ? 0.55f : 0.92f;
                        const float wh = (m == 0) ? 2.05f : (st == city::FacadeStyle::CourtyardLoft ? 1.95f : 1.58f);
                        const float wyA = fy + sill, wyB = std::min(fy + city::FLOOR_H - 0.3f, wyA + wh);
                        const float wOff = outS * (g.halfT + 0.025f);
                        const uint32_t h = hash3(b.uid, static_cast<uint32_t>(side * 31 + m * 7), static_cast<uint32_t>(wI * 3 + ii));
                        const bool lit = groundPavilionGlass || ((h % 100u) < 40u);
                        if (lit) g.faceBox(emissive, side, uc, wOff, ww * 0.5f, 0.035f, wyA, wyB, kWarmWindowColors[h % 4u]);
                        else g.faceBox(solid, side, uc, wOff, ww * 0.5f, 0.035f, wyA, wyB, darkGlass);

                        // 窗台、窗眉与窗框中梃
                        const float fOff = outS * (g.halfT + 0.06f);
                        g.faceBox(solid, side, uc, fOff, ww * 0.5f + 0.12f, 0.08f, wyA - 0.09f, wyA, trimC);
                        g.faceBox(solid, side, uc, fOff * 0.96f, ww * 0.5f + 0.06f, 0.05f, wyB, wyB + 0.07f, frameC);
                        g.faceBox(solid, side, uc, outS * (g.halfT + 0.045f), 0.035f, 0.03f, wyA, wyB, frameC);
                        if (st == city::FacadeStyle::CourtyardLoft || groundPavilionGlass) {
                            g.faceBox(solid, side, uc, outS * (g.halfT + 0.045f), ww * 0.5f, 0.03f,
                                      (wyA + wyB) * 0.5f - 0.03f, (wyA + wyB) * 0.5f + 0.03f, frameC);
                        }
                        // 商店街百叶侧板
                        if (st == city::FacadeStyle::ShopArcade && m >= 1) {
                            g.faceBox(solid, side, uc - ww * 0.5f - 0.24f, fOff, 0.2f, 0.06f, wyA, wyB, accent);
                            g.faceBox(solid, side, uc + ww * 0.5f + 0.24f, fOff, 0.2f, 0.06f, wyA, wyB, accent);
                        }

                        // 阳台公寓：阳台板 + 三面栏杆 + 花箱（正立面全部层，侧面隔层）
                        const bool wantBalcony = (st == city::FacadeStyle::BalconyApartment && m >= 1 && (side <= 1 || (m % 2 == 0 && ii == 0 && wI == 0)));
                        if (wantBalcony) {
                            const float bw = ww + 0.85f, depth = 0.95f;
                            const float by0 = fy + 0.02f, by1 = fy + 0.17f;
                            const float bOff = outS * (g.halfT + depth * 0.5f);
                            g.faceBox(solid, side, uc, bOff, bw * 0.5f, depth * 0.5f, by0, by1, trimC);
                            // 顶扶手与外沿立杆
                            g.faceBox(solid, side, uc, outS * (g.halfT + depth - 0.04f), bw * 0.5f, 0.04f, fy + 1.02f, fy + 1.10f, frameC);
                            for (int p = 0; p < 6; ++p) {
                                const float pu = uc - bw * 0.5f + bw * static_cast<float>(p) / 5.0f;
                                g.faceBox(solid, side, pu, outS * (g.halfT + depth - 0.04f), 0.025f, 0.03f, by1, fy + 1.04f, frameC);
                            }
                            // 阳台花箱与花簇
                            g.faceBox(solid, side, uc, outS * (g.halfT + depth * 0.55f), bw * 0.30f, 0.16f, by1, by1 + 0.26f, C(0.45f, 0.28f, 0.20f, 1.0f));
                            g.faceBox(solid, side, uc, outS * (g.halfT + depth * 0.55f), bw * 0.29f, 0.14f, by1 + 0.26f, by1 + 0.42f, C(0.85f, 0.36f, 0.44f, 1.0f));
                        }
                    }
                }
            }
        }

        // 转角八字侧凸窗（CornerChamfer）：四层外角八角塔筒 + 尖锥屋顶
        if (st == city::FacadeStyle::CornerChamfer) {
            const glm::vec3 tc = g.pt(b.iw - 0.35f, 0.0f, b.id - 0.35f);
            solid.addCylinder({tc.x, baseY - 0.05f, tc.z}, 1.62f, 1.62f, (roofY - baseY) + 0.85f, 8, scaleCol(wallC, 1.06f), true);
            solid.addCylinder({tc.x, roofY + 0.65f, tc.z}, 1.85f, 1.85f, 0.22f, 8, trimC, true);
            static const glm::vec4 turretRoof(0.22f, 0.40f, 0.44f, 1.0f);
            solid.addCylinder({tc.x, roofY + 0.87f, tc.z}, 1.98f, 0.06f, 3.3f, 8, turretRoof, true);
            solid.addBox({tc.x, roofY + 4.35f, tc.z}, {0.22f, 0.32f, 0.22f}, C(0.95f, 0.80f, 0.35f, 1.0f), 0, 0, 63);
            for (int m = 0; m < b.floors; ++m) {
                const float wy = baseY + m * city::FLOOR_H + 1.1f;
                solid.addBox({tc.x + 1.55f, wy, tc.z}, {0.16f, 1.3f, 0.7f}, darkGlass, 0, 0, 63);
                solid.addBox({tc.x, wy, tc.z + 1.55f}, {0.7f, 1.3f, 0.16f}, darkGlass, 0, 0, 63);
            }
        }

        // 屋顶造型（按风格完全区分）
        const uint32_t rseed = static_cast<uint32_t>(b.uid);
        if (st == city::FacadeStyle::TownhouseGable) {
            static const glm::vec4 roofs[5] = {
                {0.70f, 0.28f, 0.20f, 1.0f}, {0.26f, 0.34f, 0.44f, 1.0f},
                {0.20f, 0.43f, 0.40f, 1.0f}, {0.46f, 0.28f, 0.30f, 1.0f}, {0.30f, 0.29f, 0.32f, 1.0f}
            };
            addGableRoof(g, solid, roofY, roofs[rseed % 5u], (rseed % 2u) == 0u, rseed);
        } else if (st == city::FacadeStyle::CourtyardLoft) {
            static const glm::vec4 loftRoofs[3] = {{0.30f, 0.27f, 0.27f, 1.0f}, {0.48f, 0.26f, 0.21f, 1.0f}, {0.24f, 0.34f, 0.36f, 1.0f}};
            addGableRoof(g, solid, roofY, loftRoofs[rseed % 3u], true, rseed + 1u);
            // 工业天窗条与高大砖烟囱
            g.box(solid, b.iw * 0.35f, b.id * 0.3f, b.iw * 0.45f, b.id * 0.7f, roofY + 2.0f, roofY + 2.35f, C(0.55f, 0.68f, 0.75f, 1.0f));
            g.box(solid, b.lw - 1.2f, 1.2f, b.lw - 0.2f, 2.2f, roofY, roofY + 5.4f, C(0.60f, 0.29f, 0.22f, 1.0f));
        } else if (st == city::FacadeStyle::RibbonOffice) {
            // 退台玻璃皇冠 + 暖金 LED 顶边灯环
            const float inset = 2.1f;
            g.box(solid, inset, inset + 1.5f, b.iw - inset, b.id - inset, roofY, roofY + 2.5f, C(0.22f, 0.31f, 0.40f, 1.0f));
            const float topY = roofY + 2.5f;
            g.box(emissive, inset - 0.06f, inset + 1.44f, b.iw - inset + 0.06f, inset + 1.58f, topY - 0.06f, topY + 0.08f, C(1.0f, 0.84f, 0.46f, 1.0f));
            g.box(emissive, inset - 0.06f, b.id - inset - 0.06f, b.iw - inset + 0.06f, b.id - inset + 0.08f, topY - 0.06f, topY + 0.08f, C(1.0f, 0.84f, 0.46f, 1.0f));
            g.box(emissive, inset - 0.06f, inset + 1.5f, inset + 0.06f, b.id - inset, topY - 0.06f, topY + 0.08f, C(1.0f, 0.84f, 0.46f, 1.0f));
            g.box(emissive, b.iw - inset - 0.06f, inset + 1.5f, b.iw - inset + 0.06f, b.id - inset, topY - 0.06f, topY + 0.08f, C(1.0f, 0.84f, 0.46f, 1.0f));
            // 立面竖向 accent 翼板
            for (float u : {0.45f, b.iw - 0.45f}) {
                g.box(solid, u - 0.22f, b.id + g.halfT, u + 0.22f, b.id + g.halfT + 0.26f, baseY + 3.2f, roofY, accent);
                g.box(solid, u - 0.22f, -g.halfT - 0.26f, u + 0.22f, -g.halfT, baseY + 3.2f, roofY, accent);
            }
        } else {
            // 平屋顶露台花园（阳台公寓/骑楼/庭院亭）：女儿墙 + 出檐压顶 + 屋顶花箱 + 楼梯间小屋
            for (int side = 0; side < 4; ++side) {
                const float span = (side <= 1) ? b.iw : b.id;
                const float outS = (side == 0 || side == 3) ? 1.0f : -1.0f;
                g.faceBox(solid, side, span * 0.5f, outS * (g.halfT - 0.08f), span * 0.5f, 0.14f, roofY, roofY + 0.62f, wallC);
                g.faceBox(solid, side, span * 0.5f, outS * (g.halfT + 0.02f), span * 0.5f + 0.15f, 0.2f, roofY + 0.62f, roofY + 0.76f, trimC);
            }
            const float px = std::max(city::CORR_W + 0.4f, b.lw * 0.45f);
            g.box(solid, px, 0.5f, px + 3.4f, 4.8f, roofY, roofY + 2.3f, scaleCol(wallC, 0.95f));
            if (st == city::FacadeStyle::BalconyApartment || st == city::FacadeStyle::Pavilion) {
                // 屋顶木质花架廊
                for (float ux : {b.iw * 0.35f, b.iw * 0.85f}) {
                    for (float uz : {b.id * 0.45f, b.id * 0.85f}) {
                        g.box(solid, ux - 0.09f, uz - 0.09f, ux + 0.09f, uz + 0.09f, roofY, roofY + 2.2f, C(0.50f, 0.34f, 0.22f, 1.0f));
                    }
                }
                g.box(solid, b.iw * 0.35f - 0.15f, b.id * 0.45f - 0.12f, b.iw * 0.85f + 0.15f, b.id * 0.45f + 0.12f, roofY + 2.2f, roofY + 2.32f, C(0.50f, 0.34f, 0.22f, 1.0f));
                g.box(solid, b.iw * 0.35f - 0.15f, b.id * 0.85f - 0.12f, b.iw * 0.85f + 0.15f, b.id * 0.85f + 0.12f, roofY + 2.2f, roofY + 2.32f, C(0.50f, 0.34f, 0.22f, 1.0f));
                for (float fx : {b.iw * 0.55f, b.iw * 0.72f}) {
                    g.box(solid, fx - 0.7f, b.id * 0.62f - 0.6f, fx + 0.7f, b.id * 0.62f + 0.6f, roofY, roofY + 0.45f, C(0.40f, 0.28f, 0.20f, 1.0f));
                    g.box(solid, fx - 0.65f, b.id * 0.62f - 0.55f, fx + 0.65f, b.id * 0.62f + 0.55f, roofY + 0.45f, roofY + 0.68f, C(0.34f, 0.60f, 0.32f, 1.0f));
                }
            }
        }

        // 悬挂式店招（正立面一层门侧伸出，带暖色发光边条）
        {
            const float signU = city::CORR_W * 0.5f + 3.4f;
            if (signU < b.iw - 0.8f) {
                g.box(solid, signU - 0.08f, b.id + g.halfT, signU + 0.08f, b.id + g.halfT + 1.05f, baseY + 2.75f, baseY + 2.86f, C(0.20f, 0.20f, 0.22f, 1.0f));
                g.box(solid, signU - 0.32f, b.id + g.halfT + 0.25f, signU + 0.32f, b.id + g.halfT + 1.05f, baseY + 1.85f, baseY + 2.72f, accent);
                g.box(emissive, signU - 0.33f, b.id + g.halfT + 0.28f, signU + 0.33f, b.id + g.halfT + 1.02f, baseY + 1.92f, baseY + 2.04f, C(1.0f, 0.90f, 0.62f, 1.0f));
            }
        }

        // 庭院茶室 Pavilion：大门廊立柱 + 双层大挑檐 + 檐下红灯笼
        if (st == city::FacadeStyle::Pavilion) {
            for (float u : {0.6f, b.iw * 0.5f, b.iw - 0.6f}) {
                g.box(solid, u - 0.16f, b.id + 1.45f, u + 0.16f, b.id + 1.77f, city::SIDEWALK_Y, baseY + 3.35f, C(0.46f, 0.26f, 0.17f, 1.0f));
            }
            g.box(solid, -0.8f, -0.8f, b.iw + 0.8f, b.id + 2.3f, baseY + 3.35f, baseY + 3.65f, C(0.28f, 0.22f, 0.20f, 1.0f));
            g.box(solid, -0.3f, -0.3f, b.iw + 0.3f, b.id + 1.6f, roofY + 0.7f, roofY + 0.95f, C(0.30f, 0.24f, 0.21f, 1.0f));
            for (float u : {b.iw * 0.22f, b.iw * 0.78f}) {
                g.box(emissive, u - 0.22f, b.id + 1.1f, u + 0.22f, b.id + 1.54f, baseY + 2.55f, baseY + 3.1f, C(1.0f, 0.42f, 0.24f, 1.0f));
            }
        }
    }

    void addTree(MeshBuilder& solid, const city::TreeDef& t) {
        const float y0 = city::SIDEWALK_Y;
        const glm::vec4 leaf(t.r, t.g, t.b, 1.0f);
        const glm::vec4 trunk(0.36f, 0.25f, 0.17f, 1.0f);
        if (t.kind == 1) {
            // 尖塔松：双层圆锥
            solid.addBox({t.x, y0 + 1.0f * t.scale, t.z}, {0.30f * t.scale, 2.0f * t.scale, 0.30f * t.scale}, trunk, 0, 0, 63);
            solid.addCylinder({t.x, y0 + 1.4f * t.scale, t.z}, 1.55f * t.scale, 0.18f * t.scale, 2.4f * t.scale, 7, leaf, false);
            solid.addCylinder({t.x, y0 + 2.9f * t.scale, t.z}, 1.15f * t.scale, 0.04f, 2.0f * t.scale, 7, scaleCol(leaf, 1.08f), true);
        } else if (t.kind == 2) {
            // 银杏高椭圆冠：高树干 + 上下收窄的饱满层段
            solid.addBox({t.x, y0 + 1.35f * t.scale, t.z}, {0.26f * t.scale, 2.7f * t.scale, 0.26f * t.scale}, trunk, 0, 0, 63);
            solid.addCylinder({t.x, y0 + 2.2f * t.scale, t.z}, 0.65f * t.scale, 1.45f * t.scale, 1.3f * t.scale, 8, scaleCol(leaf, 0.95f), false);
            solid.addCylinder({t.x, y0 + 3.5f * t.scale, t.z}, 1.45f * t.scale, 1.20f * t.scale, 1.4f * t.scale, 8, leaf, false);
            solid.addCylinder({t.x, y0 + 4.9f * t.scale, t.z}, 1.20f * t.scale, 0.08f, 1.35f * t.scale, 8, scaleCol(leaf, 1.06f), true);
        } else if (t.kind == 3) {
            // 樱花/花树：矮分叉干 + 大平展三层伞冠
            solid.addBox({t.x, y0 + 1.1f * t.scale, t.z}, {0.32f * t.scale, 2.2f * t.scale, 0.32f * t.scale}, trunk, 0, 0, 63);
            solid.addCylinder({t.x, y0 + 2.0f * t.scale, t.z}, 1.4f * t.scale, 2.1f * t.scale, 0.75f * t.scale, 8, scaleCol(leaf, 0.92f), false);
            solid.addCylinder({t.x, y0 + 2.75f * t.scale, t.z}, 2.1f * t.scale, 1.55f * t.scale, 0.65f * t.scale, 8, leaf, false);
            solid.addCylinder({t.x, y0 + 3.4f * t.scale, t.z}, 1.55f * t.scale, 0.3f * t.scale, 0.5f * t.scale, 8, scaleCol(leaf, 1.08f), true);
        } else {
            // 圆冠阔叶：多层次圆台近似球形树冠
            solid.addBox({t.x, y0 + 1.1f * t.scale, t.z}, {0.32f * t.scale, 2.2f * t.scale, 0.32f * t.scale}, trunk, 0, 0, 63);
            solid.addCylinder({t.x, y0 + 1.85f * t.scale, t.z}, 1.05f * t.scale, 1.75f * t.scale, 0.95f * t.scale, 8, scaleCol(leaf, 0.92f), false);
            solid.addCylinder({t.x, y0 + 2.8f * t.scale, t.z}, 1.75f * t.scale, 1.55f * t.scale, 1.0f * t.scale, 8, leaf, false);
            solid.addCylinder({t.x, y0 + 3.8f * t.scale, t.z}, 1.55f * t.scale, 0.55f * t.scale, 0.75f * t.scale, 8, scaleCol(leaf, 1.08f), true);
        }
    }

    void addClockTower(MeshBuilder& solid, MeshBuilder& emissive, const city::ClockTowerDef& ct) {
        const float x = ct.x, z = ct.z, y0 = city::SIDEWALK_Y, h = ct.height;
        const glm::vec4 stone(0.88f, 0.82f, 0.70f, 1.0f), trim(0.96f, 0.93f, 0.87f, 1.0f), roof(0.24f, 0.38f, 0.44f, 1.0f);
        solid.addBox({x, y0 + 0.45f, z}, {5.4f, 0.9f, 5.4f}, stone, 3.0f, 3.0f, 63);
        solid.addBox({x, y0 + 0.9f + (h - 5.0f) * 0.5f, z}, {4.2f, h - 5.0f - 0.9f, 4.2f}, stone, 3.0f, 3.0f, 63);
        // 竖向壁柱与腰线
        for (float dx : {-2.05f, 2.05f}) {
            for (float dz : {-2.05f, 2.05f}) {
                solid.addBox({x + dx, y0 + h * 0.5f, z + dz}, {0.45f, h - 0.5f, 0.45f}, trim, 2, 2, 63);
            }
        }
        solid.addBox({x, y0 + h - 4.4f, z}, {4.9f, 0.35f, 4.9f}, trim, 3, 3, 63);
        // 四面发光钟面 + 深色指针盒
        const float clockY = y0 + h - 2.2f;
        solid.addBox({x, clockY, z}, {4.4f, 3.6f, 4.4f}, stone, 3, 3, 63);
        for (int side = 0; side < 4; ++side) {
            const float sx = (side == 2 ? -2.24f : (side == 3 ? 2.24f : 0.0f));
            const float sz = (side == 0 ? 2.24f : (side == 1 ? -2.24f : 0.0f));
            const glm::vec3 csz = (side <= 1) ? glm::vec3(2.2f, 2.2f, 0.08f) : glm::vec3(0.08f, 2.2f, 2.2f);
            emissive.addBox({x + sx, clockY, z + sz}, csz, {1.0f, 0.93f, 0.70f, 1.0f}, 0, 0, 63);
            solid.addBox({x + sx * 1.03f, clockY + 0.2f, z + sz * 1.03f},
                         (side <= 1 ? glm::vec3(0.10f, 0.75f, 0.10f) : glm::vec3(0.10f, 0.75f, 0.10f)), C(0.20f, 0.20f, 0.24f), 0, 0, 63);
        }
        // 小拱窗带
        for (float wy = y0 + 4.0f; wy < clockY - 4.5f; wy += 4.5f) {
            solid.addBox({x, wy, z + 2.12f}, {0.85f, 1.6f, 0.08f}, C(0.20f, 0.27f, 0.34f), 0, 0, 63);
            solid.addBox({x, wy, z - 2.12f}, {0.85f, 1.6f, 0.08f}, C(0.20f, 0.27f, 0.34f), 0, 0, 63);
            solid.addBox({x + 2.12f, wy, z}, {0.08f, 1.6f, 0.85f}, C(0.20f, 0.27f, 0.34f), 0, 0, 63);
            solid.addBox({x - 2.12f, wy, z}, {0.08f, 1.6f, 0.85f}, C(0.20f, 0.27f, 0.34f), 0, 0, 63);
        }
        // 四棱尖顶（四段旋转 45° 的四棱锥用 4 边锥体）+ 顶球
        solid.addBox({x, y0 + h - 0.3f, z}, {5.0f, 0.35f, 5.0f}, trim, 3, 3, 63);
        // 用 addQuad/addTri 手工做底面 4.8m 正方形锥屋顶，避免 4 边圆柱旋转偏差
        const float half = 2.5f, baseYY = y0 + h - 0.12f, topYY = y0 + h + 5.2f;
        const glm::vec3 p0(x - half, baseYY, z - half), p1(x + half, baseYY, z - half), p2(x + half, baseYY, z + half), p3(x - half, baseYY, z + half), apex(x, topYY, z);
        solid.addTri(p0, p1, apex, faceNormal(p0, p1, apex), roof);
        solid.addTri(p1, p2, apex, faceNormal(p1, p2, apex), scaleCol(roof, 1.08f));
        solid.addTri(p2, p3, apex, faceNormal(p2, p3, apex), roof);
        solid.addTri(p3, p0, apex, faceNormal(p3, p0, apex), scaleCol(roof, 0.92f));
        solid.addBox({x, topYY + 0.2f, z}, {0.38f, 0.38f, 0.38f}, C(0.98f, 0.82f, 0.38f), 0, 0, 63);
    }

    void addFountain(MeshBuilder& solid, MeshBuilder& emissive, const city::FountainDef& f) {
        const float y0 = city::SIDEWALK_Y;
        solid.addCylinder({f.x, y0, f.z}, f.radius, f.radius, 0.55f, 16, C(0.84f, 0.80f, 0.74f), false);
        // 水池水面（自发光淡青，黄昏下很干净）
        emissive.addCylinder({f.x, y0 + 0.42f, f.z}, f.radius - 0.35f, f.radius - 0.35f, 0.06f, 16, C(0.42f, 0.78f, 0.84f), true);
        solid.addCylinder({f.x, y0 + 0.45f, f.z}, 0.85f, 0.65f, 1.35f, 12, C(0.88f, 0.85f, 0.80f), true);
        solid.addCylinder({f.x, y0 + 1.80f, f.z}, 2.25f, 2.45f, 0.35f, 14, C(0.90f, 0.87f, 0.82f), true);
        emissive.addCylinder({f.x, y0 + 2.15f, f.z}, 2.05f, 2.05f, 0.05f, 14, C(0.50f, 0.84f, 0.90f), true);
        solid.addCylinder({f.x, y0 + 2.15f, f.z}, 0.40f, 0.30f, 1.1f, 10, C(0.88f, 0.85f, 0.80f), true);
        emissive.addCylinder({f.x, y0 + 3.25f, f.z}, 0.35f, 0.06f, 1.15f, 10, C(0.82f, 0.95f, 1.0f), false);
    }

} // namespace

namespace {

// 远距粗 LOD 楼栋：结构墙 + 平屋顶量块（坡顶风格补两片简化屋面保住天际线），省略全部立面装饰
void buildOneBuildingCoarse(const city::BuildingInstance& b, MeshBuilder& solid) {
    for (const auto& cb : b.wallBoxes) addWorldBox(solid, cb.box, C(cb.r, cb.g, cb.b, cb.a));
    const float roofY = city::INTERIOR_FLOOR_Y0 + static_cast<float>(b.floors) * city::FLOOR_H;
    LocalGeo g{b};
    const glm::vec4 wallC(b.wallR, b.wallG, b.wallB, 1.0f);
    g.box(solid, -g.halfT, -g.halfT, b.iw + g.halfT, b.id + g.halfT, roofY - 0.24f, roofY + 0.5f, scaleCol(wallC, 0.86f));
    if (b.facadeStyle == city::FacadeStyle::TownhouseGable || b.facadeStyle == city::FacadeStyle::CourtyardLoft) {
        const float zMid = b.id * 0.5f, rise = 2.6f;
        const glm::vec4 roofC(0.42f, 0.30f, 0.26f, 1.0f);
        g.quadL(solid, -g.halfT, roofY + 0.5f, -g.halfT, b.iw + g.halfT, roofY + 0.5f, -g.halfT,
                b.iw + g.halfT, roofY + 0.5f + rise, zMid, -g.halfT, roofY + 0.5f + rise, zMid, roofC);
        g.quadL(solid, -g.halfT, roofY + 0.5f + rise, zMid, b.iw + g.halfT, roofY + 0.5f + rise, zMid,
                b.iw + g.halfT, roofY + 0.5f, b.id + g.halfT, -g.halfT, roofY + 0.5f, b.id + g.halfT, scaleCol(roofC, 0.92f));
    }
}

// 远距粗 LOD 树：干 + 单锥冠（5 段），近距才画多层冠
void addTreeCoarse(MeshBuilder& solid, const city::TreeDef& t) {
    const float y0 = city::SIDEWALK_Y;
    solid.addBox({t.x, y0 + 1.0f * t.scale, t.z}, {0.30f * t.scale, 2.0f * t.scale, 0.30f * t.scale}, C(0.36f, 0.25f, 0.17f), 0, 0, 63);
    const float h = (t.kind == 1) ? 3.4f : 2.6f;
    solid.addCylinder({t.x, y0 + 1.6f * t.scale, t.z}, 1.7f * t.scale, 0.15f * t.scale, h * t.scale, 5, C(t.r, t.g, t.b), true);
}

// 单个空间分桶的外观内容：楼/园林/树/街灯/阳伞/喷泉/钟楼。detailed=false 时楼与树用粗 LOD
void appendSectorMeshes(const city::TownSector& sec, bool detailed, MeshBuilder& solid, MeshBuilder& emissive, bool includeBuildings = true) {
    if (includeBuildings) for (const auto& b : sec.buildings) {
        if (detailed) buildOneBuildingExterior(b, solid, emissive);
        else buildOneBuildingCoarse(b, solid);
    }
    // 园林、花床、长椅等静态装饰盒
    for (const auto& cb : sec.decorBoxes) {
        addWorldBox(solid, cb.box, C(cb.r, cb.g, cb.b, cb.a));
    }
    for (const auto& cb : sec.glowBoxes) {
        addWorldBox(emissive, cb.box, C(cb.r, cb.g, cb.b, cb.a));
    }


    for (const auto& t : sec.trees) {
        if (detailed) addTree(solid, t);
        else addTreeCoarse(solid, t);
    }
    for (const auto& lp : sec.lamps) {
        const float y0 = city::SIDEWALK_Y;
        solid.addBox({lp.x, y0 + 2.6f * lp.scale, lp.z}, {0.16f * lp.scale, 5.2f * lp.scale, 0.16f * lp.scale}, C(0.18f, 0.19f, 0.22f, 1.0f), 0, 0, 63);
        emissive.addBox({lp.x, y0 + 5.25f * lp.scale, lp.z}, {0.56f * lp.scale, 0.22f * lp.scale, 0.36f * lp.scale}, C(1.0f, 0.86f, 0.56f, 1.0f), 0, 0, 63);
        solid.addBox({lp.x, y0 + 5.42f * lp.scale, lp.z}, {0.66f * lp.scale, 0.10f * lp.scale, 0.46f * lp.scale}, C(0.20f, 0.21f, 0.24f, 1.0f), 0, 0, 63);
    }
    for (const auto& um : sec.umbrellas) {
        const float y0 = city::SIDEWALK_Y;
        solid.addBox({um.x, y0 + 1.3f, um.z}, {0.09f, 2.6f, 0.09f}, C(0.85f, 0.82f, 0.78f), 0, 0, 63);
        solid.addCylinder({um.x, y0 + 2.35f, um.z}, um.radius, 0.10f, 0.65f, 8, C(um.r, um.g, um.b, 1.0f), true);
        solid.addBox({um.x, y0 + 0.72f, um.z}, {1.15f, 0.08f, 1.15f}, C(0.90f, 0.86f, 0.78f), 0, 0, 63);
    }


    for (const auto& f : sec.fountains) addFountain(solid, emissive, f);
    for (const auto& ct : sec.clockTowers) addClockTower(solid, emissive, ct);
}

void appendGroundMesh(MeshBuilder& solid) {
    const float townHalf = static_cast<float>(citycfg::TOWN_GRID_BLOCKS / 2) * 112.0f;
    const float outerS = townHalf * 2.0f + 272.0f;
    solid.addBox({0, -0.22f, 0}, {outerS, 0.36f, outerS}, C(0.44f, 0.52f, 0.36f, 1.0f), 8.0f, 8.0f, 16);
}

// sector=nullptr 时生成全城道路；否则按分桶边界裁切道路/人行道，小件按中心点归属，避免重叠。
void appendRoadMeshes(const city::CuratedTownPlan& plan, const city::TownSector* sector,
                      MeshBuilder& road, MeshBuilder& walk, MeshBuilder& solid, MeshBuilder& emissive) {
    const float townHalf = static_cast<float>(citycfg::TOWN_GRID_BLOCKS / 2) * 112.0f;
    if (sector == nullptr) appendGroundMesh(solid);
    auto keepPoint = [&](float x, float z) {
        if (sector == nullptr) return true;
        return (sector->sx == 0 || x > sector->minX) && (sector->sx == citycfg::TOWN_GRID_BLOCKS || x <= sector->maxX) &&
               (sector->sz == 0 || z > sector->minZ) && (sector->sz == citycfg::TOWN_GRID_BLOCKS || z <= sector->maxZ);
    };

    // 每个街区的人行道铺装平台（位于相邻两条马路之间：[k*112+9, (k+1)*112-9]）
    std::vector<std::pair<float, float>> segs;
    for (int k = citycfg::ROAD_GRID_MIN; k < citycfg::ROAD_GRID_MAX; ++k)
        segs.emplace_back(static_cast<float>(k) * 112.0f + 9.0f, static_cast<float>(k + 1) * 112.0f - 9.0f);
    const auto indexRange = [&](float minV, float maxV) {
        int lo = citycfg::ROAD_GRID_MIN, hi = citycfg::ROAD_GRID_MAX - 1;
        if (sector != nullptr) {
            lo = std::max(lo, static_cast<int>(std::floor((minV - 9.0f) / 112.0f)) - 1);
            hi = std::min(hi, static_cast<int>(std::ceil((maxV + 9.0f) / 112.0f)) + 1);
        }
        return std::pair<int, int>{lo, hi};
    };
    const auto xr = sector ? indexRange(sector->minX, sector->maxX) : std::pair<int, int>{citycfg::ROAD_GRID_MIN, citycfg::ROAD_GRID_MAX - 1};
    const auto zr = sector ? indexRange(sector->minZ, sector->maxZ) : std::pair<int, int>{citycfg::ROAD_GRID_MIN, citycfg::ROAD_GRID_MAX - 1};
    for (int ix = xr.first; ix <= xr.second; ++ix) {
        for (int iz = zr.first; iz <= zr.second; ++iz) {
            float x0 = segs[static_cast<size_t>(ix - citycfg::ROAD_GRID_MIN)].first;
            float x1 = segs[static_cast<size_t>(ix - citycfg::ROAD_GRID_MIN)].second;
            float z0 = segs[static_cast<size_t>(iz - citycfg::ROAD_GRID_MIN)].first;
            float z1 = segs[static_cast<size_t>(iz - citycfg::ROAD_GRID_MIN)].second;
            if (sector != nullptr) {
                x0 = std::max(x0, sector->minX); x1 = std::min(x1, sector->maxX);
                z0 = std::max(z0, sector->minZ); z1 = std::min(z1, sector->maxZ);
            }
            if (x1 <= x0 || z1 <= z0) continue;
            walk.addBox({(x0 + x1) * 0.5f, city::SIDEWALK_Y * 0.5f, (z0 + z1) * 0.5f},
                        {x1 - x0, city::SIDEWALK_Y, z1 - z0}, C(1, 1, 1, 1), 2.0f, 2.0f, 16 | 1 | 2 | 4 | 8);
        }
    }

    // 全部 N-S 与 E-W 沥青马路（E-W 段切开避开 N-S，无重叠无共面）
    std::vector<float> roadCenters;
    for (int k = citycfg::ROAD_GRID_MIN; k <= citycfg::ROAD_GRID_MAX; ++k)
        roadCenters.push_back(static_cast<float>(k) * 112.0f);
    const float hw = city::ROAD_HALF_WIDTH;
    for (float rc : roadCenters) {
        float x0 = rc - hw, x1 = rc + hw, z0 = -(townHalf + 9.0f), z1 = townHalf + 9.0f;
        if (sector != nullptr) {
            x0 = std::max(x0, sector->minX); x1 = std::min(x1, sector->maxX);
            z0 = std::max(z0, sector->minZ); z1 = std::min(z1, sector->maxZ);
        }
        if (x1 > x0 && z1 > z0)
            road.addBox({(x0 + x1) * 0.5f, -0.05f, (z0 + z1) * 0.5f}, {x1 - x0, 0.10f, z1 - z0}, C(1, 1, 1, 1), 8.0f, 8.0f, 16);
    }
    // E-W 沥青非重叠区间（避开所有 N-S 路宽范围）
    for (float rc : roadCenters) {
        for (int k = xr.first; k <= xr.second; ++k) {
            float x0 = segs[static_cast<size_t>(k - citycfg::ROAD_GRID_MIN)].first;
            float x1 = segs[static_cast<size_t>(k - citycfg::ROAD_GRID_MIN)].second;
            float z0 = rc - hw, z1 = rc + hw;
            if (sector != nullptr) {
                x0 = std::max(x0, sector->minX); x1 = std::min(x1, sector->maxX);
                z0 = std::max(z0, sector->minZ); z1 = std::min(z1, sector->maxZ);
            }
            if (x1 > x0 && z1 > z0)
                road.addBox({(x0 + x1) * 0.5f, -0.05f, (z0 + z1) * 0.5f}, {x1 - x0, 0.10f, z1 - z0}, C(1, 1, 1, 1), 8.0f, 8.0f, 16);
        }
    }

    // 标线：双黄线 + 白虚线 + 路口斑马线（所有路段按非路口区间精确绘制，绝不跨路口重复）
    const glm::vec4 yellow(0.95f, 0.77f, 0.20f, 1.0f), white(0.91f, 0.92f, 0.94f, 1.0f);
    auto lineBox = [&](float cx, float cz, float sx, float sz, glm::vec4 col) {
        if (keepPoint(cx, cz)) solid.addBox({cx, 0.015f, cz}, {sx, 0.026f, sz}, col, 0, 0, 16);
    };
    std::vector<std::pair<float, float>> roadSeg;
    for (int k = citycfg::ROAD_GRID_MIN; k < citycfg::ROAD_GRID_MAX; ++k)
        roadSeg.emplace_back(static_cast<float>(k) * 112.0f + 18.0f, static_cast<float>(k + 1) * 112.0f - 18.0f);
    for (float rc : roadCenters) {
        for (int si = std::min(xr.first, zr.first); si <= std::max(xr.second, zr.second); ++si) {
            const float a = roadSeg[static_cast<size_t>(si - citycfg::ROAD_GRID_MIN)].first;
            const float b = roadSeg[static_cast<size_t>(si - citycfg::ROAD_GRID_MIN)].second;
            const float len = b - a, mid = (a + b) * 0.5f;
            if (sector != nullptr) {
                const bool vertical = rc >= sector->minX - 9.0f && rc <= sector->maxX + 9.0f && mid >= sector->minZ - 20.0f && mid <= sector->maxZ + 20.0f;
                const bool horizontal = rc >= sector->minZ - 9.0f && rc <= sector->maxZ + 9.0f && mid >= sector->minX - 20.0f && mid <= sector->maxX + 20.0f;
                if (!vertical && !horizontal) continue;
            }
            for (float off : {-0.18f, 0.18f}) {
                lineBox(rc + off, mid, 0.12f, len, yellow);
                lineBox(mid, rc + off, len, 0.12f, yellow);
            }
            for (float lane : {-4.5f, 4.5f}) {
                for (float t = a + 3.0f; t + 2.6f < b; t += 8.0f) {
                    lineBox(rc + lane, t + 1.3f, 0.12f, 2.6f, white);
                    lineBox(t + 1.3f, rc + lane, 2.6f, 0.12f, white);
                }
            }
            // 每个路段两端路口外侧斑马线
            for (float crossPos : {a - 5.5f, b + 5.5f}) {
                for (float u = -7.5f; u <= 7.6f; u += 3.0f) {
                    lineBox(rc + u, crossPos, 1.4f, 2.6f, white);
                    lineBox(crossPos, rc + u, 2.6f, 1.4f, white);
                }
            }
        }
    }

    // 城外环马路外侧的双排秋色防护林带（距路中心 14~27m，位于城外不可驾驶边界之外，给固定城画出森林边界）
    {
        const glm::vec4 forestCols[6] = {
            C(0.30f, 0.50f, 0.30f), C(0.94f, 0.75f, 0.25f), C(0.86f, 0.45f, 0.27f),
            C(0.42f, 0.58f, 0.34f), C(0.78f, 0.36f, 0.24f), C(0.28f, 0.46f, 0.36f)
        };
        int idx = 0;
        for (float s = -(townHalf + 16.0f); s <= townHalf + 16.0f; s += 9.5f) {
            const float rA = townHalf + 14.5f + static_cast<float>(idx % 3) * 2.2f;
            const float rB = townHalf + 25.0f + static_cast<float>((idx + 1) % 3) * 2.4f;
            for (int side = 0; side < 4; ++side) {
                for (int ring = 0; ring < 2; ++ring) {
                    const float rr = (ring == 0) ? rA : rB;
                    float tx = 0, tz = 0;
                    if (side == 0) { tx = s; tz = -rr; }
                    else if (side == 1) { tx = s; tz = rr; }
                    else if (side == 2) { tx = -rr; tz = s; }
                    else { tx = rr; tz = s; }
                    if (!keepPoint(tx, tz)) continue;
                    const glm::vec4 lc = forestCols[(idx * 7 + ring * 3) % 6];
                    const float sc = 1.05f + 0.12f * static_cast<float>((idx + ring) % 4);
                    addTreeCoarse(solid, {tx, tz, sc, lc.r, lc.g, lc.b, ((idx + ring) % 3 == 0) ? 1 : 0});
                }
            }
            ++idx;
        }
    }
    // 广场灯串（主街两旁庭院灯之间连一道柔和暖灯串曲线）
    for (int kb = citycfg::ROAD_GRID_MIN; kb < citycfg::ROAD_GRID_MAX; ++kb) {
        const float bz = (static_cast<float>(kb) + 0.5f) * 112.0f;
        const float zLine = bz + 44.6f;
        if (sector != nullptr && (zLine < sector->minZ || zLine > sector->maxZ)) continue;
        const float xBegin = -(townHalf - 19.0f), xEnd = townHalf - 19.0f;
        int firstStep = 0;
        if (sector != nullptr) firstStep = std::max(0, static_cast<int>(std::ceil((sector->minX - xBegin) / 3.2f)));
        for (int step = firstStep; ; ++step) {
            const float x = xBegin + step * 3.2f;
            if (x >= xEnd || (sector != nullptr && x > sector->maxX)) break;
            // 只在小段街区边界间点缀，避免跨整条街形成重复蛛网：每段 24m 间隔断开
            const float local = std::fmod(x + 1000.0f, 48.0f);
            if (local > 28.0f) continue;
            const float sag = std::sin(local / 28.0f * PI) * 0.55f;
            emissive.addBox({x, 5.4f - sag, zLine}, {0.18f, 0.18f, 0.18f}, C(1.0f, 0.84f, 0.48f, 1.0f), 0, 0, 63);
        }
    }

}

} // namespace

TownStaticMeshes buildTownGroundMeshes() {
    TownStaticMeshes out{};
    MeshBuilder solid;
    appendGroundMesh(solid);
    out.solid = solid.toPackedMesh();
    return out;
}

// 全城道路接口（保留给小规模场景/测试；流式游戏只常驻地面，道路随分桶建拆）
TownStaticMeshes buildTownRoadMeshes(const city::CuratedTownPlan& plan) {
    TownStaticMeshes out{};
    MeshBuilder road, walk, solid, emissive;
    appendRoadMeshes(plan, nullptr, road, walk, solid, emissive);
    out.road = road.toPackedMesh();
    out.walk = walk.toPackedMesh();
    out.solid = solid.toPackedMesh();
    out.emissive = emissive.toPackedMesh();
    return out;
}

// 单个空间分桶的外观网格（近距精细 / 远距粗 LOD，随玩家距离建拆）
TownStaticMeshes buildSectorMeshes(const city::CuratedTownPlan& plan, const city::TownSector& sec, bool detailed) {
    TownStaticMeshes out{};
    MeshBuilder road, walk, solid, emissive;
    appendRoadMeshes(plan, &sec, road, walk, solid, emissive);
    appendSectorMeshes(sec, detailed, solid, emissive);
    out.road = road.toPackedMesh();
    out.walk = walk.toPackedMesh();
    out.solid = solid.toPackedMesh();
    out.emissive = emissive.toPackedMesh();
    return out;
}

// 全城一次性合并（保留给测试与小规模场景；流式模式请用 buildTownRoadMeshes + buildSectorMeshes）
TownStaticMeshes buildTownStaticMeshes(const city::CuratedTownPlan& plan) {
    TownStaticMeshes out{};
    MeshBuilder road, walk, solid, emissive;
    appendRoadMeshes(plan, nullptr, road, walk, solid, emissive);
    for (const auto& sec : plan.sectors) appendSectorMeshes(sec, true, solid, emissive);
    out.road = road.toPackedMesh();
    out.walk = walk.toPackedMesh();
    out.solid = solid.toPackedMesh();
    out.emissive = emissive.toPackedMesh();
    return out;
}


MeshRecipeSet buildBuildingExteriorRecipes(const city::BuildingInstance& building, bool detailed) {
    MeshRecipeSet out;
    MeshBuilder solid, emissive;
    solid.recordRecipe = &out.solid; emissive.recordRecipe = &out.emissive;
    if (detailed) buildOneBuildingExterior(building, solid, emissive);
    else buildOneBuildingCoarse(building, solid);
    return out;
}

MeshRecipeSet buildSectorEnvironmentRecipes(const city::CuratedTownPlan& plan, const city::TownSector& sec, bool detailed) {
    MeshRecipeSet out;
    MeshBuilder road, walk, solid, emissive;
    road.recordRecipe = &out.road; walk.recordRecipe = &out.walk;
    solid.recordRecipe = &out.solid; emissive.recordRecipe = &out.emissive;
    appendRoadMeshes(plan, &sec, road, walk, solid, emissive);
    appendSectorMeshes(sec, detailed, solid, emissive, false);
    return out;
}

MeshRecipeSet buildGroundRecipes() {
    MeshRecipeSet out;
    MeshBuilder solid;
    solid.recordRecipe = &out.solid;
    appendGroundMesh(solid);
    return out;
}
