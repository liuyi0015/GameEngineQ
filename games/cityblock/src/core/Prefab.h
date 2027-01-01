#pragma once

#include <map>
#include <optional>
#include <string>
#include <vector>

#include "CityWorldGen.h"
#include "WalkPhysics.h"
#include "core/Json.h"

namespace city {

// 预制体中的一个零件（纯数据，不含 ECS/闭包）。
// 局部坐标约定：预制体原点 (0,0,0) 位于家具落地底面中心，+Y 向上，局部 +Z 为家具正面朝向。
// 交互旋转角与 yaw 均遵循右手系绕 +Y 旋转：世界偏移 (x,z) -> (x*cos+z*sin, -x*sin+z*cos)。
struct PrefabPart {
    std::string id;             // 非空 -> 实例化为独立命名子实体（可被交互效果驱动）；空 -> 合并进根静态网格
    bool shapeCylinder = false; // false=长方体；true=圆柱（size.x 为直径，segments 分段）
    int segments = 12;
    Vec3f center;               // 零件中心在预制体局部坐标的位置（y 为离地中心高度）
    Vec3f size;                 // 尺寸 (x宽, y高, z深)；圆柱时 x=z=直径
    float yawDeg = 0.0f;        // 零件自身绕 Y 旋转（度）
    Vec3f pivot{0, 0, 0};       // 活动基准点（预制体局部坐标，门铰链/抽屉基准），缺省取 center
    bool hasPivot = false;
    float r = 1.0f, g = 1.0f, b = 1.0f, a = 1.0f;
    bool solid = true;          // 静态实心碰撞（同时进 blockers/supportBoxes）；门叶等动态件设 false 配合 collides 动态碰撞
    bool physicsSolid = true;   // solid 零件是否也进入箱内道具使用的刚体碰撞；容器内部填充块可单独关闭
    bool unlit = false;         // true 使用自发光材质（屏幕、灯泡、霓虹）
    int faceMask = 63;

    [[nodiscard]] Vec3f effectivePivot() const { return hasPivot ? pivot : center; }
};

struct PrefabLightDef {
    std::string id;
    Vec3f offset;               // 相对预制体原点的灯光位置偏移
    float r = 1.0f, g = 0.86f, b = 0.66f;
    float intensity = 0.9f;
    float range = 7.5f;
    bool onByDefault = true;
};

// C++ 代码执行的交互效果描述（JSON 只声明参数，行为实现在 PrefabRuntime 中）
struct InteractEffect {
    std::string type;           // rotate | move | light | color | note | sound | music | spin
    std::string target;         // 目标命名零件 id 或灯光 id
    float angleOn = 0.0f, angleOff = 0.0f;          // rotate：state=1/0 时的目标局部旋转角（度）
    Vec3f toOn{0, 0, 0}, toOff{0, 0, 0};            // move：相对 effectivePivot 的偏移目标
    float intensityOn = -1.0f, intensityOff = 0.0f; // light：开启/关闭强度（intensityOn<0 表示沿用灯默认强度）
    float colorOn[4]{1, 1, 1, 1}, colorOff[4]{0.22f, 0.22f, 0.24f, 1};
    bool collides = false;      // rotate 专用：把该活动零件当前姿态的世界 AABB 计入步行碰撞（门叶所见即碰撞）
    std::string text, title, sound, soundOff, music;
};

struct InteractSpec {
    std::string prompt;         // 按 E 前的提示（不含“[E] ”前缀，UI 自动加）
    std::string promptOff;      // state==1 时的提示；为空沿用 prompt
    float radius = 2.4f;
    int initialState = 0;
    std::string noteTitle, noteText;
    std::vector<InteractEffect> effects;

    [[nodiscard]] bool togglesState() const {
        if (!promptOff.empty()) return true;
        for (const auto& e : effects) {
            if (e.type == "rotate" || e.type == "move" || e.type == "light" || e.type == "color" || e.type == "music" || e.type == "spin") {
                return true;
            }
        }
        return false;
    }
};

struct PhysicalContainerColliderDef {
    Vec3f center;               // 相对 movingPart pivot 的局部中心
    Vec3f size;                 // 每块板的长方体尺寸
};

struct PhysicalContentDef {
    Vec3f localPosition;        // dynamic：初始世界位置由 movingPart 当前姿态变换；attached：作为其子实体局部位置
    Vec3f size;
    bool shapeCylinder = false; // 视觉圆柱；第一版碰撞采用同尺寸盒体
    int segments = 16;
    bool attached = false;      // true 固定跟随；false 独立动态刚体，受重力、碰撞与摩擦
    float mass = 0.15f;
    float friction = 0.55f;
    float restitution = 0.05f;
    float r = 0.8f, g = 0.8f, b = 0.8f, a = 1.0f;
};

struct PhysicalContainerDef {
    std::string movingPart;              // 兼容旧资产：movingParts 为空时的唯一活动零件
    std::vector<std::string> movingParts; // 同一规格可复制到多层抽屉；内容物按下标展开并分别记忆
    std::vector<PhysicalContainerColliderDef> colliders;
    std::vector<PhysicalContentDef> contents;
};

struct PrefabDef {
    std::string name;
    std::vector<PrefabPart> parts;
    std::vector<PrefabLightDef> lights;
    std::optional<PhysicalContainerDef> physicalContainer;
    bool hasInteract = false;
    InteractSpec interact;          // 旧格式：整件家具一个交互
    std::vector<InteractSpec> interactions; // 新格式：同一 prefab 的多个独立交互，各自维护开关状态

