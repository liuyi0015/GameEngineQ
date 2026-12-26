#include "KeyBindings.h"

#include <algorithm>
#include <cctype>
#include <filesystem>
#include <fstream>
#include <map>
#include <set>
#include <stdexcept>

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif

namespace tetris {
    namespace {
        std::string trim(const std::string& s) {
            size_t b = 0, e = s.size();
            while (b < e && (s[b] == ' ' || s[b] == '\t' || s[b] == '\r')) ++b;
            while (e > b && (s[e - 1] == ' ' || s[e - 1] == '\t' || s[e - 1] == '\r')) --e;
            return s.substr(b, e - b);
        }

        std::string lowerAscii(std::string s) {
            for (char& c : s) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
            return s;
        }

        // Python str.splitlines() 语义：末尾换行不产生额外空元素；兼容 \r\n / \r / \n。
        std::vector<std::string> splitLines(const std::string& raw) {
            std::string text = raw;
            if (text.size() >= 3 && static_cast<unsigned char>(text[0]) == 0xEF &&
                static_cast<unsigned char>(text[1]) == 0xBB && static_cast<unsigned char>(text[2]) == 0xBF) {
                text.erase(0, 3); // utf-8-sig BOM
            }
            std::vector<std::string> lines;
            std::string cur;
            for (size_t i = 0; i < text.size(); ++i) {
                const char ch = text[i];
                if (ch == '\r') {
                    if (i + 1 < text.size() && text[i + 1] == '\n') ++i;
                    lines.push_back(cur);
                    cur.clear();
                } else if (ch == '\n') {
                    lines.push_back(cur);
                    cur.clear();
                } else {
                    cur.push_back(ch);
                }
            }
            if (!cur.empty()) lines.push_back(cur);
            return lines;
        }

