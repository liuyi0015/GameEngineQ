//
// Created by XL0002 on 2026/7/17.
//

#include "DemogameApplication.h"

#include <stdexcept>

#include "simple-systems/GameComponents.h"
#include "ecs/BaseComponents.h"
#include "simple-systems/ChangeTransformSystem.h"
#include "AnimationSystem.h"
#include "FrameTimeline.h"
#include "ecs/systems/soft-render-blueprint/RenderComponents.h"
#include "SDL3_ttf/SDL_ttf.h"
#include "SDL3_image/SDL_image.h"
#include "simple-systems/PrintSystem.h"
#include "core/ResourceManager.hpp"
#include "ecs/systems/soft-render-blueprint/SoftRenderSystem.h"
#include "graphics/Shape2DBuilder.h"
#include "ecs/util/TransformSceneUtil.h"
#include "graphics/Shape3DBuilder.h"
#include "3d-systems/ChangeTransform3DSystem.h"
#include "core/AudioPlayer.h"
#include "ecs/systems/render-chain/SdlGpuRenderSystem.h"
#include "3d-systems/CameraControlSystem.h"
#include "ecs/comps/RenderComponents.h"
#include "ecs/systems/render-chain/Render3DPass.h"
#include "ecs/systems/render-chain/Upload3DPass.h"
#include "core/Context.hpp"
#include "ModelLoader.h"
#include "PhysicsSandboxScene.h"
#include "RayTraceGalleryScene.h"
#include "Physics3DSystem.h"
#include "ecs/comps/LightComponents.h"
#include <cmath>
#include <cstdint>
#include <glm/common.hpp>
#include <glm/geometric.hpp>
#include "input/InputState.h"
#include <SDL3/SDL_scancode.h>
// ecs::Scene *DemogameApplication::loadScene1() {
//
//     auto* scene=new ecs::Scene("scene1");
//     {
//         for (int i=0;i<10;i++) {
//             Entity move_entity=ecs::createEntity(scene);
//             ecs::setComponent<ecs::Enabled>(scene, move_entity, ecs::Enabled{true});
//             ecs::setComponent<ecs::Name>(scene, move_entity, ecs::Name{"entity0"});
//             ecs::setComponent<TransformComp>(scene, move_entity, TransformComp{Position{50.0f+i*10, 50.0f}, Rotation{}, Scale{}});
//             Mesh::Shape2D rect=Mesh::createRect({0,0},{10,10});
//             ecs::setComponent<Drawable2DFlag>(scene, move_entity, Drawable2DFlag{1,""});
//             ecs::setComponent<MoveFlag>(scene, move_entity,{400.0f, 400.0f,50,50, 200.0f});
//         }
//         auto* changeTransformSystem=new ChangeTransformSystem(scene);
//         ecs::addSystem(scene,changeTransformSystem,{});
//     }
//     {
//         Entity circle1=Prefabs::physicsCircle(scene);
//         Entity circle2=Prefabs::physicsCircle(scene);
//         ecs::setComponent<TransformComp>(scene,circle2,{160,300});
//         ecs::setComponent<JumpFlag>(scene,circle2,{});
//         Prefabs::staticGround(scene);
//
//         // auto* physics2dSystem=new Physics2DSystem(scene);
//         // SystemId physics_system_id=ecs::addSystem(scene,physics2dSystem,{1});
//         // auto* jumpSystem=new JumpSystem(scene,physics_system_id);
//         // ecs::addSystem(scene,jumpSystem,{2});
//     }
class Scene1:public ecs::Scene{
private:
    void loadContent() {
        {
        //image
            Entity img1_entity=ecs::createEntity(this);
            ecs::setComponent<ecs::Name>(this,img1_entity, ecs::Name{"img1"});
            ecs::setComponent<ecs::Enabled>(this,img1_entity, ecs::Enabled{true});
            ecs::setComponent<Transform2DComp>(this,img1_entity, Transform2DComp{{{300,0}}});
            Shape2D rect=Shape2DBuilder::createRect({0,0},{988,852});
            Mesh mesh;
            VertexAttrib2D vs[4];

            vs[0].pos={rect.points[0].x,rect.points[0].y};
            vs[0].color={1,1,1,1};
            //注意是先横坐标x后纵坐标y
            vs[0].uv={0,0};//左上
            mesh.vertices.push_back(vs[0]);

            vs[1].pos={rect.points[1].x,rect.points[1].y};
            vs[1].color={1,1,1,1};
            vs[1].uv={1,0};//右上
            mesh.vertices.push_back(vs[1]);

            vs[2].pos={rect.points[2].x,rect.points[2].y};
            vs[2].color={1,1,1,1};
            vs[2].uv={1,1};//右下
            mesh.vertices.push_back(vs[2]);

            vs[3].pos={rect.points[3].x,rect.points[3].y};
            vs[3].color={1,1,1,1};
            vs[3].uv={0,1};//左下
            mesh.vertices.push_back(vs[3]);
            mesh.indices=rect.indices;
            auto* img1_surface=ResourceManager::getInstance().getCache<SDL_Surface*>().get("img1-tex");
            //todo 目前pipeline写死在render2dProcess，这里配置无效
            SoftRecipe recipe={"img1-pipeline",{255,255,255,255},img1_surface};
            Material material;
            material.passRecipeMap["2dprocess"] = recipe;
            ecs::setComponent<Drawable2DFlag>(this,img1_entity,Drawable2DFlag{0,material,mesh});

            // ecs::setComponent<RotationFlag>(this,img1_entity,{-40.0f});
            AnimationFlag animFlag;
            AnimationClip animClip;
            animClip.duration=0; // 0 表示自动采用 FrameTimeline 从 GIF 帧 delay 累计的真实总时长
            animClip.loop=true;
            // 安全目标解析器：每次写帧前现查组件与 recipe，避免长期缓存组件内部地址在 setComponent 后悬空。
            auto surfaceTargetResolver = [this, img1_entity]() -> SDL_Surface** {
                auto* drawable = ecs::getComponentPtr<Drawable2DFlag>(this, img1_entity);
                if (drawable == nullptr) return nullptr;
                const auto it = drawable->material.passRecipeMap.find("2dprocess");
                if (it == drawable->material.passRecipeMap.end()) return nullptr;
                auto* recipe = std::any_cast<SoftRecipe>(&it->second);
                return recipe != nullptr ? &recipe->surface : nullptr;
            };
            auto frame_timeline = std::make_shared<FrameTimeline>("anim1", surfaceTargetResolver);
            animClip.timelines.push_back(frame_timeline);
            animFlag.anims.push_back(animClip);
            ecs::setComponent<AnimationFlag>(this,img1_entity,animFlag);
        }
        {
            //render
            //摄像机的视口大小与transform(scale)无关，只看CameraComp？
            Entity camera1=ecs::createEntity(this);
            ecs::setComponent<ecs::Enabled>(this,camera1, ecs::Enabled{true});
            ecs::setComponent<Transform2DComp>(this,camera1,Transform2DComp{});
            ecs::setComponent<Camera2DComp>(this,camera1,{1200,1080});

        }
    }
    void loadResources() {
        //加载资源
        //文字显示
        TTF_Font* font1=TTF_OpenFont("assets/font/1.ttf", 24);
        if (font1==nullptr) {
            throw std::runtime_error(std::string("字体加载失败 assets/font/1.ttf")+SDL_GetError());
        }
        SDL_Surface* textSurface=TTF_RenderText_Blended_Wrapped(font1,"hello,ttf!hello,ttf!hello,ttf!hello,ttf!hello,ttf!hello,ttf!hello,ttf!hello,ttf!hello,ttf!",90,{255,255,255},80);
        if (textSurface==nullptr) {
            throw std::runtime_error(std::string("文字渲染失败：")+SDL_GetError());
        }

        auto* img1=IMG_Load("assets/texture/1.png");
        if (img1==nullptr) {
            throw std::runtime_error(std::string("图片加载失败 assets/texture/1.png：")+SDL_GetError());
        }
        ResourceManager::getInstance().getCache<SDL_Surface*>().set("img1-tex",img1);
        //动画（动画类型由动画插件/Demo 自己使用，核心只提供通用类型缓存）
        auto anim1=IMG_LoadAnimation("assets/texture/1.gif");
        if (anim1==nullptr) {
            throw std::runtime_error(std::string("动画加载失败 assets/texture/1.gif：")+SDL_GetError());
        }
        ResourceManager::getInstance().getCache<IMG_Animation*>().set("anim1",anim1);
    }
public:
    Scene1(PrintSystem* printSystem1,PrintSystem* printSystem2,ChangeTransformSystem* changeTransformSystem,
        ecs::System* animationSystem,SoftRenderSystem* renderSystem) {
            {

            //普通system
            ecs::addSystem(this,changeTransformSystem,{});
            //顺序test
            ecs::addSystem(this,printSystem1,{10,0,0,0});
            ecs::addSystem(this,printSystem2,{});
            ecs::addSystem(this, renderSystem, {});
            if (animationSystem != nullptr) {
                ecs::addSystem(this,animationSystem,{});
            }
            }
        loadResources();
        loadContent();

    }
    Scene1(PrintSystem* printSystem1,PrintSystem* printSystem2,ChangeTransformSystem* changeTransformSystem,
        ecs::System* animationSystem,SdlGpuRenderSystem* renderSystem) {
        {

            //普通system
            ecs::addSystem(this,changeTransformSystem,{});
            //顺序test
            ecs::addSystem(this,printSystem1,{10,0,0,0});
            ecs::addSystem(this,printSystem2,{});
            ecs::addSystem(this, renderSystem, {});
            if (animationSystem != nullptr) {
                ecs::addSystem(this,animationSystem,{});
            }
        }
        loadResources();
        loadContent();

    }
    ~Scene1() {
        std::cout<<"析构Scene1"<<std::endl;
    }
};

