#ifndef GAMEENGINEQ_TWEEN_COMPONENTS_H
#define GAMEENGINEQ_TWEEN_COMPONENTS_H

#include <vector>

#include "Easing.h"

// 纯数据补间（Tween）组件：不存任何 std::function 闭包，整体可值拷贝、可放入快照/回滚或 JSON 序列化。
// 与 AnimationFlag（关键帧时间轨道 + 回调 setter）互补：简单属性补间直接挂 TweenComp 即可。

enum class TweenProperty {
    PosX, PosY, PosZ,           // Transform2D 用 PosX/PosY；Transform3D 用 PosX/Y/Z
    RotationX, RotationY, RotationZ, // Transform2D 用 RotationZ（2D 旋转角）；Transform3D 用 X/Y/Z
    ScaleX, ScaleY, ScaleZ,     // 同理按 2D/3D Transform 取对应轴
    ColorAlpha2D                // 写入实体 Drawable2DFlag.material.passRecipeMap["frag_params"] 的第 4 项（RGBA 的 A）
};

enum class TweenEasing {
    Linear,
    EaseInQuad,
    EaseOutQuad,
    EaseOutCubic,
    EaseInOutQuad,
    EaseOutBounce,
    EaseOutElastic
};

inline float evalTweenEasing(TweenEasing easing, float t) {
    switch (easing) {
        case TweenEasing::Linear: return anim::linear(t);
        case TweenEasing::EaseInQuad: return anim::easeInQuad(t);
        case TweenEasing::EaseOutQuad: return anim::easeOutQuad(t);
        case TweenEasing::EaseOutCubic: return anim::easeOutCubic(t);
        case TweenEasing::EaseInOutQuad: return anim::easeInOutQuad(t);
        case TweenEasing::EaseOutBounce: return anim::easeOutBounce(t);
        case TweenEasing::EaseOutElastic: return anim::easeOutElastic(t);
    }
    return anim::linear(t);
}

struct TweenTrack {
    TweenProperty property = TweenProperty::PosX;
    TweenEasing easing = TweenEasing::EaseOutQuad;
    float from = 0.0f;
    float to = 1.0f;
    float duration = 0.3f;   // 秒；<= 0 视为立即完成
    float elapsed = 0.0f;    // 已播放时间（由 TweenSystem 推进）
    bool loop = false;       // true 时按周期循环（elapsed 取模回绕）
    bool finished = false;   // 非循环轨道播放完毕后置 true，之后不再强行写值（允许外部后续修改属性）
};

struct TweenComp {
    std::vector<TweenTrack> tracks;
    bool playing = true;     // false 时暂停推进（保留当前属性值）

    bool allFinished() const {
        for (const auto& tr : tracks) {
            if (!tr.finished) return false;
        }
        return true;
    }
};

#endif // GAMEENGINEQ_TWEEN_COMPONENTS_H