        std::vector<std::string> readLines(const std::string& path) {
            std::ifstream in(std::filesystem::path(path), std::ios::binary);
            if (!in.is_open()) return splitLines(defaultDataText());
            std::string raw((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
            return splitLines(raw);
        }

        bool splitEntry(const std::string& line, std::string& key, std::string& value) {
            const size_t pos = line.find(':');
            if (pos == std::string::npos) return false;
            key = trim(line.substr(0, pos));
            value = trim(line.substr(pos + 1));
            return true;
        }

        void atomicWriteText(const std::string& path, const std::string& content) {
            namespace fs = std::filesystem;
            const fs::path target(path);
            const fs::path tmp = target.parent_path() / (target.filename().string() + ".tmp");
            if (!target.parent_path().empty()) {
                std::error_code ec;
                fs::create_directories(target.parent_path(), ec);
            }
            {
                std::ofstream out(tmp, std::ios::binary | std::ios::trunc);
                if (!out.is_open()) throw std::runtime_error("无法写入临时键位文件: " + tmp.string());
                out << content;
                out.flush();
                if (!out) throw std::runtime_error("写入键位临时文件失败: " + tmp.string());
            }
#ifdef _WIN32
            if (MoveFileExW(tmp.c_str(), target.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH) == 0) {
                std::error_code ec;
                fs::remove(target, ec);
                fs::rename(tmp, target);
            }
#else
            std::filesystem::rename(tmp, target);
#endif
        }
    }

    const std::array<std::string, BINDING_COUNT>& bindingLabels() {
        static const std::array<std::string, BINDING_COUNT> labels = {
            "Skill_Key", "Left_Key", "Right_Key", "Up_Key", "Down_Key",
            "Skill_Key1", "Left_Key1", "Right_Key1", "Up_Key1", "Down_Key1",
            "Skill_Key2", "Left_Key2", "Right_Key2", "Up_Key2", "Down_Key2",
        };
        return labels;
    }

    const std::array<std::string, BINDING_COUNT>& defaultBindingNames() {
        static const std::array<std::string, BINDING_COUNT> defaults = {
            "space", "left", "right", "up", "down",
            "space", "a", "d", "w", "s",
            "enter", "left", "right", "up", "down",
        };
        return defaults;
    }

    const std::string& defaultDataText() {
        static const std::string text =
            "Skill_Key:space\nLeft_Key:left\nRight_Key:right\nUp_Key:up\nDown_Key:down\n"
            "Skill_Key1:space\nLeft_Key1:a\nRight_Key1:d\nUp_Key1:w\nDown_Key1:s\n"
            "Skill_Key2:enter\nLeft_Key2:left\nRight_Key2:right\nUp_Key2:up\nDown_Key2:down\n"
            "\nBlock_height:32\nBlock_width:32\nrownum:17\ncolnum:20\n";
        return text;
    }

    std::array<std::string, BINDING_COUNT> loadBindingNames(const std::string& path) {
        std::map<std::string, std::string> found;
        for (const auto& line : readLines(path)) {
            std::string key, value;
            if (splitEntry(line, key, value)) {
                for (const auto& label : bindingLabels()) {
                    if (key == label && !found.count(label)) found[label] = value;
                }
            }
        }
        std::array<std::string, BINDING_COUNT> out{};
        for (size_t i = 0; i < BINDING_COUNT; ++i) {
            const auto it = found.find(bindingLabels()[i]);
            std::string name = (it == found.end()) ? std::string{} : lowerAscii(trim(it->second));
            out[i] = name.empty() ? defaultBindingNames()[i] : name;
        }
        return out;
    }

    void saveBindingNames(const std::array<std::string, BINDING_COUNT>& names, const std::string& path) {
        const auto& labels = bindingLabels();
        std::map<std::string, std::string> replacements;
        for (size_t i = 0; i < BINDING_COUNT; ++i) replacements[labels[i]] = labels[i] + ":" + names[i];

        std::set<std::string> replaced;
        std::vector<std::string> output;
        for (const auto& line : readLines(path)) {
            std::string key, value;
            const bool hasEntry = splitEntry(line, key, value);
            if (hasEntry && replacements.count(key) && !replaced.count(key)) {
                output.push_back(replacements[key]);
                replaced.insert(key);
            } else {
                output.push_back(line);
            }
        }
        for (const auto& label : labels) {
            if (!replaced.count(label)) output.push_back(replacements[label]);
        }

        std::string content;
        for (const auto& line : output) content += line + "\n";
        atomicWriteText(path, content);
    }

    int findBindingConflict(const std::array<std::string, BINDING_COUNT>& names, int changedIndex) {
        std::pair<int, int> range{-1, -1};
        if (changedIndex >= 0 && changedIndex < 5) range = {0, 5};
        else if (changedIndex >= 5 && changedIndex < 15) range = {5, 15};
        else return -1;

        const std::string& target = names[changedIndex];
        for (int idx = range.first; idx < range.second; ++idx) {
            if (idx != changedIndex && names[idx] == target) return idx;
        }
        return -1;
    }

    std::string displayKeyName(const std::string& name) {
        static const std::map<std::string, std::string> labels = {
            {"space", "空格"}, {"enter", "Enter"}, {"escape", "Esc"}, {"esc", "Esc"},
            {"left", "<-"}, {"right", "->"}, {"up", "^"}, {"down", "v"},
            {"left ctrl", "LCtrl"}, {"right ctrl", "RCtrl"},
            {"left shift", "LShift"}, {"right shift", "RShift"},
            {"left alt", "LAlt"}, {"right alt", "RAlt"},
        };
        // 注：方向键显示使用 ASCII 箭头（<- -> ^ v）替代 Unicode 箭头，规避部分 TTF 字体缺字形显示方框的问题。
        const auto it = labels.find(name);
        if (it != labels.end()) return it->second;
        if (name.size() == 1) return std::string(1, static_cast<char>(std::toupper(static_cast<unsigned char>(name[0]))));
        return name;
    }

} // namespace tetris