namespace {
    // 把 OBJ 模型转成引擎 3D Mesh：按包围盒归一化（底部落在 y=0、XZ 居中、高度缩放到 targetHeight）。
    glm::vec3 toEngineUp(const glm::vec3& p, bool sourceZUp) {
    // Stanford bunny.obj 为 Z-up（z=高度，y=左右对称）：绕 X 轴 -90° 转到引擎 Y-up
    return sourceZUp ? glm::vec3(p.x, p.z, -p.y) : p;
}

Mesh buildNormalizedModelMesh(const ModelData& model, float targetMaxSize, bool sourceZUp) {
        glm::vec3 minP(1e30f), maxP(-1e30f);
        for (const auto& sub : model.submeshes) {
            for (const auto& v : sub.vertices) {
                minP = glm::min(minP, toEngineUp(v.position, sourceZUp));
                maxP = glm::max(maxP, toEngineUp(v.position, sourceZUp));
            }
        }
        const glm::vec3 extent = maxP - minP;
        const float maxDim = std::max({extent.x, extent.y, extent.z, 1e-5f});
        const float scale = targetMaxSize / maxDim; // 按最大边长归一化，避免身长撑出画面
        const glm::vec3 origin((minP.x + maxP.x) * 0.5f, minP.y, (minP.z + maxP.z) * 0.5f);

        Mesh mesh;
        for (const auto& sub : model.submeshes) {
            const int32_t base = static_cast<int32_t>(mesh.vertices.size());
            mesh.vertices.reserve(mesh.vertices.size() + sub.vertices.size());
            for (const auto& v : sub.vertices) {
                Vertex3D out{};
                out.pos = (toEngineUp(v.position, sourceZUp) - origin) * scale;
                out.color = {1.0f, 1.0f, 1.0f, 1.0f};
                const glm::vec3 nUp = toEngineUp(v.normal, sourceZUp);
                out.normal = (glm::length(nUp) > 1e-5f) ? glm::normalize(nUp) : glm::vec3(0.0f, 1.0f, 0.0f);
                out.uv = v.uv;
                mesh.vertices.emplace_back(out);
            }
            for (const auto& t : sub.triangles) {
                mesh.indices.emplace_back(base + t.x, base + t.y, base + t.z);
            }
        }
        return mesh;
    }

