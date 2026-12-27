#ifndef GAMEENGINEQ_TWEEN_SYSTEM_H
#define GAMEENGINEQ_TWEEN_SYSTEM_H

#include "ecs/System.h"
#include "TweenComponents.h"

// 纯数据补间系统：推进实体上的 TweenComp，直接改写 Transform2DComp / Transform3DComp / 2D 材质 alpha。
// 顺序由场景 ExecutionOrders.update_order 显式指定（数值小先跑）。
// 实体未挂 Enabled 组件时默认启用（与 Render2DPass 一致），Enabled{false} 时暂停推进。
class TweenSystem final : public ecs::System {
public:
    void update(double deltaTime) override;
};

#endif // GAMEENGINEQ_TWEEN_SYSTEM_H
