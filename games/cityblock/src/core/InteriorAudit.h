#pragma once

#include <string>
#include <vector>

namespace city {

struct BuildingInstance;

// 室内/楼梯搭建期静态问题（纯标准库，不依赖引擎）：生成楼栋时自动执行，非空即视为搭建错误。
struct BuildingAuditIssue {
    std::string kind;    // 错误类别标识（visual_without_collider / clearance_blocked / stair_headroom）
    std::string message; // 中文可读定位信息（含楼层、局部范围与障碍盒尺寸）
};

// 搭建期几何校验：
// 1) 可见实心盒归属：interiorBoxes 中除显式声明的 nonSolidDecorBoxes 外，必须登记在 blockers 或 supportBoxes 中（防“画出来是墙却能穿”）；
// 2) 净空保护区：走廊主通道、每个内门/楼梯门缓冲盒在步行高度带内不得与 blockers 相交（防家具/踏步/门楣挡路）；
// 3) 楼梯净高：沿双跑楼梯与北平台中心线逐点采样，站立面以上 1.90m 内不得有悬空横梁/台阶裙/上层盒下沿压头。
std::vector<BuildingAuditIssue> auditBuildingStructure(const BuildingInstance& b);

// 供生成入口调用：若有结构问题，抛 std::runtime_error（消息含全部问题摘要）。不用宏静默吞掉错误。
void assertBuildingStructureValid(const BuildingInstance& b);

} // namespace city