    // 每面独立 4 顶点、带面法线与 UV 的立方体（中心在原点，边长 size）。
    Mesh buildUvCubeMesh(float size) {
        const float h = size * 0.5f;
        const glm::vec3 normals[6] = {
            {0, 0, 1}, {0, 0, -1}, {1, 0, 0}, {-1, 0, 0}, {0, 1, 0}, {0, -1, 0}
        };
        const glm::vec3 corners[6][4] = {
            {{-h,-h,h}, {h,-h,h}, {h,h,h}, {-h,h,h}},
            {{h,-h,-h}, {-h,-h,-h}, {-h,h,-h}, {h,h,-h}},
            {{h,-h,h}, {h,-h,-h}, {h,h,-h}, {h,h,h}},
            {{-h,-h,-h}, {-h,-h,h}, {-h,h,h}, {-h,h,-h}},
            {{-h,h,h}, {h,h,h}, {h,h,-h}, {-h,h,-h}},
            {{-h,-h,-h}, {h,-h,-h}, {h,-h,h}, {-h,-h,h}}
        };
        const glm::vec2 uvs[4] = {{0, 1}, {1, 1}, {1, 0}, {0, 0}};
        Mesh mesh;
        for (int f = 0; f < 6; ++f) {
            const int base = static_cast<int>(mesh.vertices.size());
            for (int k = 0; k < 4; ++k) {
                Vertex3D v{};
                v.pos = corners[f][k];
                v.color = {1, 1, 1, 1};
                v.normal = normals[f];
                v.uv = uvs[k];
                mesh.vertices.emplace_back(v);
            }
            mesh.indices.emplace_back(base + 0, base + 1, base + 2);
            mesh.indices.emplace_back(base + 0, base + 2, base + 3);
        }
        return mesh;
    }

