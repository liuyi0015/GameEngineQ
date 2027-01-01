#include "TerrainMap.h"

#include <algorithm>
#include <cmath>
#include <random>
#include <stdexcept>
#include <unordered_map>

#include "../Config.h"

namespace riverworld::terrain {
namespace {

    constexpr float kPi = 3.14159265358979323846f;
    constexpr float kRad2Deg = 57.29577951308232f;

    float clampf(float v, float a, float b) { return v < a ? a : (v > b ? b : v); }
    float lerpf(float a, float b, float t) { return a + (b - a) * t; }
    float smoothstep(float e0, float e1, float x) {
        if (e1 <= e0) return x < e0 ? 0.0f : 1.0f;
        const float t = clampf((x - e0) / (e1 - e0), 0.0f, 1.0f);
        return t * t * (3.0f - 2.0f * t);
    }

    // 确定性 2D 梯度噪声：256 个单位圆随机梯度，消除网格方向条纹。
    class GradientNoise {
        int perm_[512]{};
        float gx_[256]{};
        float gy_[256]{};
    public:
        explicit GradientNoise(uint32_t seed) {
            int p[256];
            for (int i = 0; i < 256; ++i) p[i] = i;
            std::mt19937 rng(seed);
            for (int i = 255; i > 0; --i) {
                std::uniform_int_distribution<int> dist(0, i);
                const int j = dist(rng);
                std::swap(p[i], p[j]);
            }
            for (int i = 0; i < 256; ++i) perm_[i] = perm_[i + 256] = p[i];
            for (int i = 0; i < 256; ++i) {
                const float angle = static_cast<float>(rng() / static_cast<double>(rng.max())) * 2.0f * kPi;
                gx_[i] = std::cos(angle);
                gy_[i] = std::sin(angle);
            }
        }

        float sample(float x, float y) const {
            const int xi = static_cast<int>(std::floor(x));
            const int yi = static_cast<int>(std::floor(y));
            const float xf = x - static_cast<float>(xi);
            const float yf = y - static_cast<float>(yi);
            const int X = xi & 255, Y = yi & 255;
            const float u = xf * xf * xf * (xf * (xf * 6.0f - 15.0f) + 10.0f);
            const float v = yf * yf * yf * (yf * (yf * 6.0f - 15.0f) + 10.0f);

            auto dot = [&](int ix, int iy, float dx, float dy) {
                const int h = perm_[perm_[ix] + iy] & 255;
                return gx_[h] * dx + gy_[h] * dy;
            };
            const float n00 = dot(X, Y, xf, yf);
            const float n10 = dot(X + 1, Y, xf - 1.0f, yf);
            const float n01 = dot(X, Y + 1, xf, yf - 1.0f);
            const float n11 = dot(X + 1, Y + 1, xf - 1.0f, yf - 1.0f);
            return lerpf(lerpf(n00, n10, u), lerpf(n01, n11, u), v) * 1.42f;
        }

        float fbm(float x, float y, int octaves) const {
            float sum = 0.0f, amp = 0.5f, norm = 0.0f, freq = 1.0f;
            for (int i = 0; i < octaves; ++i) {
                sum += sample(x * freq, y * freq) * amp;
                norm += amp;
                amp *= 0.5f;
                freq *= 2.03f;
            }
            return norm > 0.0f ? sum / norm : 0.0f;
        }

        // Musgrave 山脊噪声：尖锐山脊线相连，输出约 [0,1]
        float ridged(float x, float y, int octaves) const {
            float sum = 0.0f, amp = 0.5f, norm = 0.0f, freq = 1.0f, weight = 1.0f;
            for (int i = 0; i < octaves; ++i) {
                float s = 1.0f - std::abs(sample(x * freq, y * freq));
                s = s * s * weight;
                weight = clampf(s * 2.1f, 0.0f, 1.0f);
                sum += s * amp;
                norm += amp;
                amp *= 0.5f;
                freq *= 2.12f;
            }
            return norm > 0.0f ? clampf(sum / norm, 0.0f, 1.0f) : 0.0f;
        }
    };

    // Catmull-Rom 样条加密折线 + 线段包围盒 KD 树（精确最近距离查询）。
    // 节点按线段空间质心中位切分并维护紧致 AABB；查询用点到 AABB 距离做分支限界，
    // 返回任意距离下数学上精确的最小距离与最近点（最近点投影与距离函数均全局连续，地形绝无近似截断台阶）。
    struct RiverPolyline {
        std::vector<Vec2f> pts;
        float baseHalfWidth = 15.0f;
        float bankWidth = 18.0f;
        float maxInfluence = 1300.0f;

