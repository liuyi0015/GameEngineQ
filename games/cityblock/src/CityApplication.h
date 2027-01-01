#pragma once

#include <map>
#include <set>
#include <cstdint>
#include <memory>
#include <string>
#include <utility>
#include <vector>

#include <SDL3/SDL_events.h>
#include <SDL3/SDL_surface.h>
#include <glm/vec2.hpp>
#include <glm/vec3.hpp>

#include "core/Application.h"
#include "core/SectorStreamer.h"
#include "CityRules.h"
#include "CityWorldGen.h"
#include "TownPlan.h"
#include "CityAssetDatabase.h"
#include "Prefab.h"
#include "WalkPhysics.h"
#include "ecs/Entity.h"
#include "ecs/Scene.h"
#include "ecs/comps/RenderComponents.h"

class SdlGpuRenderSystem;
class TextLabelSystem;
class Physics3DSystem;
class Particle3DSystem;
class PrefabRuntime;
namespace devtool { class DevTool; }

// 夕坂 · 4×4 精品街区（JSON 场景 + prefab 资产 + 外观/物理流式 + 可进入楼栋）：
// - 所有本类创建的 SDL_Surface 登记在 ownedSurfaces_，由本类析构手动释放（哪个文件创建哪个文件释放）。
// - ECS 立即生效：区块卸载当场 destroyEntity（并先 removeBody 同步清理刚体），无延迟队列。
// - 成员声明顺序保证：ownedSystems_ 在前、scene_ 在后，scene_ 析构调 end() 时 System 仍存活。
class CityApplication : public Application {
public:
    CityApplication();
    ~CityApplication() override;

    void init() override;
    void fixed_update(double deltaTime) override;
    void update(double deltaTime) override;
    void draw() override;
    void handleEvent(const SDL_Event& event);

    // 帧步进由主循环控制：暂停时物理与逻辑都冻结，F12 只推进一个固定步和一个逻辑帧。
    void toggleDebugPause();
    void requestDebugStep();
    void updatePausedDiagnostics();
    [[nodiscard]] bool isDebugPaused() const { return debugPaused_; }
    [[nodiscard]] bool consumeDebugStep();

    [[nodiscard]] bool quitRequested() const { return quitFlag_; }

private:
    struct LoadedBuilding {
        city::BuildingInstance* data = nullptr; // 指向 townPlan_.sectors 内由 prefab 实例化的完整数据
        Entity interiorEntity = 0;
        bool interiorEnabled = false;
        const std::vector<city::PlacedPrefab>* prefabs = nullptr; // 非空则随室内激活生成预制体实体
    };

    struct LoadedChunk {
        city::ChunkData data;
        city::TownSector* sector = nullptr; // 指向 townPlan_.sectors（生命周期与 townPlan_ 相同）
        Entity solidEntity = 0, emissiveEntity = 0, roadEntity = 0, walkEntity = 0; // 分桶外观与道路网格
        bool meshPending = false;                  // LOD 已请求，等待后台楼栋资产后在主线程建网格
        int pendingMeshLod = 0;
        bool active = false;                     // 近距激活：物理体与道具实体已创建
        std::vector<Entity> allEntities;       // 本区块创建的全部实体（卸载时统一 destroyEntity）
        std::vector<Entity> propEntities;      // 其中动态刚体道具实体
        std::vector<float> propCooldowns;
        std::vector<LoadedBuilding> buildings;
    };

    SDL_Window* window_ = nullptr;
    std::vector<std::unique_ptr<ecs::System>> ownedSystems_;
    std::unique_ptr<ecs::Scene> scene_;

    SdlGpuRenderSystem* renderSystem_ = nullptr;
    TextLabelSystem* textSystem_ = nullptr;
    Physics3DSystem* physics_ = nullptr;
    Particle3DSystem* particleSystem_ = nullptr;

    std::vector<SDL_Surface*> ownedSurfaces_;
    Material roadMat_, walkMat_, trimMat_, unlitMat_, interiorMat_, interiorPropMat_;

    city::CarState car_;
    city::WalkerState walker_;
    city::DeliveryMission mission_;
    std::vector<city::Vec2> nearbyWaypoints_;

    bool onFoot_ = false;
    bool mouseLocked_ = false;
    bool diagAutoThrottle_ = false;
    bool debugPaused_ = false;
    bool debugStepRequested_ = false;
    bool roadDiagRequested_ = false;
    float walkYawDeg_ = 0.0f, walkPitchDeg_ = -6.0f;
    float carGroundY_ = 0.0f;