    Mesh buildGroundMesh(float halfExtent, float uvRepeat) {
        const glm::vec2 uv[4] = {{0, 0}, {uvRepeat, 0}, {uvRepeat, uvRepeat}, {0, uvRepeat}};
        const glm::vec3 pos[4] = {
            {-halfExtent, 0, -halfExtent}, {halfExtent, 0, -halfExtent},
            {halfExtent, 0, halfExtent}, {-halfExtent, 0, halfExtent}
        };
        Mesh mesh;
        for (int k = 0; k < 4; ++k) {
            Vertex3D v{};
            v.pos = pos[k];
            v.color = {1, 1, 1, 1};
            v.normal = {0, 1, 0};
            v.uv = uv[k];
            mesh.vertices.emplace_back(v);
        }
        mesh.indices.emplace_back(0, 1, 2);
        mesh.indices.emplace_back(0, 2, 3);
        return mesh;
    }

    Material makeTexturedMaterial(const std::string& pipeline, SDL_Surface* surface) {
        Material material;
        material.passRecipeMap["shader_pipeline"] = pipeline;
        material.passRecipeMap["3dprocess"] = SoftRecipe{pipeline, {255, 255, 255, 255}, surface};
        return material;
    }
}

class Scene2:public ecs::Scene {
private:
    void loadResources() {
        auto& surfCache = ResourceManager::getInstance().getCache<SDL_Surface*>();
        auto loadCached = [&surfCache](const char* key, const char* path) -> SDL_Surface* {
            if (surfCache.contains(key)) return surfCache.get(key);
            SDL_Surface* surface = IMG_Load(path);
            if (surface == nullptr) {
                throw std::runtime_error(std::string("3D 贴图加载失败 ") + path + "：" + SDL_GetError());
            }
            surfCache.set(key, surface);
            return surface;
        };
        marbleSurface = loadCached("marble-tex", "assets/texture/marble.png");
        tileSurface = loadCached("tile-tex", "assets/texture/tile_floor.png");
    }
    void loadContent(CameraControlSystem* cameraControlSystem) {
        // 1) 用 ModelPlugin 加载 bunny.obj（无 vt，显式生成圆柱投影 UV），贴大理石纹理并缓慢自转
        {
            ModelData bunnyModel;
            std::string err;
            if (!loadObjModel("assets/obj/bunny.obj", bunnyModel, &err)) {
                throw std::runtime_error("OBJ 模型加载失败：" + err);
            }
            // 先转换到 Y-up 再生成圆柱投影 UV，使圆柱轴对齐兔子竖直高度轴
            for (auto& sub : bunnyModel.submeshes) {
                for (auto& v : sub.vertices) {
                    v.position = toEngineUp(v.position, true);
                    v.normal = toEngineUp(v.normal, true);
                }
            }
            const size_t patched = ensureModelUVs(bunnyModel, ModelUVProjection::Cylindrical);
            std::cout << "bunny.obj 加载成功：submesh=" << bunnyModel.submeshes.size()
                      << "，补齐 UV 的 submesh=" << patched << std::endl;

            Entity bunny = ecs::createEntity(this);
            ecs::setComponent<ecs::Enabled>(this, bunny, ecs::Enabled{true});
            ecs::setComponent<ecs::Name>(this, bunny, ecs::Name{"bunny"});
            ecs::setComponent<Transform3DComp>(this, bunny, Transform3DComp{{{1.2f, 0, 0}, {0, 20, 0}, {1, 1, 1}}});
            ecs::setComponent<Rotation3DFlag>(this, bunny, Rotation3DFlag{0.0f, 24.0f, 0.0f});
            Mesh mesh = buildNormalizedModelMesh(bunnyModel, 9.0f, false);
            ecs::setComponent<Drawable3DFlag>(this, bunny,
                Drawable3DFlag{makeTexturedMaterial("3d_tex_blinn_phong", marbleSurface), std::move(mesh)});
        }
        // 2) 暖橙色大理石立方体：顶点色乘贴图检验调色参数，各面独立 UV 与平滑光照
        {
            Entity cube = ecs::createEntity(this);
            ecs::setComponent<ecs::Enabled>(this, cube, ecs::Enabled{true});
            ecs::setComponent<ecs::Name>(this, cube, ecs::Name{"textured_cube"});
            ecs::setComponent<Transform3DComp>(this, cube,
                Transform3DComp{{{-7.5f, 2.4f, -3.0f}, {20, 30, 0}, {1, 1, 1}}});
            ecs::setComponent<Rotation3DFlag>(this, cube, Rotation3DFlag{14.0f, 28.0f, 0.0f});
            Mesh cubeMesh = buildUvCubeMesh(3.6f);
            for (auto& v : cubeMesh.vertices) {
                auto* vert = std::any_cast<Vertex3D>(&v);
                if (vert != nullptr) vert->color = {1.0f, 0.55f, 0.32f, 1.0f};
            }
            ecs::setComponent<Drawable3DFlag>(this, cube,
                Drawable3DFlag{makeTexturedMaterial("3d_tex_blinn_phong", marbleSurface), std::move(cubeMesh)});
        }
        // 3) 石砖地面（3d_tex_lambert 哑光贴图，UV 平铺由 REPEAT sampler 完成）
        {
            Entity ground = ecs::createEntity(this);
            ecs::setComponent<ecs::Enabled>(this, ground, ecs::Enabled{true});
            ecs::setComponent<ecs::Name>(this, ground, ecs::Name{"ground"});
            ecs::setComponent<Transform3DComp>(this, ground, Transform3DComp{{{0, -0.02f, 0}, {0, 0, 0}, {1, 1, 1}}});
            ecs::setComponent<Drawable3DFlag>(this, ground,
                Drawable3DFlag{makeTexturedMaterial("3d_tex_lambert", tileSurface), buildGroundMesh(32.0f, 8.0f)});
        }
        // 3.5) 场景多光源（L1+L2）：1 盏暖色平行光 + 2 盏彩色点光源（实体上同时挂同色自发光小方块指示光源位置）
        {
            Entity sun = ecs::createEntity(this);
            ecs::setComponent<ecs::Enabled>(this, sun, ecs::Enabled{true});
            ecs::setComponent<ecs::Name>(this, sun, ecs::Name{"warm_sun"});
            DirectionalLightComp sunLight{};
            sunLight.direction = {-0.45f, -0.85f, -0.4f}; // 光线向右下前方照射
            sunLight.color = {1.0f, 0.92f, 0.8f};          // 暖白阳光
            sunLight.intensity = 0.8f;
            ecs::setComponent<DirectionalLightComp>(this, sun, sunLight);

            auto makePointBulb = [&](const char* name, const glm::vec3& pos, const glm::vec3& color, float intensity) {
                Entity e = ecs::createEntity(this);
                ecs::setComponent<ecs::Enabled>(this, e, ecs::Enabled{true});
                ecs::setComponent<ecs::Name>(this, e, ecs::Name{name});
                ecs::setComponent<Transform3DComp>(this, e, Transform3DComp{{{pos.x, pos.y, pos.z}, {0, 0, 0}, {1, 1, 1}}});
                PointLightComp pl{};
                pl.color = color;
                pl.intensity = intensity;
                pl.range = 22.0f;
                ecs::setComponent<PointLightComp>(this, e, pl);
                // 小自发光方块直观标出灯的位置（3d_tex_unlit 直接输出顶点色）
                Mesh bulbMesh = buildUvCubeMesh(0.45f);
                for (auto& v : bulbMesh.vertices) {
                    if (auto* vert = std::any_cast<Vertex3D>(&v)) vert->color = {color.r, color.g, color.b, 1.0f};
                }
                ecs::setComponent<Drawable3DFlag>(this, e,
                    Drawable3DFlag{makeTexturedMaterial("3d_tex_unlit", marbleSurface), std::move(bulbMesh)});
            };
            makePointBulb("cyan_point_light", {-6.0f, 4.5f, 8.5f}, {0.22f, 0.68f, 1.0f}, 1.7f);   // 左前冰蓝光
            makePointBulb("magenta_point_light", {6.5f, 4.8f, 6.5f}, {1.0f, 0.25f, 0.52f}, 1.7f); // 右后品红光
        }
        // 4) 相机：正对兔子中上部
        {
            Entity camera2 = ecs::createEntity(this);
            ecs::setComponent<ecs::Enabled>(this, camera2, ecs::Enabled{true});
            ecs::setComponent<Transform3DComp>(this, camera2,
                Transform3DComp{{{0.0f, 10.5f, 29.0f}, {-15.0f, 0, 0}, {1, 1, 1}}});
            float aspect = 1200.0f / 900.0f;
            try {
                SDL_Window* win = ApplicationContext::getInstance().get<SDL_Window*>("window");
                int ww = 0, wh = 0;
                SDL_GetWindowSize(win, &ww, &wh);
                if (ww > 0 && wh > 0) aspect = static_cast<float>(ww) / static_cast<float>(wh);
            } catch (const std::exception&) {
            }
            ecs::setComponent<Camera3DComp>(this, camera2, {45.0f, aspect, 0.1f, 300.0f, "swapchain"});
            cameraControlSystem->camera = camera2;
        }
    }
    SDL_Surface* marbleSurface = nullptr;
    SDL_Surface* tileSurface = nullptr;
public:
    //gpu渲染
    Scene2(ChangeTransform3DSystem* changeTransform3dSystem,SdlGpuRenderSystem* renderSystem,CameraControlSystem* cameraControlSystem){
        {
            ecs::addSystem(this, changeTransform3dSystem, {});
            ecs::addSystem(this, renderSystem, {});
            ecs::addSystem(this, cameraControlSystem, {});
        }
        loadResources();
        loadContent(cameraControlSystem);

    }
    //软渲染（兼容保留：当前 Scene2 使用 Vertex3D 标准顶点与 GPU 贴图管线，软渲染请使用 3D 专用管线场景）
    Scene2(ChangeTransform3DSystem* changeTransform3dSystem,SoftRenderSystem* renderSystem,CameraControlSystem* cameraControlSystem) {
        {
            ecs::addSystem(this, changeTransform3dSystem, {});
            ecs::addSystem(this, renderSystem, {});
            ecs::addSystem(this, cameraControlSystem, {});
        }
        loadResources();
        loadContent(cameraControlSystem);
    }
    ~Scene2() {
        std::cout<<"析构Scene2"<<std::endl;
    }
};


