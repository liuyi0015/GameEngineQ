#include "SceneManager.h"

#include <algorithm>
#include <iostream>

bool ecs::SceneManager::registerScene(const std::string& name, Scene* scene) {
    if (name.empty() || scene == nullptr) {
        return false;
    }
    if (scenes.find(name) != scenes.end()) {
        std::cerr << "[SceneManager] 场景名重复，忽略注册: " << name << std::endl;
        return false;
    }
    scenes.emplace(name, scene);
    return true;
}

bool ecs::SceneManager::unregisterScene(const std::string& name) {
    const auto it = scenes.find(name);
    if (it == scenes.end()) {
        return false;
    }
    if (it->second == m_current) {
        m_current->end();
        m_current = nullptr;
        m_currentName.clear();
    }
    scenes.erase(it);
    return true;
}

bool ecs::SceneManager::switchTo(const std::string& name) {
    const auto it = scenes.find(name);
    if (it == scenes.end() || it->second == nullptr) {
        std::cerr << "[SceneManager] 目标场景不存在或未注册: " << name << std::endl;
        return false;
    }
    Scene* nextScene = it->second;
    if (nextScene == m_current) {
        return true; // 已在当前场景，不重复 end/start
    }

    const std::string prevName = m_currentName;
    if (m_current != nullptr) {
        m_current->end(); // 此时共享 System 的 scene 指针仍指向旧场景，end 可安全清理旧场景上下文
    }
    m_current = nextScene;
    m_currentName = name;
    m_current->start(); // start 内会把共享 System 的 scene 重指到新场景并调用 System::start

    std::cout << "[SceneManager] 切换场景: '" << prevName << "' -> '" << m_currentName << "'" << std::endl;
    return true;
}

bool ecs::SceneManager::hasScene(const std::string& name) const {
    return scenes.find(name) != scenes.end();
}

std::vector<std::string> ecs::SceneManager::sceneNames() const {
    std::vector<std::string> names;
    names.reserve(scenes.size());
    for (const auto& [name, scene] : scenes) {
        (void)scene;
        names.push_back(name);
    }
    std::sort(names.begin(), names.end());
    return names;
}

void ecs::SceneManager::fixed_update(const double deltaTime) {
    if (m_current != nullptr) {
        m_current->fixed_update(deltaTime);
    }
}

void ecs::SceneManager::update(const double deltaTime) {
    if (m_current != nullptr) {
        m_current->update(deltaTime);
    }
}

void ecs::SceneManager::draw() {
    if (m_current != nullptr) {
        m_current->draw();
    }
}