        struct SegRec {
            float x0, z0, x1, z1; // 线段 AABB
            float cx, cz;         // 中点（空间切分用）
            int segIdx;
        };
        struct Node {
            float x0, z0, x1, z1;
            int left = -1, right = -1;
            int begin = 0, end = 0; // 叶子时为 segs_ 下标区间 [begin, end)
        };
        std::vector<SegRec> segs_; // 与 segment id 一一对应（下标即段号）
        std::vector<int> order_;   // 空间重排后的段号序列
        std::vector<Node> nodes_;  // 预分配不扩容（ reserve 后下标稳定）
        int root_ = -1;

        static void catmull(const Vec2f& p0, const Vec2f& p1, const Vec2f& p2, const Vec2f& p3, float t, Vec2f& out) {
            const float t2 = t * t, t3 = t2 * t;
            out.x = 0.5f * ((2.0f * p1.x) + (-p0.x + p2.x) * t +
                            (2.0f * p0.x - 5.0f * p1.x + 4.0f * p2.x - p3.x) * t2 +
                            (-p0.x + 3.0f * p1.x - 3.0f * p2.x + p3.x) * t3);
            out.z = 0.5f * ((2.0f * p1.z) + (-p0.z + p2.z) * t +
                            (2.0f * p0.z - 5.0f * p1.z + 4.0f * p2.z - p3.z) * t2 +
                            (-p0.z + 3.0f * p1.z - 3.0f * p2.z + p3.z) * t3);
        }

        static float pointBoxDist2(float x, float z, const Node& n) {
            const float dx = x < n.x0 ? (n.x0 - x) : (x > n.x1 ? (x - n.x1) : 0.0f);
            const float dz = z < n.z0 ? (n.z0 - z) : (z > n.z1 ? (z - n.z1) : 0.0f);
            return dx * dx + dz * dz;
        }

        int buildNode(int lo, int hi) {
            const int nodeIdx = static_cast<int>(nodes_.size());
            nodes_.push_back(Node{});
            Node box{1e30f, 1e30f, -1e30f, -1e30f, -1, -1, lo, hi};
            for (int i = lo; i < hi; ++i) {
                const SegRec& s = segs_[static_cast<size_t>(order_[static_cast<size_t>(i)])];
                box.x0 = std::min(box.x0, s.x0); box.z0 = std::min(box.z0, s.z0);
                box.x1 = std::max(box.x1, s.x1); box.z1 = std::max(box.z1, s.z1);
            }
            nodes_[static_cast<size_t>(nodeIdx)] = box;
            const int count = hi - lo;
            if (count <= 6) return nodeIdx; // 叶子，左右下标保持 -1

            const bool splitX = (box.x1 - box.x0) >= (box.z1 - box.z0);
            const int mid = (lo + hi) / 2;
            std::nth_element(order_.begin() + lo, order_.begin() + mid, order_.begin() + hi,
                [this, splitX](int ia, int ib) {
                    const SegRec& a = segs_[static_cast<size_t>(ia)];
                    const SegRec& b = segs_[static_cast<size_t>(ib)];
                    const float ca = splitX ? a.cx : a.cz, cb = splitX ? b.cx : b.cz;
                    return ca != cb ? ca < cb : ia < ib; // 严格弱序且确定性 tie-break
                });
            const int L = buildNode(lo, mid);
            const int R = buildNode(mid, hi);
            nodes_[static_cast<size_t>(nodeIdx)].left = L;
            nodes_[static_cast<size_t>(nodeIdx)].right = R;
            return nodeIdx;
        }