void DemogameApplication::init() {
    if (!joystickBridge.init()) {
        std::cerr << "手柄桥接初始化失败，3D 场景将继续使用键盘鼠标控制" << std::endl;
    }
    //全局数据区
    //system可能要多实例，所以不能静态
    auto* print_system1 = new PrintSystem(1);
    auto* print_system2 = new PrintSystem(2);
    auto* changeTransformSystem=new ChangeTransformSystem();
    ecs::System* animationSystem=new AnimationSystem();
    auto* softRenderSystem=new SoftRenderSystem();
    auto* sdlgpuRenderSystem=new SdlGpuRenderSystem();
    auto* changeTransform3dSystem=new ChangeTransform3DSystem();
    auto* cameraControlSystem=new CameraControlSystem(&joystickBridge);
    auto* physics3dSystem=new Physics3DSystem();
    Entity physicsCameraEntity=0;
    // cannon 的 scene/camera 在 Scene3 构造时回填
    auto* physicsCannonSystem=new PhysicsCannonSystem(physics3dSystem, physicsCameraEntity);
    auto* scene1=new Scene1(print_system1,print_system2,changeTransformSystem,animationSystem,softRenderSystem);
    auto* scene2=new Scene2(changeTransform3dSystem,sdlgpuRenderSystem,cameraControlSystem);
    auto* scene3=new PhysicsSandboxScene(physicsCannonSystem,physics3dSystem,sdlgpuRenderSystem,cameraControlSystem,physicsCameraEntity);
    // 光追预览显示系统为 Scene4 专用（持有常驻预览 surface），生命周期仍由 Application 统一持有
    auto* rayTraceDisplaySystem=new RayTraceDisplaySystem(0, 640, 480);
    auto* scene4=new RayTraceGalleryScene(rayTraceDisplaySystem,sdlgpuRenderSystem,cameraControlSystem);
    // RAII 统一持有系统与场景；Scene 不拥有 System，多个场景共享的 sdlgpuRenderSystem 只会由本 Application 释放一次。
    ownedSystems.emplace_back(print_system1);
    ownedSystems.emplace_back(print_system2);
    ownedSystems.emplace_back(changeTransformSystem);
    ownedSystems.emplace_back(animationSystem);
    ownedSystems.emplace_back(softRenderSystem);
    ownedSystems.emplace_back(sdlgpuRenderSystem);
    ownedSystems.emplace_back(changeTransform3dSystem);
    ownedSystems.emplace_back(cameraControlSystem);
    ownedSystems.emplace_back(physics3dSystem);
    ownedSystems.emplace_back(physicsCannonSystem);
    ownedSystems.emplace_back(rayTraceDisplaySystem);
    ownedScenes.emplace_back(scene1);
    ownedScenes.emplace_back(scene2);
    ownedScenes.emplace_back(scene3);
    ownedScenes.emplace_back(scene4);

    // 场景注册与初始激活统一交给 SceneManager（switchTo 内部走 Scene::start 完成排序与 System 启动）。
    sceneManager.registerScene("scene1", scene1);
    sceneManager.registerScene("scene2", scene2);
    sceneManager.registerScene("scene3", scene3);
    sceneManager.registerScene("scene4", scene4);
    sceneManager.switchTo("scene4"); // 默认直接进入光追画廊预览
	AudioPlayer::loadAndPlay("assets/sound/2.mp3");
    std::cout << "场景控制：按 1=2D 软渲染，2=3D 兔子多光源，3=3D 物理试验场，4=CPU 光追画廊（默认）" << std::endl;
    std::cout << "光追画廊：移动相机实时重渲预览，按 P 导出 1280x960 高清光追 PNG（约 15 秒）到运行目录" << std::endl;
    std::cout << "物理试验场操作：鼠标左键或空格发射弹力球砸积木塔，R 键立即重建塔" << std::endl;
    std::cout << "3D 相机：WASD 平移，按住鼠标右键拖动旋转，滚轮推拉距离；手柄左摇杆平移，右摇杆旋转" << std::endl;
}

void DemogameApplication::update(double deltaTime) {
    // 场景切换放在本帧 update 之前：切换当帧只更新新场景，旧场景不再执行逻辑。
    if (InputState::isPressed(SDL_SCANCODE_1)) {
        sceneManager.switchTo("scene1");
    } else if (InputState::isPressed(SDL_SCANCODE_2)) {
        sceneManager.switchTo("scene2");
    } else if (InputState::isPressed(SDL_SCANCODE_3)) {
        sceneManager.switchTo("scene3");
    } else if (InputState::isPressed(SDL_SCANCODE_4)) {
        sceneManager.switchTo("scene4");
    }
    sceneManager.update(deltaTime);
}