    const PrefabPart* findPart(const std::string& id) const {
        for (const auto& p : parts) if (!p.id.empty() && p.id == id) return &p;
        return nullptr;
    }
};

class PrefabLibrary {
public:
    std::map<std::string, PrefabDef> defs;

    // 从目录下全部 *.json 读取预制体（按文件名排序保证确定性；同名重复定义直接抛错）。
    // 文件格式：{"prefabs": {"名字": {...}}} 或直接顶层对象映射。
    void loadFromDirectory(const std::string& dir);
    void loadFromJsonText(const std::string& text, const std::string& sourceLabel);

    const PrefabDef& get(const std::string& name) const;
};

struct PrefabPlacement {
    std::string prefab;
    std::string instanceId;     // 缺省自动分配
    int floor = 1;              // 1 起始楼层
    int room = -1;              // roomsLocal 索引；-1 表示走廊/公共区或不限定房间
    std::string posMode = "room"; // "room"=相对房间中心偏移；"local"=建筑规范局部坐标 (lx, dy, lz)
    Vec3f pos{0, 0, 0};         // [dx, dy, dz]；dy 为离地基准高度偏移
    float yawDeg = 0.0f;        // 在规范局部坐标系下绕 Y 旋转（0 局部 +Z 朝南，90 局部 +X 朝东，180 -Z 朝北，270 -X 朝西）
    int initialState = -1;      // -1 用预制体 interact.initialState
    bool hasAngleOn = false;    // 覆盖 rotate 效果的 angleOn（同种门叶按门位指定开向）
    float angleOnOverride = 0.0f;
    bool hasTint = false;
    float tintR = 1.0f, tintG = 1.0f, tintB = 1.0f; // 实例染色乘子（复用同一预制体呈现不同木色/布色）
    std::string prompt, promptOff, noteTitle, noteText; // 实例级文案覆盖（同一个纸条预制体讲不同故事）
};

struct PrefabScene {
    std::string name;
    float matchCx = 0.0f, matchCz = 0.0f; // 目标楼中心世界坐标（用于匹配 generateCuratedTown 中的楼）
    std::vector<PrefabPlacement> placements;
    std::map<std::string, std::string> roomTitles; // 键 "m:roomIdx"（m 为 0 起始楼层，roomIdx 为 roomsLocal 下标）-> 房间故事名

    static PrefabScene parseText(const std::string& text, const PrefabLibrary& lib);
    static PrefabScene loadFromFile(const std::string& path, const PrefabLibrary& lib);
};

// 已烘焙到某栋楼上的预制体实例（纯数据、无 ECS）：运行时 PrefabRuntime 据此生成实体与交互状态
struct PlacedInteraction {
    InteractSpec spec;
    int state = 0;
    std::string focusPart;          // 该交互对应的命名零件，用于按视线区分同一家具的多个抽屉/门
    float worldFocusX = 0.0f, worldFocusY = 0.0f, worldFocusZ = 0.0f;
};

struct PlacedPrefab {
    std::string prefabName;
    std::string instanceId;
    const PrefabDef* def = nullptr; // 指向 PrefabLibrary 内定义（调用方保证库生命周期覆盖实例）
    int floor = 1;
    int roomIndex = -1;
    float localOriginX = 0.0f, localOriginZ = 0.0f; // 建筑规范局部坐标下的原点
    float baseY = 0.0f;                             // 世界原点高度（该层楼板顶 + pos.y）
    float worldOriginX = 0.0f, worldOriginZ = 0.0f; // 世界原点 XZ（快速距离筛选）
    float worldFocusX = 0.0f, worldFocusY = 0.0f, worldFocusZ = 0.0f; // 交互锚点（零件包围盒中心的世界坐标：门取门扇中心而非铰链）
    float worldYawDeg = 0.0f;                       // 根实体在 ECS 中的 rotation.y（= placement.yawDeg - b.rot*90）
    float tintR = 1.0f, tintG = 1.0f, tintB = 1.0f;
    InteractSpec interact;
    int state = 0;                                  // 初始交互状态（0 关/合，1 开/亮）
    std::vector<PlacedInteraction> interactions;     // 非空时使用多交互路径，interact/state 不再驱动运行时
    std::vector<Box3> solidBoxes;                   // 该实例静态实心零件的世界 AABB（已同步写入 b.blockers/supportBoxes）
    std::vector<Box3> physicsSolidBoxes;            // 箱内小道具使用的静态刚体盒；可通过 physicsSolid=false 留出真实空腔
};

// 把场景 JSON 中属于该楼的预制体实例解析为 PlacedPrefab：
//  - 把 solid 零件的世界 AABB 追加进 b.blockers、b.supportBoxes，并把外观盒记录到 b.furnitureBoxes（供测试穿模检查，不重复绘制）
//  - 校验每件家具落在所属房间墙内、不与其他实例大件穿模，最后执行 assertBuildingStructureValid（含门洞净空、门口通路、楼梯净高）
//  - 任何不满足直接抛中文 std::runtime_error，不静默跳过
std::vector<PlacedPrefab> applyPrefabSceneToBuilding(BuildingInstance& b,
                                                     const PrefabLibrary& lib,
                                                     const PrefabScene& scene);

// 子实体局部 AABB 在纯 Y 旋转层级的世界 AABB（childWorldX/Y/Z 为子实体原点世界坐标，worldYawDeg 为其世界 Y 旋转角）
Box3 computeChildLocalBoxWorldAABB(const Box3& localBox, float childWorldX, float childWorldY, float childWorldZ, float childWorldYawDeg);

// 工具：平面旋转 (x,z) 按右手系绕 +Y 旋转 yawDeg（度）
void rotateXZ(float x, float z, float yawDeg, float& outX, float& outZ);


} // namespace city
