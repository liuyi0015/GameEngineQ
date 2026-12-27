#ifndef GAMEENGINEQ_CONFIG_H
#define GAMEENGINEQ_CONFIG_H

#include <cstddef>

// 引擎级可调上限与默认参数集中在这里，禁止把数量限制散写成源码/着色器里的魔法数字。
// 修改本文件后重新构建即可：
// - C++ 常量直接生效（kMaxSceneLights 还会触发 CMake 传给 glslangValidator 重编全部 .spv）；
// - 游戏自己的关卡/手感/角色参数请放各游戏 src/Config.h（如 games/tetris/src/Config.h），不要塞进引擎配置。
namespace engine::config {

    // ==================== 渲染与光照 ====================

    // 单帧提交给片元着色器的最大光源数（含平行光/点光/聚光，1 盏平行光也占 1 个槽位）。
    // 显存/常量开销：每盏 64B，64 盏仅占 SceneLightsUniform 4160B（Vulkan 最低保证 uniform 容量 16KB）。
    // 运行开销：着色器循环遇 count（实际打包灯数）即 break，场景只开 N 盏就只算 N 次，不按上限空转。
    // 注意：这不是“3A 场景里能放多少盏灯”的上限——世界里的灯可以放成千上万盏，超出上限时
    // collectSceneLightsForCamera 会保留全部平行光，并把最近的局部光优先塞进这些槽位。
    inline constexpr size_t kMaxSceneLights = 64;

    // 2D 精灵既没有自定义网格、也没有有效贴图 Surface 时的兜底四边形边长（像素，正方形）。
    // 正常有贴图的精灵用贴图宽高、有自定义网格的按网格范围，不读这个值。
    inline constexpr float kFallbackSpriteSize = 32.0f;

    // ==================== 音频 ====================

    // 音效池轨道数（独立于 1 条 BGM 轨和 1 条旧接口兼容轨之外）。
    // 同时发声数超池容量时按轮转顺序抢占最早的一条轨道；调大只增加初始化创建的 MIX_Track 句柄数。
    inline constexpr size_t kSfxPoolSize = 16;

    // ==================== 文本默认参数 ====================
    // 仅作为新建 TextLabelComp 时的默认值；单个标签组件上显式写了 fontSize / fontPath 时以组件为准。
    inline constexpr int kDefaultFontSize = 24;
    inline constexpr const char* kDefaultFontPath = "assets/font/1.ttf";

    // ==================== JSON 解析安全上限 ====================
    // gamejson 允许的最大嵌套深度（防恶意/损坏的深层嵌套 JSON 把调用栈撑爆）；预制体/场景 JSON 一般 < 32 层。
    inline constexpr int kJsonMaxDepth = 256;

} // namespace engine::config

#endif //GAMEENGINEQ_CONFIG_H
