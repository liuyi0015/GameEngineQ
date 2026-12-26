#pragma once

#include <memory>
#include <vector>

#include <SDL3/SDL_surface.h>

#include "core/Application.h"
#include "ecs/Entity.h"
#include "ecs/Scene.h"
#include "ecs/System.h"

struct SDL_Window;

// 当前为 P1 引擎能力验收场景（原版方块贴图、文本 Label、InputState、立即创建/销毁实体的闭环演示）。
// 正式的单人/合作/对战规则与状态机后续在此基础上替换 loadSandboxBoard 的内容。
class TetrisApplication : public Application {
public:
    TetrisApplication() = default;
    ~TetrisApplication() override;

    void init() override;
    void fixed_update(double deltaTime) override;
    void update(double deltaTime) override;
    void draw() override;

private:
    Entity spawnBlockEntity(int row, int col, int colorIndex);
    void spawnTestGroup();
    void destroyLastTestGroup();

    // 成员析构逆序：ownedScenes 无；这里手动在析构函数里按安全顺序清理（先 end 场景，再毁系统，最后毁贴图 surface）。
    std::vector<std::unique_ptr<ecs::System>> ownedSystems;
    ecs::Scene scene;
    SDL_Window* window = nullptr;

    std::vector<SDL_Surface*> blockSurfaces; // 5 种原版颜色贴图（本对象拥有，应用退出统一释放）
    std::vector<Entity> markerGroup;         // 可用方向键移动的 4 格示例活动块
    std::vector<Entity> spawnedGroupsFlat;   // 空格动态 createEntity 出来的方块（FIFO 销毁）
    Entity labelEntity = 0;

    int nextSpawnRow = 0;
    bool running = false;
};
