#pragma once

#include <map>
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
#include "CityRules.h"
#include "CityWorldGen.h"
#include "TownPlan.h"
#include "WalkPhysics.h"
#include "ecs/Entity.h"
#include "ecs/Scene.h"
#include "ecs/comps/RenderComponents.h"

class SdlGpuRenderSystem;
class TextLabelSystem;
class Physics3DSystem;

// 夕坂 · 手工固定大城区（约 470m×470m 边界 + 每栋楼可进入多房间/可爬楼梯 + 下车第一人称步行 + 实时调试面板）：
// - 所有本类创建的 SDL_Surface 登记在 ownedSurfaces_，由本类析构手动释放（哪个文件创建哪个文件释放）。
// - ECS 立即生效：区块卸载当场 destroyEntity（并先 removeBody 同步清理刚体），无延迟队列。
// - 成员声明顺序保证：ownedSystems_ 在前、scene_ 在后，scene_ 析构调 end() 时 System 仍存活。
class CityApplication : public Application {
public:
    CityApplication() = default;
    ~CityApplication() override;

    void init() override;
    void fixed_update(double deltaTime) override;
    void update(double deltaTime) override;
    void draw() override;
    void handleEvent(const SDL_Event& event);

    [[nodiscard]] bool quitRequested() const { return quitFlag_; }

private:
    struct LoadedBuilding {
        city::BuildingInstance data;
        Entity interiorEntity = 0;
        bool interiorEnabled = false;
    };

    struct LoadedChunk {
        city::ChunkData data;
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

    std::vector<SDL_Surface*> ownedSurfaces_;
    Material roadMat_, walkMat_, trimMat_, unlitMat_, interiorMat_;

    city::CarState car_;
    city::WalkerState walker_;
    city::DeliveryMission mission_;
    std::vector<city::Vec2> nearbyWaypoints_;

    bool onFoot_ = false;
    bool mouseLocked_ = false;
    float walkYawDeg_ = 0.0f, walkPitchDeg_ = -6.0f;
    float carGroundY_ = 0.0f;

    city::CuratedTownPlan townPlan_;
    int buildingCount_ = 0;
    std::map<std::pair<int, int>, LoadedChunk> chunks_;
    bool obstaclesDirty_ = true;
    std::vector<city::AABB> carObstacles_;

    bool walkCacheDirty_ = true;
    float walkCacheX_ = 0.0f, walkCacheZ_ = 0.0f;
    std::vector<city::Box3> walkSupportCache_, walkBlockerCache_;
    std::vector<city::RampSurface> walkRampCache_;

    Entity carEntity_ = 0, carLightsEntity_ = 0, skyEntity_ = 0;
    Entity camera3d_ = 0, camera2d_ = 0;
    Entity beaconPillar_ = 0, beaconMarker_ = 0, beaconRing_ = 0;
    std::vector<Entity> lightPoolEntities_;

    Entity hudPanel_ = 0, hudSpeedPanel_ = 0, hudHelpPanel_ = 0, hudToastPanel_ = 0;
    Entity titleLabel_ = 0, moneyLabel_ = 0, taskLabel_ = 0, distLabel_ = 0, locLabel_ = 0;
    Entity speedLabel_ = 0, hintLabel_ = 0, toastLabel_ = 0, helpLabel_ = 0;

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
    Entity addStaticMesh(const Mesh& mesh, const Material& mat, const glm::vec3& pos = {0.0f, 0.0f, 0.0f});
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
    float distToLoadedChunk(const LoadedChunk& ch, float px, float pz) const;
    float distToAABB(float px, float pz, const city::AABB& box) const;

    void refreshCarObstacles();
    void refreshWalkCollisionCache(bool force);
    void updateDebugStats(double deltaTime, bool forcePrint = false);
    void updateInteriorsAndLights(float dt, const glm::vec3& focusPos);

    void loadShowcaseCharacters();
    void teleportToHeroCharacter();
    void toggleCarFoot();
    void placeWalkerBesideCar();
    void pushWalkerOutOfCar();
    void resetCarToRoad();
    void updateCarPropsImpulse(double dt);
    void stepWalk(double dt);

    void updateCamera(double dt);
    void updateSky(const glm::vec3& camPos);
    void updateBeacon();
    void updateHud();
    void updateMinimap();
    glm::vec2 activeActorXZ() const;
};
