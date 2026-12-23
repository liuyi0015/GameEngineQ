#pragma once

#include <any>
#include <stdexcept>
#include <string>
#include <typeinfo>
#include <unordered_map>

class ApplicationContext {
private:
    std::unordered_map<std::string, std::any> _storage;

public:
    // 实现在 Context.cpp，确保 exe 和引擎 DLL 使用同一个单例。
    static ApplicationContext& getInstance();

    template<typename T>
    void set(const std::string& key, const T& value) {
        _storage[key] = value;
    }

    template<typename T>
    T get(const std::string& key) {
        const auto it = _storage.find(key);
        if (it == _storage.end()) {
            throw std::runtime_error("ApplicationContext 缺少键: " + key);
        }

        const T* value = std::any_cast<T>(&it->second);
        if (value == nullptr) {
            throw std::runtime_error(
                "ApplicationContext 类型不匹配，键: " + key +
                "，期望: " + typeid(T).name() +
                "，实际: " + it->second.type().name());
        }
        return *value;
    }
};
