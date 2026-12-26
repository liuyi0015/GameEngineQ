//
// SceneManager：显式的场景注册与切换管理。
// 生命周期约定（与引擎 ECS 顺序一致，不做隐藏魔法）：
// 1) SceneManager 非拥有管理 Scene*（场景内存由调用方/ Application 的 ownedScenes 等容器持有）；
// 2) switchTo 切换顺序固定为：旧场景 end() → 新场景 start()；
//    新场景 start() 内部会重排 order、把共享 System 的 scene 指针重指到新场景，再调用各 System::start()；
// 3) 析构只清理自身注册表，不调用也不 delete 任何 Scene（避免成员析构顺序导致悬空访问）。
//

#ifndef GAMEENGINEQ_SCENEMANAGER_H
#define GAMEENGINEQ_SCENEMANAGER_H

#include <string>
#include <unordered_map>
#include <vector>

#include "Scene.h"

namespace ecs {
    class SceneManager {
    public:
        SceneManager() = default;
        ~SceneManager() = default;
        SceneManager(const SceneManager&) = delete;
        SceneManager& operator=(const SceneManager&) = delete;

        // 注册命名场景（非拥有）；name 为空、scene 为 nullptr 或重名时返回 false。
        bool registerScene(const std::string& name, Scene* scene);

        // 注销场景；若注销的是当前活跃场景，会先 end 再清空当前场景指针。不存在返回 false。
        bool unregisterScene(const std::string& name);

        // 切换到指定名称场景。不存在返回 false 且保持当前场景不变；切到当前场景幂等返回 true。
        bool switchTo(const std::string& name);

        [[nodiscard]] Scene* current() const { return m_current; }
        [[nodiscard]] const std::string& currentName() const { return m_currentName; }
        [[nodiscard]] bool hasScene(const std::string& name) const;
        [[nodiscard]] std::vector<std::string> sceneNames() const;

        // 仅驱动当前活跃场景；未设置当前场景时为空操作。
        void fixed_update(double deltaTime);
        void update(double deltaTime);
        void draw();

    private:
        std::unordered_map<std::string, Scene*> scenes;
        Scene* m_current = nullptr;
        std::string m_currentName;
    };
}

#endif //GAMEENGINEQ_SCENEMANAGER_H