        void queryNode(int nodeIdx, float x, float z, float& bestD2, Vec2f& bestP) const {
            const Node& n = nodes_[static_cast<size_t>(nodeIdx)];
            if (pointBoxDist2(x, z, n) > bestD2) return;
            if (n.left < 0) {
                for (int i = n.begin; i < n.end; ++i) {
                    const SegRec& sr = segs_[static_cast<size_t>(order_[static_cast<size_t>(i)])];
                    // 先用段自身 AABB 剪枝
                    const float dx = x < sr.x0 ? (sr.x0 - x) : (x > sr.x1 ? (x - sr.x1) : 0.0f);
                    const float dz = z < sr.z0 ? (sr.z0 - z) : (z > sr.z1 ? (z - sr.z1) : 0.0f);
                    if (dx * dx + dz * dz > bestD2) continue;
                    const Vec2f& a = pts[static_cast<size_t>(sr.segIdx)];
                    const Vec2f& b = pts[static_cast<size_t>(sr.segIdx + 1)];
                    const float vx = b.x - a.x, vz = b.z - a.z;
                    const float len2 = vx * vx + vz * vz;
                    float u = len2 > 1e-6f ? ((x - a.x) * vx + (z - a.z) * vz) / len2 : 0.0f;
                    u = clampf(u, 0.0f, 1.0f);
                    const float px = a.x + vx * u, pz = a.z + vz * u;
                    const float ex = x - px, ez = z - pz;
                    const float d2 = ex * ex + ez * ez;
                    if (d2 < bestD2) { bestD2 = d2; bestP = {px, pz}; }
                }
                return;
            }
            const float dl = pointBoxDist2(x, z, nodes_[static_cast<size_t>(n.left)]);
            const float dr = pointBoxDist2(x, z, nodes_[static_cast<size_t>(n.right)]);
            if (dl < dr) {
                queryNode(n.left, x, z, bestD2, bestP);
                queryNode(n.right, x, z, bestD2, bestP);
            } else {
                queryNode(n.right, x, z, bestD2, bestP);
                queryNode(n.left, x, z, bestD2, bestP);
            }
        }

        void build(const std::vector<Vec2f>& ctrl, float halfW, float bank, float influence) {
            baseHalfWidth = halfW;
            bankWidth = bank;
            maxInfluence = influence;
            if (ctrl.size() < 2) throw std::runtime_error("河道控制点至少需要 2 个");
            pts.clear();
            const int segsPerSpan = 96;
            for (size_t i = 0; i + 1 < ctrl.size(); ++i) {
                const Vec2f p0 = ctrl[i == 0 ? 0 : i - 1];
                const Vec2f p1 = ctrl[i];
                const Vec2f p2 = ctrl[i + 1];
                const Vec2f p3 = ctrl[i + 2 < ctrl.size() ? i + 2 : ctrl.size() - 1];
                for (int s = 0; s < segsPerSpan; ++s) {
                    Vec2f q;
                    catmull(p0, p1, p2, p3, static_cast<float>(s) / segsPerSpan, q);
                    pts.push_back(q);
                }
            }
            pts.push_back(ctrl.back());
            segs_.clear(); nodes_.clear(); order_.clear();
            const int nSegs = static_cast<int>(pts.size()) - 1;
            segs_.reserve(static_cast<size_t>(nSegs));
            order_.reserve(static_cast<size_t>(nSegs));
            nodes_.reserve(static_cast<size_t>(nSegs) * 2);
            for (int s = 0; s < nSegs; ++s) {
                const Vec2f& a = pts[static_cast<size_t>(s)];
                const Vec2f& b = pts[static_cast<size_t>(s + 1)];
                segs_.push_back({std::min(a.x, b.x), std::min(a.z, b.z), std::max(a.x, b.x), std::max(a.z, b.z),
                                 (a.x + b.x) * 0.5f, (a.z + b.z) * 0.5f, s});
                order_.push_back(s);
            }
            root_ = buildNode(0, static_cast<int>(order_.size()));
        }

        float nearestDist(float x, float z, Vec2f* outNearest = nullptr) const {
            float bestD2 = 1e30f;
            Vec2f bestP{x, z};
            queryNode(root_, x, z, bestD2, bestP);
            if (outNearest) *outNearest = bestP;
            const float dist = std::sqrt(bestD2);
            return dist > maxInfluence ? maxInfluence : dist; // min(常量, 连续函数) 全局连续
        }

        float exactDist(float x, float z) const {
            float bestD2 = 1e30f;
            for (size_t s = 0; s + 1 < pts.size(); ++s) {
                const Vec2f& a = pts[s];
                const Vec2f& b = pts[s + 1];
                const float vx = b.x - a.x, vz = b.z - a.z;
                const float len2 = vx * vx + vz * vz;
                float u = len2 > 1e-6f ? ((x - a.x) * vx + (z - a.z) * vz) / len2 : 0.0f;
                u = clampf(u, 0.0f, 1.0f);
                const float dx = x - (a.x + vx * u), dz = z - (a.z + vz * u);
                bestD2 = std::min(bestD2, dx * dx + dz * dz);
            }
            return std::sqrt(bestD2);
        }
    };