    city::CuratedTownPlan townPlan_;
    CityAssetDatabase cityAssets_;
    int buildingCount_ = 0;
    std::map<std::pair<int, int>, LoadedChunk> chunks_;
    std::vector<LoadedChunk*> loadedChunks_; // 启动挂接轻量分桶索引；楼栋完整数据、外观/物理/室内实体按距离流式建拆
    gameengine::SectorStreamer streamer_;
    std::vector<gameengine::SectorLodEvent> sectorLodEvents_;
    std::vector<gameengine::SectorActiveEvent> sectorActiveEvents_;
    bool obstaclesDirty_ = true;
    float carObstacleX_ = 0.0f, carObstacleZ_ = 0.0f;
    std::vector<city::AABB> carObstacles_;

    bool walkCacheDirty_ = true;
    float walkCacheX_ = 0.0f, walkCacheZ_ = 0.0f;
    std::vector<city::Box3> walkSupportCache_, walkBlockerCache_;
    std::vector<city::RampSurface> walkRampCache_;

    Entity carEntity_ = 0, carLightsEntity_ = 0, skyEntity_ = 0, groundEntity_ = 0;
    Entity interactionParticleEmitter_ = 0, powerStripParticleEmitter_ = 0;
    Entity camera3d_ = 0, camera2d_ = 0;
    Entity beaconPillar_ = 0, beaconMarker_ = 0, beaconRing_ = 0;
    std::vector<Entity> lightPoolEntities_;

    Entity hudPanel_ = 0, hudSpeedPanel_ = 0, hudHelpPanel_ = 0, hudToastPanel_ = 0;
    Entity titleLabel_ = 0, moneyLabel_ = 0, taskLabel_ = 0, distLabel_ = 0, locLabel_ = 0;
    Entity speedLabel_ = 0, hintLabel_ = 0, toastLabel_ = 0, helpLabel_ = 0;

    // 预制体库、运行时与交互 HUD（声明在 scene_ 之后：析构时先于 scene_ 释放，确保 destroyEntity 时 Scene 仍存活）
    city::PrefabLibrary prefabLib_;
    std::unique_ptr<PrefabRuntime> prefabRuntime_;
    std::map<uint64_t, std::vector<city::PlacedPrefab>> showcasePlacedByUid_;
    uint64_t showcaseBuildingUid_ = 0;
    std::map<std::string, std::string> showcaseRoomTitles_; // "floorIdx:roomIdx" -> 故事房名
    std::string curRoomStoryTitle_;
    std::set<std::string> visitedRooms_;
    glm::vec2 showcaseFrontDoor_{0.0f};
    glm::vec2 showcaseInward_{0.0f, -1.0f};   // 正门指向楼内走廊的水平单位向量
    glm::vec2 showcaseCenterXZ_{0.0f};      // 薄荷楼中心世界坐标（小地图标记用）
    std::vector<city::Box3> walkMergedBlockers_;

    // DevToolPlugin（F5 热重载 / F8 反馈打点）：插件 DLL 持有回调，宿主提供纯数据重载与上下文
    std::unique_ptr<devtool::DevTool> devTool_;
    city::BuildingInstance showcaseBaseBuilding_{}; // 未叠加预制体 AABB 前的干净楼栋基底（F5 重算用）
    const city::BuildingInstance* showcaseMasterData_ = nullptr; // 指向中心分桶中薄荷楼完整数据（常驻不回收）
    bool hasShowcaseBaseBuilding_ = false;
    bool reloadShowcaseFromJson(std::string& msg);
    void syncShowcaseParticleEffects();
    void setupDevToolPlugin();
    Entity interactPanel_ = 0, interactLabel_ = 0;
    Entity crosshairHorizontal_ = 0, crosshairVertical_ = 0;
    Entity notePanel_ = 0, noteTitleLabel_ = 0, noteBodyLabel_ = 0, noteHintLabel_ = 0;
    bool noteOpen_ = false;
    std::string noteOpenTitle_, noteOpenText_;
    Entity minimapFrame_ = 0, minimapBg_ = 0;
    std::vector<Entity> minimapPool_;

