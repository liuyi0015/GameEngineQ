#pragma once

#include <array>
#include <string>
#include <vector>

namespace tetris {

    // 键位配置读写与冲突检查（纯 C++，不依赖 SDL，对应修后版 util.py 的配置部分）。
    inline constexpr int BINDING_COUNT = 15;

    const std::array<std::string, BINDING_COUNT>& bindingLabels();       // Skill_Key, Left_Key, ...
    const std::array<std::string, BINDING_COUNT>& defaultBindingNames(); // space, left, ... / space, a, ... / enter, ...
    const std::string& defaultDataText();

    // 读取配置中的 15 个键位名（UTF-8 带/不带 BOM、LF/CRLF、末行无换行均兼容；缺失项回退默认名并转小写）。
    std::array<std::string, BINDING_COUNT> loadBindingNames(const std::string& path);

    // 原子写回：替换原文件中对应键行（保留 Block_height 等非键位行与原顺序），缺行补末尾；15 项不符抛异常。
    void saveBindingNames(const std::array<std::string, BINDING_COUNT>& names, const std::string& path);

    // 返回与 changedIndex 冲突的键位下标，无冲突返回 -1。检查分组：0..4（单人键组）与 5..14（合作双人合并键组）。
    int findBindingConflict(const std::array<std::string, BINDING_COUNT>& names, int changedIndex);

    // 界面显示名（如 space->空格, enter->Enter, left->←, 单字符大写等，对应 display_key_name）。
    std::string displayKeyName(const std::string& name);

} // namespace tetris