    std::vector<Vec2f> toVecs(const float (*arr)[2], size_t n) {
        std::vector<Vec2f> out;
        out.reserve(n);
        for (size_t i = 0; i < n; ++i) out.push_back({arr[i][0], arr[i][1]});
        return out;
    }

    float halfWidthAt(const RiverPolyline& river, Vec2f nearest, const GradientNoise& noise) {
        // 河道宽度沿河有自然的宽窄变化（±18%）
        const float w = noise.fbm(nearest.x * 0.0035f + 11.7f, nearest.z * 0.0035f - 5.3f, 2);
        return river.baseHalfWidth * (1.0f + 0.36f * w);
    }

    // 河道下切剖面：水下 U 形河床（水缘恰好过 waterLevel），岸上平滑坡升到岸顶；只下切不抬升。
    float carveChannel(float h, float d, float halfW, float bankW, float waterLevel, float bedDepth) {
        if (d >= halfW + bankW) return h;
        const float w = 1.0f - smoothstep(halfW, halfW + bankW, d);
        float hc = waterLevel;
        if (d < halfW) {
            const float u = d / halfW;
            hc = waterLevel - bedDepth * std::sqrt(std::max(0.0f, 1.0f - u * u));
        } else {
            const float u = (d - halfW) / bankW;
            const float s = u * u * (3.0f - 2.0f * u);
            hc = waterLevel + 3.2f * s; // 岸顶高程 3.2m，与平原基准高程一致
        }
        return lerpf(h, std::min(h, hc), w);
    }

} // namespace

TerrainParams TerrainParams::makeDefault() {
    TerrainParams p;
    p.worldSize = rivercfg::TERRAIN_WORLD_SIZE;
    p.cellSize = rivercfg::TERRAIN_CELL_SIZE;
    p.waterLevel = rivercfg::TERRAIN_WATER_LEVEL;
    p.mainRiverHalfWidth = rivercfg::TERRAIN_MAIN_RIVER_HALF_WIDTH;
    p.mainBankWidth = rivercfg::TERRAIN_MAIN_BANK_WIDTH;
    p.riverBedDepth = rivercfg::TERRAIN_RIVER_BED_DEPTH;
    p.valleyPlainHalfWidth = rivercfg::TERRAIN_VALLEY_PLAIN_HALF_WIDTH;
    p.mountainBandWidth = rivercfg::TERRAIN_MOUNTAIN_BAND_WIDTH;
    p.mountainMaxHeight = rivercfg::TERRAIN_MOUNTAIN_MAX_HEIGHT;
    p.mainRiverControlPoints = toVecs(rivercfg::TERRAIN_MAIN_RIVER_POINTS, rivercfg::TERRAIN_MAIN_RIVER_POINT_COUNT);
    p.tributaryControlPoints = toVecs(rivercfg::TERRAIN_TRIB_RIVER_POINTS, rivercfg::TERRAIN_TRIB_RIVER_POINT_COUNT);
    return p;
}

TerrainMap generateTerrain(const TerrainParams& params) {
    if (params.worldSize <= 0.0f || params.cellSize <= 0.0f) {
        throw std::runtime_error("自然地形画布尺寸与采样格距必须为正数");
    }
    TerrainMap map;
    map.params = params;
    const float halfWorld = params.worldSize * 0.5f;
    map.cols = static_cast<int>(std::round(params.worldSize / params.cellSize)) + 1;
    map.rows = map.cols;
    map.originX = -halfWorld;
    map.originZ = -halfWorld;

    const size_t count = static_cast<size_t>(map.cols) * static_cast<size_t>(map.rows);
    map.heights.assign(count, 0.0f);
    map.slopeDeg.assign(count, 0.0f);
    map.classes.assign(count, LandClass::SteepRock);
    map.buildability.assign(count, 0.0f);
    map.mainRiverDistances.assign(count, 0.0f);
    map.tributaryRiverDistances.assign(count, 0.0f);

    GradientNoise noise(params.seed);
    GradientNoise detailNoise(params.seed ^ 0x9E3779B9u);

    RiverPolyline mainRiver, tribRiver;
    mainRiver.build(params.mainRiverControlPoints, params.mainRiverHalfWidth, params.mainBankWidth,
                    params.valleyPlainHalfWidth + params.mountainBandWidth + 160.0f);
    const float tribPlainHalfWidth = params.valleyPlainHalfWidth * 0.42f;
    tribRiver.build(params.tributaryControlPoints, params.mainRiverHalfWidth * 0.52f, params.mainBankWidth * 0.7f,
                    tribPlainHalfWidth + 560.0f + 80.0f);

    // 1. 基础河谷盆地 + 山体高度场，再下切河道
    for (int iz = 0; iz < map.rows; ++iz) {
        const float z = map.originZ + static_cast<float>(iz) * params.cellSize;
        for (int ix = 0; ix < map.cols; ++ix) {
            const float x = map.originX + static_cast<float>(ix) * params.cellSize;

            Vec2f nearestMain{x, z}, nearestTrib{x, z};
            const float dMain = mainRiver.nearestDist(x, z, &nearestMain);
            const float dTrib = tribRiver.nearestDist(x, z, &nearestTrib);

            // 平原宽度起伏只采样连续世界坐标，不能用最近点坐标 nearestMain（跨河湾对称线会跳变造成细线台阶）
            const float plainVar = 1.0f + 0.24f * noise.fbm(x * 0.00095f + 13.1f, z * 0.00095f - 7.7f, 2);
            const float plainW = params.valleyPlainHalfWidth * plainVar;
            const float mainValleyFactor = smoothstep(plainW, plainW + params.mountainBandWidth, dMain);
            const float tribValleyFactor = smoothstep(tribPlainHalfWidth, tribPlainHalfWidth + 560.0f, dTrib);

            // 主干流盆地完全展开，支流侧谷只展开到六成（两岸多缓坡丘陵）
            const float valleyOpen = std::max(1.0f - mainValleyFactor, (1.0f - tribValleyFactor) * 0.6f);

            const float plainH = params.waterLevel + 3.2f +
                noise.fbm(x * 0.0032f, z * 0.0032f, 3) * 1.25f; // 冲积平原微起伏，平均高出水面 3.2m

            const float ridge = noise.ridged(x * 0.00072f, z * 0.00072f, 5);
            const float detail = detailNoise.fbm(x * 0.0023f, z * 0.0023f, 4);
            const float outerRim = smoothstep(halfWorld * 0.62f, halfWorld * 1.0f, std::hypot(x, z)) * 48.0f;
            const float mountainH = params.waterLevel + 14.0f + ridge * params.mountainMaxHeight +
                detail * 18.0f + outerRim;

            float h = lerpf(mountainH, plainH, valleyOpen);
            const float halfMainW = halfWidthAt(mainRiver, nearestMain, noise);
            h = carveChannel(h, dMain, halfMainW, params.mainBankWidth, params.waterLevel, params.riverBedDepth);
            const float halfTribW = halfWidthAt(tribRiver, nearestTrib, noise);
            h = carveChannel(h, dTrib, halfTribW, params.mainBankWidth * 0.7f, params.waterLevel, params.riverBedDepth * 0.8f);

            const size_t idx = static_cast<size_t>(iz * map.cols + ix);
            map.heights[idx] = h;
            map.mainRiverDistances[idx] = dMain;
            map.tributaryRiverDistances[idx] = dTrib;
        }
    }

    // 2. 中心差分坡度 + 用地分级 + 连续宜建分
    const float invTwoCell = 1.0f / (2.0f * params.cellSize);
    for (int iz = 0; iz < map.rows; ++iz) {
        for (int ix = 0; ix < map.cols; ++ix) {
            const size_t idx = static_cast<size_t>(iz * map.cols + ix);
            const int xm = std::max(0, ix - 1), xp = std::min(map.cols - 1, ix + 1);
            const int zm = std::max(0, iz - 1), zp = std::min(map.rows - 1, iz + 1);
            const float dhdx = (map.heights[static_cast<size_t>(iz * map.cols + xp)] -
                                map.heights[static_cast<size_t>(iz * map.cols + xm)]) * invTwoCell;
            const float dhdz = (map.heights[static_cast<size_t>(zp * map.cols + ix)] -
                                map.heights[static_cast<size_t>(zm * map.cols + ix)]) * invTwoCell;
            const float slope = std::atan(std::hypot(dhdx, dhdz)) * kRad2Deg;
            map.slopeDeg[idx] = slope;

            const float h = map.heights[idx];
            const float aboveWater = h - params.waterLevel;
            const float dMain = map.mainRiverDistances[idx]; // 复用首趟结果，避免同一采样点第二次遍历河道 KD 树

            LandClass cls;
            if (aboveWater < 0.12f) cls = LandClass::Water;
            else if (aboveWater < 1.6f) cls = LandClass::Riparian;
            else if (slope < 4.5f && aboveWater <= 28.0f) cls = LandClass::FlatBuildable;
            else if (slope < 11.0f && aboveWater <= 52.0f) cls = LandClass::GentleSlope;
            else if (slope < 20.0f && aboveWater <= 85.0f) cls = LandClass::ModerateSlope;
            else cls = LandClass::SteepRock;
            map.classes[idx] = cls;

            float score = 0.0f;
            switch (cls) {
                case LandClass::FlatBuildable: score = 0.86f + 0.14f * (1.0f - slope / 4.5f); break;
                case LandClass::GentleSlope: score = 0.34f + 0.46f * (1.0f - (slope - 4.5f) / 6.5f); break;
                case LandClass::ModerateSlope: score = 0.05f + 0.22f * (1.0f - (slope - 11.0f) / 9.0f); break;
                default: score = 0.0f; break;
            }
            if (score > 0.0f) {
                // 河岸可达性加权：离干流越近略有加分（城市因水而兴），但离河岸至少留出缓冲
                const float riverBonus = 0.10f * (1.0f - clampf((dMain - 45.0f) / 350.0f, 0.0f, 1.0f));
                score = clampf(score + riverBonus, 0.0f, 1.0f);
            }
            map.buildability[idx] = score;
        }
    }

    // 3. 积分图（summed-area table）搜推荐主城选址：在 1.2km×1.2km 窗口内找平均宜建分最高处
    const size_t S = static_cast<size_t>(map.cols + 1);
    std::vector<double> sat(S * S, 0.0);
    for (int iz = 0; iz < map.rows; ++iz) {
        double rowSum = 0.0;
        for (int ix = 0; ix < map.cols; ++ix) {
            rowSum += map.buildability[static_cast<size_t>(iz * map.cols + ix)];
            sat[static_cast<size_t>((iz + 1) * (map.cols + 1) + (ix + 1))] = sat[static_cast<size_t>(iz * (map.cols + 1) + (ix + 1))] + rowSum;
        }
    }
    const int winCells = static_cast<int>(std::round(1200.0f / params.cellSize)); // 窗口 1200m 见方
    const int halfWin = winCells / 2;
    int bestIx = map.cols / 2, bestIz = map.rows / 2;
    double bestSum = -1.0;
    const int step = std::max(1, static_cast<int>(std::round(64.0f / params.cellSize)));
    const int margin = static_cast<int>(std::round(1100.0f / params.cellSize)); // 候选中心别贴画布边缘
    const int loX = std::max(halfWin, map.cols / 2 - margin);
    const int hiX = std::min(map.cols - 1 - halfWin, map.cols / 2 + margin);
    const int loZ = std::max(halfWin, map.rows / 2 - margin);
    const int hiZ = std::min(map.rows - 1 - halfWin, map.rows / 2 + margin);
    const int cw = map.cols + 1;
    for (int cz = loZ; cz <= hiZ; cz += step) {
        for (int cx = loX; cx <= hiX; cx += step) {
            const int x0 = cx - halfWin, z0 = cz - halfWin;
            const int x1 = std::min(map.cols, x0 + winCells), z1 = std::min(map.rows, z0 + winCells);
            const double sum = sat[static_cast<size_t>(z1 * cw + x1)] - sat[static_cast<size_t>(z0 * cw + x1)] -
                               sat[static_cast<size_t>(z1 * cw + x0)] + sat[static_cast<size_t>(z0 * cw + x0)];
            const double area = static_cast<double>(x1 - x0) * static_cast<double>(z1 - z0);
            const double mean = area > 0.0 ? sum / area : 0.0;
            if (mean > bestSum) { bestSum = mean; bestIx = (x0 + x1) / 2; bestIz = (z0 + z1) / 2; }
        }
    }
    map.recommendedSite.centerX = map.originX + static_cast<float>(bestIx) * params.cellSize;
    map.recommendedSite.centerZ = map.originZ + static_cast<float>(bestIz) * params.cellSize;
    map.recommendedSite.halfSize = static_cast<float>(winCells) * params.cellSize * 0.5f;
    map.recommendedSite.meanBuildability = static_cast<float>(std::max(0.0, bestSum));

    return map;
}

float TerrainMap::heightAt(float x, float z) const {
    if (cols <= 0 || rows <= 0) return 0.0f;
    const float gx = clampf((x - originX) / params.cellSize, 0.0f, static_cast<float>(cols - 1));
    const float gz = clampf((z - originZ) / params.cellSize, 0.0f, static_cast<float>(rows - 1));
    const int x0 = static_cast<int>(std::floor(gx)), z0 = static_cast<int>(std::floor(gz));
    const int x1 = std::min(cols - 1, x0 + 1), z1 = std::min(rows - 1, z0 + 1);
    const float fx = gx - static_cast<float>(x0), fz = gz - static_cast<float>(z0);
    const float h00 = heights[static_cast<size_t>(z0 * cols + x0)];
    const float h10 = heights[static_cast<size_t>(z0 * cols + x1)];
    const float h01 = heights[static_cast<size_t>(z1 * cols + x0)];
    const float h11 = heights[static_cast<size_t>(z1 * cols + x1)];
    return (h00 + (h10 - h00) * fx) * (1.0f - fz) + (h01 + (h11 - h01) * fx) * fz;
}

float TerrainMap::slopeDegAt(float x, float z) const {
    const int ix = std::clamp(static_cast<int>(std::round((x - originX) / params.cellSize)), 0, cols - 1);
    const int iz = std::clamp(static_cast<int>(std::round((z - originZ) / params.cellSize)), 0, rows - 1);
    return slopeDeg[static_cast<size_t>(iz * cols + ix)];
}

LandClass TerrainMap::classAt(float x, float z) const {
    const int ix = std::clamp(static_cast<int>(std::round((x - originX) / params.cellSize)), 0, cols - 1);
    const int iz = std::clamp(static_cast<int>(std::round((z - originZ) / params.cellSize)), 0, rows - 1);
    return classes[static_cast<size_t>(iz * cols + ix)];
}

float TerrainMap::buildabilityAt(float x, float z) const {
    const int ix = std::clamp(static_cast<int>(std::round((x - originX) / params.cellSize)), 0, cols - 1);
    const int iz = std::clamp(static_cast<int>(std::round((z - originZ) / params.cellSize)), 0, rows - 1);
    return buildability[static_cast<size_t>(iz * cols + ix)];
}

float TerrainMap::minMaxHeightInRect(float minX, float minZ, float maxX, float maxZ, float& outMin, float& outMax) const {
    outMin = 1e30f; outMax = -1e30f;
    const int ix0 = std::clamp(static_cast<int>(std::floor((minX - originX) / params.cellSize)), 0, cols - 1);
    const int ix1 = std::clamp(static_cast<int>(std::ceil((maxX - originX) / params.cellSize)), 0, cols - 1);
    const int iz0 = std::clamp(static_cast<int>(std::floor((minZ - originZ) / params.cellSize)), 0, rows - 1);
    const int iz1 = std::clamp(static_cast<int>(std::ceil((maxZ - originZ) / params.cellSize)), 0, rows - 1);
    for (int iz = iz0; iz <= iz1; ++iz) {
        for (int ix = ix0; ix <= ix1; ++ix) {
            const float h = heights[static_cast<size_t>(iz * cols + ix)];
            outMin = std::min(outMin, h);
            outMax = std::max(outMax, h);
        }
    }
    if (outMin > outMax) { outMin = outMax = heightAt((minX + maxX) * 0.5f, (minZ + maxZ) * 0.5f); }
    return outMax - outMin;
}

float TerrainMap::riverDistanceAt(float x, float z) const {
    RiverPolyline built;
    built.build(params.mainRiverControlPoints, params.mainRiverHalfWidth, params.mainBankWidth, 100.0f);
    return built.exactDist(x, z);
}

float TerrainMap::riverDistanceFastAt(float x, float z) const {
    if (cols <= 0 || rows <= 0 || mainRiverDistances.empty() || tributaryRiverDistances.empty()) return 1e30f;
    const int ix = std::clamp(static_cast<int>(std::round((x - originX) / params.cellSize)), 0, cols - 1);
    const int iz = std::clamp(static_cast<int>(std::round((z - originZ) / params.cellSize)), 0, rows - 1);
    const size_t idx = static_cast<size_t>(iz * cols + ix);
    return std::min(mainRiverDistances[idx], tributaryRiverDistances[idx]);
}

} // namespace riverworld::terrain
