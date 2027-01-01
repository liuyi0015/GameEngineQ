#pragma once

#include <cstdint>
#include <vector>

namespace riverworld::terrain {

    // 用地适宜性分级（用于城市规划选址，也直接决定俯视测绘图色带）。
    enum class LandClass : int {
        Water = 0,          // 水面（河面/水下河床）
        Riparian = 1,       // 滨水缓冲带（堤岸/滨江公园，不直接盖普通楼）
        FlatBuildable = 2,  // 宜建平地（坡度 < 4.5°，CBD/普通街区首选）
        GentleSlope = 3,    // 缓坡（4.5°~11°，学校操场/公园/阶梯住宅）
        ModerateSlope = 4,  // 中坡（11°~20°，适合山体公园/少量台地建筑）
        SteepRock = 5,      // 陡坡或高山裸岩（>= 20° 或高海拔，留给山林与岩石）
    };

    struct Vec2f {
        float x = 0.0f, z = 0.0f;
    };

    // 自然环境纯数据参数：默认值统一在 src/Config.h（rivercfg）提供，调用方也可单参覆盖。
    struct TerrainParams {
        uint32_t seed = 20261227u;
        float worldSize = 6144.0f;      // 正方形画布边长（米），中心在原点 (0,0)
        float cellSize = 4.0f;          // 高度场采样格距（米）
        float waterLevel = 0.0f;        // 全球统一水面高度（米），河流在此高度流动
        float mainRiverHalfWidth = 15.0f; // 主干流半宽（全宽 30m）
        float mainBankWidth = 18.0f;     // 干流驳岸缓坡水平宽度
        float riverBedDepth = 3.2f;      // 河床中心低于水面的深度
        float valleyPlainHalfWidth = 310.0f; // 河谷冲积平原单侧半宽（米），外圈接山体
        float mountainBandWidth = 950.0f;    // 从平原边缘抬升成山脉的过渡带宽度
        float mountainMaxHeight = 165.0f;    // 山脊噪声主峰高度基准（米）
        std::vector<Vec2f> mainRiverControlPoints; // 主干流样条控制点（世界米坐标，北->南）
        std::vector<Vec2f> tributaryControlPoints; // 支流控制点（东侧山麓汇入干流，形成河口节点）

        static TerrainParams makeDefault();
    };

    // 生成后的自然底图（纯数据，不依赖 ECS / SDL / GPU；同种子结果完全可复现）。
    struct TerrainMap {
        TerrainParams params;
        int cols = 0;                  // 每行采样点数（含两端边界）
        int rows = 0;
        float originX = 0.0f;          // (0,0) 网格点对应的世界坐标（左上角，-worldSize/2）
        float originZ = 0.0f;
        std::vector<float> heights;    // cols*rows，世界高程（米）
        std::vector<float> slopeDeg;   // 中心差分坡度（角度）
        std::vector<LandClass> classes;
        std::vector<float> buildability; // [0,1] 连续宜建评分（供地块自动选址）
        // 与高度场同网格的河道距离缓存，生成地形时顺手写入；植被等批量采样避免反复建 KD 树。
        std::vector<float> mainRiverDistances;
        std::vector<float> tributaryRiverDistances;

        // 推荐主城选址：在平坦可建区域积分图上搜出的最大高均分正方形范围。
        struct CitySite {
            float centerX = 0.0f, centerZ = 0.0f;
            float halfSize = 600.0f; // 默认边长 1200m（以实际生成窗口为准）
            float meanBuildability = 0.0f;
        } recommendedSite;

        float heightAt(float x, float z) const;     // 双线性插值；超出画布自动钳制到边缘
        float slopeDegAt(float x, float z) const;
        LandClass classAt(float x, float z) const;
        float buildabilityAt(float x, float z) const;
        // 地面标高接口预留：未来城市建筑地基 = 地块内 heightAt 最大/均值 + 台基高度
        float minMaxHeightInRect(float minX, float minZ, float maxX, float maxZ, float& outMin, float& outMax) const;

        float riverDistanceAt(float x, float z) const;     // 到主干流中心线精确距离（低频查询用）
        float riverDistanceFastAt(float x, float z) const; // 主/支流最近距离缓存采样（植被等批量布置用）
    };

    // 生成自然底图：噪声高度场 -> 河谷盆地约束 -> 主干流/支流河道下切 -> 坡度与用地分级 -> 推荐城市选址。
    TerrainMap generateTerrain(const TerrainParams& params);

} // namespace riverworld::terrain