    // 调试面板与控制台统计：实体总数、FPS、3D/2D 绘制数、三角形估算
    Entity debugPanel_ = 0;
    std::vector<Entity> debugLabels_;
    bool debugHudVisible_ = true;
    uint64_t lastPerfTick_ = 0;
    float fpsWindowSec_ = 0.0f;
    int fpsFrames_ = 0;
    float measuredFps_ = 60.0f, measuredMs_ = 16.7f;
    float debugHudTimer_ = 0.0f, consoleStatTimer_ = 0.0f;

    // 二次元角色静态展示（OBJ+贴图由 ModelPlugin 加载，贴图归本文件 ownedSurfaces_ 手动释放）
    struct CharSpawn { glm::vec3 pos; float yawDeg; };
    std::vector<CharSpawn> charSpawns_;
    std::vector<Entity> charEntities_;
    glm::vec3 heroCharPos_{11.2f, 0.14f, 17.2f};
    float heroCamFrontAngleDeg_ = 0.0f;
    bool charInspectMode_ = false;
    float charCamAngleDeg_ = 35.0f, charCamDist_ = 2.7f;

    glm::vec3 smoothCamPos_{0.0f};
    bool camInitialized_ = false;
    float camDist_ = 11.5f;
    int cameraMode_ = 0;
    double totalTime_ = 0.0;
    float telemetryTimer_ = 0.0f;
    float toastTimer_ = 0.0f;
    std::string toastText_;
    bool helpVisible_ = false;
    bool quitFlag_ = false;
    float lightRefreshTimer_ = 0.0f;
    glm::vec2 lastWaypointRefreshPos_{0.0f};

    SDL_Surface* trackSurface(SDL_Surface* s);
    SDL_Surface* makeSolidSurface(SDL_Color c);
    SDL_Surface* createAsphaltSurface();
    SDL_Surface* createSidewalkSurface();
    SDL_Surface* createPlasterSurface();
    SDL_Surface* createSkySurface();

    Material makeFogLitMaterial(SDL_Surface* surface);
    Material makeUnlitMaterial(SDL_Surface* surface = nullptr);
    Entity addStaticMesh(Mesh mesh, const Material& mat, const glm::vec3& pos = {0.0f, 0.0f, 0.0f});
    Entity addHudRect(float leftPx, float topPx, float w, float h, SDL_Color color, int zOrder);
    Entity addHudLabel(const std::string& text, float centerPxX, float centerPxY, int fontSize, SDL_Color color, int zOrder);
    void setLabelText(Entity e, const std::string& text);
    void setLabelLeft(Entity e, const std::string& text, float leftPx, float centerYPx, int fontSize);
    void setLabelColor(Entity e, SDL_Color color);
    void setLabelVisible(Entity e, bool visible);
    void setEntityEnabled(Entity e, bool enabled);
    void setUnlitColor(Entity e, const glm::vec4& color);
    void setToast(const std::string& text, float duration = 3.2f);

    glm::vec2 hudWorldPos(float px, float py) const { return {px - 640.0f, 360.0f - py}; }
    void initBeaconAndHud();

    void loadCuratedTown();
    void attachLoadedSector(LoadedChunk& ch);
    void refreshNearbyWaypoints(glm::vec2 focus, bool force = false);
    void updateSectorStreaming(const glm::vec3& focusPos, int meshBudget);
    void setChunkActive(LoadedChunk& ch, bool active);
    float distToLoadedChunk(const LoadedChunk& ch, float px, float pz) const;
    float distToAABB(float px, float pz, const city::AABB& box) const;

    void refreshCarObstacles();
    void refreshWalkCollisionCache(bool force);
    void updateDebugStats(double deltaTime, bool forcePrint = false);
    void updateRenderDiagnostics(double deltaTime);
    void updateInteriorsAndLights(float dt, const glm::vec3& focusPos);

    void loadShowcaseCharacters();
    void teleportToHeroCharacter();
    void toggleCarFoot();
    void placeWalkerBesideCar();
    void pushWalkerOutOfCar();
    void resetCarToRoad();
    void updateCarPropsImpulse(double dt);
    void stepWalk(double dt);
    void teleportToShowcaseDoor();
    glm::vec3 walkerEyePosition() const;
    glm::vec3 walkerViewForward() const;
    void tryInteract();
    void tryToggleGrab();
    void closeNote();
    void updateInteractAndRoomStoryHud();

    void updateCamera(double dt);
    void updateSky(const glm::vec3& camPos);
    void updateBeacon();
    void updateHud();
    void updateMinimap();
    glm::vec2 activeActorXZ() const;
};
