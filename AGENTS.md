# AGENTS.md — GameEngineQ 项目约定

> 给 AI 助手与人类协作者的实操手册。凡是“踩过的坑”都来自实际构建/运行验证，不是推测。

## 0. 一句话

C++20 + SDL3 的自研 2D/3D 引擎：ECS（`Scene`/`System`）+ SDL_GPU 渲染，主开发平台 Windows，同时支持 Linux（无头可用）。

## 1. 目录结构

```
GameEngineQ/
├── engine/                     引擎库 GameEngineQ（含 src、assets/shader、tests）
│   ├── src/{core,ecs,graphics,input,transform,renderer}
│   ├── assets/shader/*.glsl    着色器源码（构建期编译成 .spv）
│   ├── tests/                  单元测试（复用自研 TestFramework）
│   └── thirdparty/             依赖缓存（gitignore，声明式拉取）
├── plugins/                    可选插件（各自独立 CMakeLists）
│   ├── AnimationPlugin  ModelPlugin  Physics2DPlugin  Physics3DPlugin
│   ├── SoftRenderPlugin RayTracePlugin MyJoystickBridgePlugin  LuaPlugin  UiPlugin
├── demo/                       示例（Scene1 2D贴图/GIF动画、Scene2 3D兔子多光源、Scene3 PhysicsSandboxScene 物理、Scene4 RayTraceGallery 光追）
├── games/                      独立游戏工程（当前：tetris、visualnovel、cityblock）
├── cmake/                      DeclareThirdParty.cmake、platforms/{windows,linux}/Runtime.cmake
└── shader-compile/             Windows 版 glslangValidator.exe
```

## 2. 构建（本机实测）

- **CMake ≥ 4.0**。本机路径：`D:/work/jetbrain_toolbox_home/CLion/bin/cmake/win/x64/bin/cmake.exe`；Ninja 在 `.../CLion/bin/ninja/win/x64/ninja.exe`。
- 两个构建目录并存：
  - `cmake-build-debug-mingw`（GCC 15，**最活跃**，日常用它）
  - `cmake-build-debug-visual-studio`（MSVC 14.52）
- **新增子目录（插件/游戏）后必须先重新 configure**，否则 ninja 报 `unknown target`：

```powershell
& 'D:\work\jetbrain_toolbox_home\CLion\bin\cmake\win\x64\bin\cmake.exe' `
    -S 'E:\projects\Cpp\clion\GameEngineQ' `
    -B 'E:\projects\Cpp\clion\GameEngineQ\cmake-build-debug-mingw'

& 'D:\work\jetbrain_toolbox_home\CLion\bin\cmake\win\x64\bin\cmake.exe' `
    --build 'E:\projects\Cpp\clion\GameEngineQ\cmake-build-debug-mingw' --target LuaPluginTests
```

- **优先只构建目标**（`--target <name>`），比全量快得多；全量约几十分钟（大部分是 SDL/ttf/mixer 等第三方）。

## 3. 关键约定（都踩过坑）

1. **根 `CMakeLists.txt` 是显式登记制，不是 glob**：新增插件/游戏必须手动加一行 `add_subdirectory(plugins/XXX)`，否则 configure 扫不到、`unknown target`。
2. **依赖走声明式拉取**（`cmake/DeclareThirdParty.cmake` 的 `gameengine_declare_dependency`）：目录存在就直接用、绝不覆盖；缺失才浅克隆。不要在新代码里手写 `FetchContent_Declare`。
3. **着色器只放 `.glsl`**：构建期由 `glslangValidator` 编译到 `<build>/shader_spv` 再同步到 `<build>/assets/shader`。找不到编译器直接 `FATAL_ERROR`（Linux 需 `glslang-tools`；Windows 用仓库自带 exe）。
4. **平台守卫必须写**：`$<TARGET_RUNTIME_DLLS>` 只能用于 Windows，必须包在 `if(WIN32)`；非 Windows 插件（如 MyJoystickBridge，只有 Windows 版第三方库）要 `message(WARNING)` 后 `return()`。
5. **编码**：源文件一律 UTF-8；MSVC 加 `/utf-8`。Windows PowerShell 读中文要 `[Console]::OutputEncoding=[System.Text.Encoding]::UTF8`。
6. **不要引入 sol2**：sol 3.3.0 与 GCC 15 不兼容（`sol::optional<T&>::emplace` 引用不存在的 `construct`，`SOL_USE_STD_OPTIONAL` 在该合并版头文件里也不存在）。`LuaPlugin` 用 Lua 原生 C API。

## 4. 测试

- 引擎：`engine/tests/` → 目标 `GameEngineQTests`。
- 插件：各自 `plugins/<X>/tests/` → 目标 `<X>Tests`，编译时链接 `engine/tests/TestFramework.cpp` + `TestMain.cpp`。
- 用法：`TEST_CASE("模块名/描述")` + `CHECK_TRUE / CHECK_FALSE / CHECK_EQ / CHECK_NEAR / CHECK_THROWS_AS`。
- 跑全部：`ctest --test-dir <build> --output-on-failure`；单个：直接跑 `<X>Tests.exe`。
- 测试**默认不开窗口、不依赖 GPU/音频**，可在无头环境跑。

## 5. 引擎架构要点（改代码前必读）

| 主题 | 事实 |
|---|---|
| 组件存储 | `Scene::ce_storage = unordered_map<type_index, unordered_map<Entity, std::any>>` |
| ECS 工具 | `engine/src/ecs/Util.h`：`createEntity / getComponentPtr<T> / setComponent<T> / getEntities<T> / searchEntity<T> / addSystem` |
| 系统顺序 | `ExecutionOrders{start,end,update,fixed_update,draw}_order` 显式声明，`Scene::init()` 排序 |
| 所有权 | `Scene` **不拥有** `System*`（析构只调 `end()`）；`SceneManager` **不拥有** `Scene`（`switchTo` = 旧 `end()` → 新 `start()`） |
| 2D 渲染 | `Render2DPass`：**已有 alpha blend**、sampler；GPU 用内置单位四边形 UV + `uv_rect` 采样，CPU 软渲染用 `mesh` 顶点 UV（见 6.4）；通用实体原语 `ecs2d::applyQuad2D` / `createColorRect2D`（`ecs/util/Entity2DUtil.h`） |
| 3D 渲染 | `Render3DPass` 按名字选管线（`3d_color/3d_lambert/3d_blinn_phong/3d_tex_lambert/3d_tex_blinn_phong/3d_tex_lambert_fog/3d_lambert_fog/3d_toon/3d_fog/3d_normal/3d_depth` …）；顶点 `ColorVertex3D`(28B) / `Vertex3D`(48B: pos+color+normal+uv) |
| 光照 | `DirectionalLightComp / PointLightComp / SpotLightComp`（GPU 单帧最多 `engine::config::kMaxSceneLights` 盏（默认 64，统一在 `engine/src/Config.h` 改，CMake 自动同步 GLSL 宏 `MAX_SCENE_LIGHTS` 重编 spv），`SceneLights` 自动收集 + ambient；`Render3DPass` 用 `collectSceneLightsForCamera` 近相机优先，见 6.4） |
| 2D UI | `UiPlugin`（独立插件）：`UiButtonComp`（group/userId/三色/层级/hover/press/click 字段）+ `UiScrollViewComp` + `UiModalBlockerComp` + `UiSystem`（自持 `UiInput`），纯 ECS 字段驱动无回调闭包 |
| 文本 | `TextLabelComp{text,fontPath,fontSize,color,z_order,wrapWidth}` + `TextLabelSystem`（dirty 重建纹理）；默认 `TTF_RenderText_Blended`，`wrapWidth > 0` 时用 `TTF_RenderText_Blended_Wrapped` 自动换行 |
| 音频 | `AudioPlayer` 多轨：独立 BGM 轨（`playBgm/stopBgm/setBgmGain`，支持循环）+ 16 条 SFX 池轨轮转（`playSfx/stopAllSfx`）+ 旧 `loadAndPlay` 兼容轨；按路径缓存 `MIX_Audio` |
| 输入 | `InputMapping` 把原始鼠标/键盘事件 publish 到 `EventBus`；`InputState` 提供键盘 `isDown/isPressed/isReleased/endFrame` |
| 物理 | `Physics3DPlugin`：`PhysicsShape3D{Sphere,Box}`、米/千克/秒、位置+旋转回写 |
| 无头 | 视频驱动失败自动回退 `dummy`；无 Vulkan/无窗口时 `SdlGpuRenderSystem` 降级为“无渲染”，逻辑循环继续 |

## 6. 引擎使用指南（写游戏 / 写插件直接参考）

> 本节 API 均已对照当前源码核对，可直接当代码模板用。设计哲学：**显式顺序、立即生效、不藏后台状态**。

### 6.1 程序入口与主循环（SDL3 回调模式）

本项目游戏入口不用传统 `int main`，统一用 `#define SDL_MAIN_USE_CALLBACKS 1` 四个回调（现成模板：`games/demo`、`games/tetris/src/main.cpp`）：

```cpp
#define SDL_MAIN_USE_CALLBACKS 1
#include <SDL3/SDL.h>
#include <SDL3/SDL_main.h>
#include "core/Application.h"
#include "core/Context.hpp"
#include "core/EventBus.h"
#include "input/InputMapping.h"
#include "input/InputState.h"

SDL_AppResult SDLCALL SDL_AppInit(void** appstate, int argc, char* argv[]) {
    // SDL_Init(SDL_INIT_VIDEO | SDL_INIT_EVENTS)；失败时 SDL_SetHint(SDL_HINT_VIDEO_DRIVER, "dummy") 重试实现无头回退
    // SDL_CreateWindow(...)；ApplicationContext::getInstance().set<SDL_Window*>("window", window);
    // ApplicationContext::getInstance().set<int>("vsync", 1); // SdlGpuRenderSystem 读这个键决定 present mode
    // auto app = std::make_unique<MyApplication>(); app->init();
    // ApplicationContext::getInstance().set<Application*>("app", app.get());
    // *appstate = app.release();  // 由 SDL_AppQuit delete
    return SDL_APP_CONTINUE;
}

SDL_AppResult SDLCALL SDL_AppEvent(void* appstate, SDL_Event* event) {
    if (event->type == SDL_EVENT_QUIT) return SDL_APP_SUCCESS;
    InputMapping::handleInput(*event);   // 鼠标/键盘转成 EventBus 事件
    InputState::handleEvent(*event);     // 维护键盘按下/刚按下/刚松开
    return SDL_APP_CONTINUE;
}

SDL_AppResult SDLCALL SDL_AppIterate(void* appstate) {
    auto* app = ApplicationContext::getInstance().get<Application*>("app");
    EventBus::getInstance().consumeEvents(); // 必须先消费事件，本帧逻辑才能读到当帧鼠标事件
    // 1) 按固定步长累加器调用 app->fixed_update(固定dt)
    // 2) app->update(deltaTime) -> app->draw()
    InputState::endFrame();                  // 帧尾清 pressed/released 瞬时状态（保留 isDown）
    return SDL_APP_CONTINUE;
}

void SDLCALL SDL_AppQuit(void* appstate, SDL_AppResult result) {
    delete static_cast<Application*>(appstate); // 触发 Scene::end() 与各 System 析构，顺序见 6.3
}
```

- **`ApplicationContext`（`core/Context.hpp`）**：跨模块共享上下文的键值单例，`set<T>(key, val)` / `get<T>(key)`。**类型必须完全一致**（存 `int` 不能按 `Uint32` 取），键不存在或类型不符直接抛 `std::runtime_error`。内置约定键：`"window"`（`SDL_Window*`）、`"vsync"`（`int`）、`"app"`（`Application*`）。
- **`Application`**（`core/Application.h`）：纯虚基类，重写 `init() / fixed_update(double dt) / update(double dt) / draw()`。

### 6.2 ECS 核心操作

头文件：`ecs/Scene.h`、`ecs/Util.h`、`ecs/BaseComponents.h`、`ecs/util/TransformSceneUtil.h`。

```cpp
Entity e = ecs::createEntity(scene);                       // Entity 是整数 id
ecs::setComponent<ecs::Enabled>(scene, e, ecs::Enabled{true}); // 可选：不挂 Enabled 默认开启；false 不绘制/不参与逻辑（视系统过滤）
ecs::setComponent<ecs::Name>(scene, e, ecs::Name{"block"});

// 变换：旋转单位都是“度”，3D 矩阵顺序 Rz * Ry * Rx（Transform3DUtil）
ecs::setComponent<Transform3DComp>(scene, e,
    Transform3DComp{{{0.0f, 1.0f, 0.0f}, {0.0f, 45.0f, 0.0f}, {1.0f, 1.0f, 1.0f}}}); // {pos, rotation, scale}；parent 默认无

if (auto* t = ecs::getComponentPtr<Transform3DComp>(scene, e)) { // 返回指针或 nullptr
    t->transform.position.x += 1.0f;
}
ecs::removeComponent<ecs::Name>(scene, e);                 // 立即移除组件，实体仍存活

// 立即销毁：当场从 aliveEntities 和所有组件表抹除，无延迟队列；重复销毁安全幂等
ecs::destroyEntity(scene, e);                              // 销毁后此前取出的所有该实体组件指针全部失效！

auto withDrawable = ecs::searchEntity<Drawable3DFlag>(scene); // 带某组件的实体列表（无序；getEntities 全实体按 id 升序）
```

**关键规则与坑**：

- **顺序由人定，不由引擎藏队列**：例如“消行 vs 触顶游戏结束谁先发生”，靠处理系统的 `update_order` / `fixed_update_order` 显式排先后；消行系统先跑并直接 `destroyEntity`，后跑的碰撞/触顶系统自然看到已清理后的棋盘。
- **不要跨 `setComponent` 缓存组件内部指针/子字段地址**：组件存在 `std::unordered_map<Entity, std::any>` 里，重挂同类型组件会重新赋值 `std::any`。要改子字段（如 recipe 里的 surface 指针），在写入处现用 `getComponentPtr` 查（参考 `Scene1` 的 `surfaceTargetResolver` lambda 写法）。
- **父子层级**：`Transform3DComp` 有 `std::optional<Entity> parent`（`Transform2DComp` 是 `Entity* parent`），世界变换用 `TransformSceneUtil::computeLocalToWorldTransform(comp, scene)` 或 `computeLocalToWorldMatrix(...)`，只有 Transform 的实体才有父子概念。

### 6.3 System、Scene 与 SceneManager（所有权最容易踩坑）

- 自定义系统继承 `ecs::System`，按需重写 `start() / end() / update(dt) / fixed_update(dt) / draw()`。成员 `this->scene` 由 `ecs::addSystem` 和 `Scene::start()` 自动指到所属场景。
- 注册进场景：`ecs::addSystem(scene, sys, orders)`，`orders` 类型为 `ecs::ExecutionOrders`，字段依次为 `start_order, end_order, update_order, fixed_update_order, draw_order`（int，数值小先跑，默认全 0，相同值按添加顺序）。建议用具名赋值，别背聚合顺序：

```cpp
ecs::ExecutionOrders ord;
ord.update_order = 10; // 逻辑在默认 0 的系统之后跑
ord.draw_order = 0;
ecs::addSystem(scene, mySystem, ord);
```

- **生命周期与内存所有权**：
  - `Scene` **不拥有** `System*`：析构和 `end()` 只会调用 `system->end()`，绝不 `delete`。
  - `SceneManager` **不拥有** `Scene*`：`switchTo(name)` 固定执行 **旧场景 `end()` → 新场景 `start()`**（新场景 `start()` 会重新排序、把共享 System 的 `scene` 指针重指到新场景、再调各 `start()`；重复 `switchTo` 当前场景幂等）。`update/fixed_update/draw` 只驱动当前活跃场景。
  - **`Application` 成员声明顺序照抄 `DemogameApplication.h`**：`ownedSystems` → `ownedScenes` → `sceneManager`（成员逆序析构：manager 先死且不碰 Scene → Scenes 析构调 `end()` 时 System 还活着 → 最后析构 Systems）。
  - **单元测试栈声明顺序铁律**：`Physics3DSystem system; ecs::Scene scene;`（System 先声明！）。反过来写时一旦测试断言抛异常栈展开，`~Scene()` 会调用已析构 System 的 `end()`，直接 `0xc0000005` 崩溃。

### 6.4 渲染：2D、3D、灯光、文本

共同数据结构（`ecs/comps/RenderComponents.h`）：

```cpp
struct Mesh {
    std::vector<std::any> vertices;          // 常规逐顶点通道（小网格/动态改顶点方便）
    std::vector<glm::ivec3> indices;         // 三角形 {i0, i1, i2}
    std::vector<uint8_t> packedVertices;     // 可选紧凑通道：非空时优先于 vertices，整块 memcpy 上传
    uint32_t packedStride = 0;               // 只允许 28（ColorVertex3D）或 48（Vertex3D）
    template <typename T> void setPackedVertices(const std::vector<T>& src); // T 须 trivially_copyable
    bool hasPackedVertices() const;
    size_t vertexCount() const;              // packed 非空时返回 packed 顶点数，否则 vertices.size()
};
struct Material { std::unordered_map<std::string, std::any> passRecipeMap; };
```

- **大静态网格优先用 packed 顶点通道**：十万~百万级顶点若用 `vector<std::any>`，Debug CRT 下逐顶点堆分配要好几秒（直接导致窗口假死）。`Mesh::setPackedVertices` 或先 `MeshBuilder::toPackedMesh()`（cityblock 自写辅助）填 packed 通道后，GPU `Upload3DPass` 一次 `memcpy` 上传，`plugins/SoftRenderPlugin` 的 `Render3DProcess` 也已支持解包（48B 转内部属性、28B 直接用）。注意：**用 packed 通道后 `mesh.vertices` 为空**，需要遍历顶点或改单顶点时别读 `vertices`。

**材质键约定（GPU Pass 实测行为，源码见 `MaterialShaderUtil.h`）**：

| 键 | 值类型 | 说明 |
|---|---|---|
| `"shader_pipeline"` | `std::string` | **GPU 管线名只读这个键**（`SoftRecipe.pipeline_name` 在 GPU 端被忽略！）。2D 默认 `"texture"` |
| `"2dprocess"` | `SoftRecipe{pipeline_name, SDL_Color, SDL_Surface*}` | 2D 精灵贴图来源（`SoftRecipe.surface` 为 nullptr 时用内置白图） |
| `"3dprocess"` | `SoftRecipe{...}` | 3D 贴图管线取贴图的位置（也支持直接放 `"texture_surface"` = `SDL_Surface*`） |
| `"frag_params"` | `std::array<float,16>` | 2D 片元 uniform 参数（`2d_tint`/`2d_grayscale`/`2d_flash` 用；前 4 个 float 是 RGBA 乘色，可控制透明度与淡入淡出） |
| `"uv_rect"` | `glm::vec4(u0, v0, du, dv)` | 归一化 UV 裁剪矩形（默认 `(0,0,1,1)`）：GPU `Render2DPass` **只读这个键**（GPU 画的是内置单位四边形，不采样 `mesh` 顶点 UV） |
| `"texture_revision"` | `uint64_t` | **3D 贴图显式版本号（免逐帧像素哈希）**：设为非 0 值后，`Render3DPass` 只在版本号或尺寸变化时重传纹理，不再每帧 `hashSurfacePixels`。适合代码生成后内容不变的贴图（天空渐变、程序化路面/立面贴图等）；改贴图像素后需手动递增该版本号才会刷新 GPU 纹理。未设或为 0 保持旧的自动像素哈希行为。同一 surface 被多处引用时取最大版本号 |

- **2D 渲染**（配 `SdlGpuRenderSystem`）：
  - 挂 `Drawable2DFlag{z_order, material, mesh}` + `Transform2DComp` + 一台 `Camera2DComp{captureWidth, captureHeight, "swapchain"}` 相机实体（带 `Transform2DComp`；不挂 2D 相机则用窗口像素大小，相机世界位置对应屏幕中心，`+Y` 向上，投影缩放 `2/W, 2/H`）。
  - `mesh` 留空时自动按 surface 宽高生成以原点为中心的矩形（宽高各为 `w, h` 像素，`CaptureW` 与 `w` 一致即铺满屏幕）；自定义形状顶点用 `VertexAttrib2D{glm::vec2 pos, glm::vec2 uv, glm::vec4 color}`，UV `(0,0)` 为图片左上。
  - 2D 管线只有这 4 个：`texture`（默认，纯贴图，片元**不乘** `frag_params`）、`2d_tint`（贴图 × `frag_params` 前 4 个 RGBA 值）、`2d_grayscale`、`2d_flash`。**没有 `"color"` 管线**；画纯色矩形/半透明色块用一张 1×1 白图（或内置白图 surface）配 `2d_tint` + `frag_params` 染色，或直接用 `SoftRecipe.surface` 指白图。
  - **GPU 与软渲染 UV 通道不同（极易踩坑）**：GPU `Render2DPass` 绑定内置单位四边形 `unitVertexBuffer`（UV 0..1）并按 `uv_rect` 算采样 UV，**不看 `mesh` 顶点 UV**；CPU `SoftRenderSystem` 用 `mesh` 顶点 UV、**不读 `uv_rect`**。做 `srcrect` 局部裁剪/滚动裁剪时，必须把同一组裁剪 UV **同时写进 `"uv_rect"` 和 `mesh` 顶点 UV**——直接调引擎原语 `ecs2d::applyQuad2D` / `createQuad2D`（`ecs/util/Entity2DUtil.h`）即可自动保证两端一致，不要手写一套只写顶点的 UV。
  - 纯色块/半透明色块：`ecs2d::createColorRect2D`（或 VN 同款逻辑左上坐标封装），材质配 `2d_tint` + `SoftRecipe.surface = nullptr`（GPU 自动用引擎内置白图，软渲染自动回退白色顶点色，最终都乘 `frag_params` RGBA），**调用方不需要也不应该自建/销毁 1×1 白图**。
  - 文本标签：实体挂 `TextLabelComp{text, fontPath, fontSize, color, z_order, wrapWidth}` + `Transform2DComp`，场景里加 `TextLabelSystem`（`ecs/systems/render-chain/TextLabelSystem.h`，`update_order` 放在游戏计分/改文本逻辑之后、渲染之前）。它自动生成/更新 `Drawable2DFlag`，字体按 `"路径#字号"` 缓存在 `ResourceManager` 的 `TTF_Font*` 缓存里；`wrapWidth > 0` 时自动按像素宽度换行（软渲染/自定义实体渲染也可直接用 `TTF_RenderText_Blended_Wrapped` 生成 surface 再贴到 ECS 四边形实体上，参考 `games/visualnovel`）。
- **3D 渲染**（配 `SdlGpuRenderSystem`）：
  - 实体：`Drawable3DFlag{material, mesh}` + `Transform3DComp`（网格局部中心自己建模好；`Drawable3DFlag` 的网格修改后若顶点数变化会自动重传，运行时 `createEntity`/`destroyEntity` 增量同步 GPU buffer）。
  - 相机实体：`Camera3DComp{fovDeg, aspect, nearZ, farZ, "swapchain"}` + `Transform3DComp`。`Camera3DComp` 末尾有 `clearColor`（`glm::vec4`，默认 `(0.16, 0.18, 0.22, 1.0)`），自定义清屏背景色直接改它（注意保持原有 5 字段聚合初始化兼容）。
  - 顶点二选一：`Vertex3D{pos, color, normal, uv}`（48B，配 `3d_tex_*` 贴图管线）或 `ColorVertex3D{pos, color}`（28B，配 `3d_color` 等纯色管线）。定义在 `ecs/systems/render-chain/Upload3DPass.h`。
  - 标准 3D 材质写法（已验证）：

    ```cpp
    Material m;
    m.passRecipeMap["shader_pipeline"] = std::string("3d_tex_blinn_phong");
    m.passRecipeMap["3dprocess"] = SoftRecipe{"3d_tex_blinn_phong", {255, 255, 255, 255}, texSurface};
    ecs::setComponent<Drawable3DFlag>(scene, e, Drawable3DFlag{std::move(m), std::move(mesh)});
    ```

  - 常用 3D 管线：`3d_color`、`3d_lambert`、`3d_blinn_phong`、`3d_tex_unlit`（直接输出颜色×贴图，适合做自发光灯泡指示物）、`3d_tex_lambert`、`3d_tex_blinn_phong`、`3d_tex_lambert_fog`（48B `Vertex3D`，贴图×顶点色×多光源漫反射+线性距离雾）、`3d_lambert_fog`（28B `ColorVertex3D`，纯色多光源漫反射+线性距离雾）、`3d_toon`、`3d_fog`、`3d_normal`、`3d_depth`。**3D 管线无 alpha 混合**，窗户用深色实色玻璃盒、门做真实洞口，不要做半透明玻璃。
  - **`*_lambert_fog` 雾参数**：材质 `frag_params`（`std::array<float,16>`）`p0` = RGBA 叠色、`p2.rgb` = 雾色、`p3.x` = 雾起始距离、`p3.y` = 雾完全遮蔽距离。固定大场景技巧（参考 `games/cityblock`）：天空墙地平线贴图颜色精确等于雾色可消除远景交界线；若做流式区块世界，还需保证区块卸载距离大于雾完全遮蔽距离。
  - 灯光组件（`ecs/comps/LightComponents.h`）：`DirectionalLightComp{direction, color, intensity}`（**direction 是光线传播方向**，如向下照取 `(0,-1,0)`，不能为零向量）、`PointLightComp{color, intensity, range}`（位置取 `Transform3DComp` 世界坐标）、`SpotLightComp{direction, color, intensity, range, innerConeDegrees, outerConeDegrees}`。挂 `ecs::Enabled{false}` 即关灯。GPU 管线单帧最多收集 `engine::config::kMaxSceneLights` 盏（默认 64，改 `engine/src/Config.h` 一处即可，勿在源码写死 16/64）：`Render3DPass` 调用 `collectSceneLightsForCamera(scene, cameraPos)`——平行光优先（按实体 id 排，平行光超上限抛异常），点光/聚光按离 `cameraPos` 距离升序取剩余槽位（局部光超上限只裁剪最近优先、不抛异常，适合大量房间灯池化）；旧 `collectSceneLightsUniform(scene)` 保留原行为（总数超上限抛异常、纯按实体 id 排序）。参数校验两套接口完全一致（负数强度、range≤0、锥角非法、同挂多种光源组件都会抛异常）。
  - `SdlGpuRenderSystem` 跨场景共享是安全的（`start()` 会释放旧场景网格缓存）；`draw()` 按场景里有 `Camera2DComp` / `Camera3DComp` 决定跑哪个 Pass：**只有 2D 相机**时照旧 `Render2DPass` 清屏画 2D；**只有 3D 相机**时只跑 3D；**同场景同时有 3D 和 2D 相机**时，先跑 `Render3DPass`（`LOADOP_CLEAR` 清 3D 清屏色），再跑 `Render2DPass`（`clearTarget=false` 用 `LOADOP_LOAD` 叠加）——因此 **2D HUD 面板/文字（`TextLabelSystem`）可以直接和 3D 场景放同一 Scene**，2D HUD 用 `Camera2DComp{1280, 720, "swapchain"}` 逻辑像素坐标叠在 3D 上。无 Vulkan / 无窗口时自动降级为“无渲染”，逻辑循环照常跑（无头友好）。完整 3D+物理+2D HUD 参考 `games/cityblock`。
  - 相机旋转/移动控制参考 `games/demo`（**注意：它是 demo 自带类，不在引擎库里**，需要时复制或链接进自己的工程）。它的 `start()` 只自动绑定场景里第一个 `Camera3DComp` 实体，找不到就沿用构造函数/外部指定的 `camera` 字段。

### 6.5 输入与事件总线

- **键盘单帧动作**（跳跃、消行、开关菜单）：在 `update()` 里用 `InputState::isPressed(SDL_SCANCODE_...)` / `isReleased`（物理扫描码，不受大小写/输入法影响，不含系统按键重复）。
- **长按连发/连续移动**：自己用 `InputState::isDown(sc)` 加 `dt` 计时器控重复间隔（如俄罗斯方块 80ms DAS/ARR），或在 `fixed_update(dt)` 里直接读 `SDL_GetKeyboardState(nullptr)[SDL_SCANCODE_W]` 乘 `dt` 移动。不要用 `isPressed` 做长按移动（只响一下）。
- **EventBus（`core/EventBus.h`）**：`InputMapping` 发布的原始输入事件名与载荷：
  - `"input.mousebutton"` → `SDL_MouseButtonEvent`
  - `"input.mousewheel"` → `SDL_MouseWheelEvent`
  - `"input.mousemotion"` → `SDL_MouseMotionEvent`
  - `"input.keyboard"` → `SDL_KeyboardEvent`

  订阅签名：`subscribe(eventName, callback, isOnce=false, nextFrame=true, priority=0)`。
  - **巨坑：`nextFrame` 默认是 `true`**（会跳过一次 `consumeEvents` 才回调）！处理鼠标相机旋转等要求当帧响应的回调，**必须显式传第 4 个参数 `false`**：`subscribe("input.mousemotion", cb, false, false)`。
  - 回调里用 `const auto& ev = std::any_cast<const SDL_MouseMotionEvent&>(param);` 读取。
  - `priority` 数值越小越先回调；`EventBus::publish` 的事件在下次 `consumeEvents()` 才投递（单次 consume 不重入，回调中新发的事件留到下批）。
  - **保存返回的订阅 id（`size_t`），在 `System::end()` 里 `EventBus::getInstance().unsubscribe(id)`**，否则场景切走后回调还抓着旧对象。

### 6.6 资源缓存、手动释放、音频与 SDL3 返回值坑

- **资源释放总原则（用户拍板）：手动释放、哪个文件创建就哪个文件释放，清晰优先于自动回收**。引擎不引入隐藏的 deleter / 自动析构释放器 / 引用计数后台回收。
- `ResourceManager::getInstance().getCache<T>()` 是**非拥有型通用缓存**（`.contains/.get/.set/.erase/.clear`）：裸指针放进去后 `erase`/`clear`/析构都只移除索引、**绝不释放底层资源**，由创建它的模块在确认无引用后手动 `SDL_DestroySurface` / `TTF_CloseFont`。`trash(key)` + `erase(key)` + 手动 `clearTrashBox()` 是给 `std::shared_ptr<T>` 用的显式延迟释放（`trash` 对不存在的 key 不会插入空项）；引擎不会自动调 `clearTrashBox`。
- 通用创建工具（**本文件创建并返回新裸 `SDL_Surface*`，调用方获得所有权、负责 `SDL_DestroySurface`**）在 `core/SurfaceLoader.h`：`surfaceutil::loadImageSurfaceRGBA(path, maxSide, &origW, &origH)`（IMG_Load + 可选等比缩小 + 转 RGBA32）与 `surfaceutil::renderTextSurfaceWhite(font, text, wrapWidth)`（白字渲染供 `2d_tint` 乘色）。持有资源的类应在**自己的 `.cpp`** 里完成 `TTF_OpenFont`/`TTF_CloseFont` 与 `SDL_DestroySurface`；若表面被场景中 `Drawable2DFlag` 借用，替换/卸载时先放入退休列表、帧末确认没有实体引用后再 `SDL_DestroySurface`（参考 `VnResourceStore.cpp`，释放调用点全在该文件内）。
- `MonoBehaviourSystem`（`AnimationSystem` 用的基类）要求实体显式挂 `Enabled{true}` 才回调 `on*`（没挂 `Enabled` 会跳过）；而 `Render2DPass`、新加的 `UiSystem`/`TweenSystem` 采用“未挂 `Enabled` 视为启用、`Enabled{false}` 跳过”。
- `AudioPlayer`（`core/AudioPlayer.h`）：`AudioPlayer::init()`（`AppInit` 里调一次）已改为多轨混音。BGM 用 `playBgm(path, gain, loops)`（`loops=-1` 循环）/`stopBgm()`/`setBgmGain(gain)`，音效走 `playSfx(path, gain)`（16 条 SFX 轨轮转互不抢音）、`stopAllSfx()`、`setMasterGain(gain)`；旧 `loadAndPlay(path)` 保留兼容（播到独立兼容轨）。无音频设备时安全返回 `false` 不崩。
- **SDL3 API 返回值变化（都踩过）**：
  - `IMG_SavePNG(surface, path)` 返回 **`bool`（true = 成功）**，不是 SDL2 的 0 = 成功！
  - `SDL_GetTicks()` 返回 **`Uint64`**，别用 `Uint32` 接（MSVC C4244 警告）；差值算毫秒也用 `Uint64`。

### 6.7 插件速查与最小用法

| 插件（链接目标名） | 核心头文件 | 用途与最小用法 |
|---|---|---|
| `AnimationPlugin` | `AnimationSystem.h`、`AnimationComponents.h`、`ValueTimeline.h`、`Easing.h`、`TweenComponents.h`、`TweenSystem.h` | ① 时间轴动画：`AnimationSystem` + `AnimationFlag`（`ValueTimeline` 回调闭包不进快照）；② **纯数据补间（可快照/回滚，无闭包）**：场景挂 `TweenSystem`，实体挂 `TweenComp{tracks, playing}`（每条 `TweenTrack{property, easing, from, to, duration, elapsed, loop, finished}` 支持 `Transform2D/3D` 位置旋转缩放与 `ColorAlpha2D`；非循环轨道完成后置 `finished` 并锁定不再覆盖外部修改）。缓动纯函数 `Easing.h`：`linear / easeInQuad / easeOutQuad / easeOutCubic / easeInOutQuad / easeOutBounce / easeOutElastic / oscillateSine`（header-only inline） |
| `UiPlugin` | `UiComponents.h`、`UiSystem.h`、`UiInput.h` | 2D 按钮与滚动容器（纯 ECS 字段、无回调闭包）。`UiSystem` 可由 `ecs::addSystem` 按 `update_order` 排入场景，或像 `VnUiController` 一样作为成员手动调 `uiSystem.update(dt)`（`uiSystem.scene = scene` 设置一次即可）。在 `SDL_AppEvent` 里调 `uiSystem.input().handleEvent(event)`。每帧刷新 `UiButtonComp` 的 `group/userId` 匹配点击（`clicked` 为 true 或读 `uiSystem.clickedEntities()`），`syncVisualColor=true` 自动把 normal/hover/pressed 三色写进实体材质 `frag_params` 背景色而**无需销毁重建按钮实体**；`layer` 大者优先、`UiModalBlockerComp` 阻挡低层按钮、`isPointerOverUi()` 供逻辑判断防穿透；`UiScrollViewComp` 自动处理视口内滚轮与范围夹取，`computeVisibleClip()` 算 `srcrect` 裁剪参数。注意 `UiSystem::update` 末尾会清掉 `input()` 的单帧瞬时状态，若手动驱动需先保存要用到的瞬时布尔值 |
| `ModelPlugin` | `ModelLoader.h` | 游戏实装参考：`games/cityblock` 用 `loadObjModel` + `splitModelByMaterial` 加载带贴图二次元角色 OBJ（`Vertex3D` 配 `3d_tex_lambert_fog`，`map_Kd` 解析出的 `diffuseTexPath` 用 `surfaceutil::loadImageSurfaceRGBA` 加载并手动释放），如重新链接该插件 CMake 需加 `ModelPlugin` 目标硬检查。原接口说明： `loadObjModel(path, ModelData&, &err)` 加载 OBJ（自动解析同目录 `mtllib` 指向的 `.mtl`：`ModelData.materials` 存 `ModelMaterial{name, ambient, diffuse, specular, emission, shininess, dissolve, diffuseTexName, diffuseTexPath(以 OBJ 目录为基准解析), bumpTexName}`，每个面/子网格带 `materialId` 索引它；也可单独调 `loadMtlFile`）；`splitModelByMaterial(model)` 按 `materialId` 升序把多材质 OBJ 拆成单材质子网格方便逐材质建 ECS 实体；Stanford bunny 是 Z-up，先转 `(x, z, -y)`（法线同理）再调 `ensureModelUVs(model, ModelUVProjection::Cylindrical)` 补圆柱 UV，再自己转成 `Mesh`（`Vertex3D`） |
**手工固定城「夕坂」扩表入口**：`games/cityblock/src/core/TownPlan.cpp`（`generateCuratedTown` 内 `rowSide` 按边写 `LotSpec{u, iw, id, floors, style, gk, uk, wall, accent}`；角位 `u=±32` 只放 North/South 侧且 `iw=19`，双联排 `u=±10.5` 配 `iw≤17.5`，`id∈[19,20.5]`，单中心 `u=0` 配 `iw≤18` 且与同侧 `±10.5` 互斥；东/西侧不要再写 `±32` 以免角楼重复；改完跑 `CityBlock.core` 验证零重叠/不压路/树不穿楼）。楼外观造型在 `src/world/TownExterior.cpp`，室内网格在 `src/world/ChunkMeshBuilder.cpp`。

| `Physics3DPlugin` | `Physics3DSystem.h`、`Physics3DComponents.h` | 基于 box3d，米/千克/秒，Y-up。场景加 `Physics3DSystem`（fixed_update 步进并回写 `Transform3DComp` 位置与旋转）；刚体实体挂 `RigidBody3DComp`（`bodyType` 填 `b3_dynamicBody` 或 `b3_staticBody`，`shape` 为 `PhysicsShape3D::Sphere/Box`，`radius` 或 `halfExtents` 会乘实体 `scale`，`mass/friction/restitution` 均生效）。碰撞体尺寸务必与显示网格尺寸对齐 |
| `Physics2DPlugin` | `Physics2DSystem.h`、`PhysicsComponents.h` | 2D 物理（基于 box2d），测试参考 `plugins/Physics2DPlugin/tests/` |
| `SoftRenderPlugin` | `ecs/systems/soft-render-blueprint/SoftRenderSystem.h` | 纯 CPU 软渲染。`SoftRenderSystem(nullptr, w, h)`（window 传 `nullptr`）为**纯离屏模式**，不依赖窗口/GPU；加入场景后 `draw()` 结果写入 `swapchainBuffer()`，直接 `saveFramePng("out.png")` 落盘，适合 CI/无显卡离线渲染 |
| `RayTracePlugin` | `raytrace/RaySceneBuilder.h`、`raytrace/RayTracer.h`、`raytrace/RayTraceTypes.h` | 纯 CPU 多线程 Whitted 光追（BVH、软阴影、反射、折射、AO）。材质挂 `material.passRecipeMap["ray_material"] = RayMaterial{...}`（字段 `reflectivity, transparency, ior, shininess, specularStrength, tint`）；`buildRaySceneSnapshot(scene, camEntity, settings, snap, &err)` 收集场景（相机只需 `Transform3DComp`），`renderRayTrace(snap)` 得 `RayImage` 后 `savePng(path)`；支持多光源数量不受 16 盏 GPU 上限限制 |
| `LuaPlugin` | `LuaRuntime.h` | Lua 5.4 原生 C API 运行时封装（`LuaRuntime::getInstance()`；**不要用 sol2**，与 GCC 15 不兼容） |
| `MyJoystickBridgePlugin` | 插件目录自带 | 手柄桥接（仅 Windows 第三方库；非支持平台 CMake 警告并跳过，插件发现不到时不应让主程序崩溃） |

**`ValueTimeline` 缓动插值示例**（比如消行方块缩放或 UI 弹出，0.25 秒先快后慢到位）：

```cpp
#include <memory>
#include "ValueTimeline.h" // 默认缓动就是 anim::easeOutCubic，这里显式传 easeOutQuad

AnimationClip clip;
clip.duration = 0.25;
clip.loop = false;
clip.timelines.push_back(std::make_shared<ValueTimeline<glm::vec3>>(
    glm::vec3(1.0f), glm::vec3(1.6f), 0.25,
    [scene, e](const glm::vec3& v) { // setter 里每次现查指针，防实体已销毁/组件重挂
        if (auto* t = ecs::getComponentPtr<Transform3DComp>(scene, e))
            t->transform.scale = v;
    },
    anim::easeOutQuad));

ecs::setComponent<AnimationFlag>(scene, e, AnimationFlag{{clip}, 0, true}); // 场景里需已挂 AnimationSystem
```

**多场景应用手动驱动 `UiSystem`/`TweenSystem` 与 Tetris 实战要点**（完整参考 `games/tetris/src/TetrisApplication.cpp`）：

- `UiSystem` / `TweenSystem` 作为 `Application` 成员各持一份，不 `addSystem` 进多个场景（避免切场景重复推进）。每帧在 `update` 里：设 `scene = 当前活跃场景` → 设 `uiSystem.logicalWidth/Height` 为当前屏幕逻辑宽高、`uiSystem.window = window` → **先调 `uiSystem.update(dt)`** 再跑本屏业务点击逻辑（消费 `UiButtonComp.clicked`）→ 业务逻辑跑完再调 `tweenSystem.update(dt)` → 最后 `sceneManager.update/draw`。`handleEvent` 里首行喂 `uiSystem.input().handleEvent(event)`。
- 已有自己的 `setRectColor`/1×1 纯色 surface 按钮（非 `2d_tint` 管线）时，`UiButtonComp.syncVisualColor` 设为 `false`，只用 `btn->hovered` / `btn->clicked`，配色仍走原 `setRectColor`（改 `2dprocess` 的 surface 指针）。命中热区想沿用外扩 ±5px 就把 `btn.rect` 设为 `{x-5, y-5, w+10, h+10}`。`clicked` 是**松开时**触发（要求按下与松开在同一最高层按钮矩形内），与原“按下即触发”略有手感差异；非按钮热区（如暂停图标、输入框聚焦）继续用 `mouseClicks` 左键 DOWN 坐标即可。
- 棋盘对账式同步里，若给实体挂了 `PosY` 补间，每帧同步网格坐标时**必须跳过未完成的 `PosY`（`!tr.finished`）**，否则每帧 `position.y = target.y` 会把补间覆盖掉；重挂 `TweenComp` 前注意保留尚未完成的其他轨道（如 `ScaleX/ScaleY` 落地缩放补间）。
- MinGW 下若某单测报 `0xc0000139`（entry point not found）且耗时很久：先查 exe 所在目录（如 `engine/tests/`）是否有**旧的 `libGameEngineQ.dll` 残留拷贝**——Windows 优先加载 exe 同目录 DLL。重链该测试目标（触发其 POST_BUILD 刷新 DLL）或删除旧 DLL 即可。

**3D 物理刚体示例**：

```cpp
ecs::setComponent<Transform3DComp>(scene, box, Transform3DComp{{{0, 3, 0}, {0, 0, 0}, {1, 1, 1}}});
RigidBody3DComp rb{};
rb.bodyType = b3_dynamicBody;
rb.shape = PhysicsShape3D::Box;
rb.halfExtents = {0.5f, 0.5f, 0.5f}; // 对应 1x1x1 米立方体网格
rb.mass = 5.0f; rb.restitution = 0.5f; rb.friction = 0.4f;
ecs::setComponent<RigidBody3DComp>(scene, box, rb); // 当帧 next fixed_update 前自动建 body
```

### 6.8 新建一个独立游戏工程（标准流程）

照 `games/tetris/` 抄最稳：

1. 建目录 `games/<mygame>/{src,assets,tests}`；`src/main.cpp` 用 6.1 的四回调骨架，`src/XxxApplication.h/.cpp` 继承 `Application` 并在 `init()` 里创建 System/Scene、`sceneManager.registerScene` + `switchTo`。
2. 写 `games/<mygame>/CMakeLists.txt`（照 `games/tetris/CMakeLists.txt`）：
   - `project(...)` + 显式 `add_executable(... 源文件列表)`（demo 用 `GLOB_RECURSE` 也行，但新增文件后要重新 configure）。
   - `if(MSVC) target_compile_options(<Target> PRIVATE /utf-8) endif()`。
   - 插件依赖写显式检查，缺失直接报错不静默降级：
     `if(NOT TARGET AnimationPlugin) message(FATAL_ERROR "需要在根 CMakeLists.txt 加 add_subdirectory(plugins/AnimationPlugin)") endif()`。
   - `target_link_libraries(<Target> PRIVATE GameEngineQ ...插件)`。
   - 开发期与打包各一行（由根 `CMakeLists.txt` 提供）：
     `gameengine_dev_runtime(<Target> "${CMAKE_CURRENT_SOURCE_DIR}/assets")`
     `gameengine_package(<Target> "${CMAKE_CURRENT_SOURCE_DIR}/assets")`。
     - `gameengine_dev_runtime`：把 exe 放到构建根目录，同步 `assets/`（含引擎 `assets/shader`）、`$<TARGET_RUNTIME_DLLS>` 各 DLL，读取 `ApplicationContext` 的 `"vsync"` 生效。
     - `<Target>_Package`：非 ALL 自定义目标，输出到 `<源码根>/package/<编译器ID>/<Target>`（exe + 所有链接插件 DLL + shader_spv 纯 `.spv` + 游戏 assets）。
3. 根 `CMakeLists.txt` 手动加一行 `add_subdirectory(games/<mygame>)`（显式登记制：要什么留哪行，不要就注释/删掉；插件依赖目标没加进来时 `FATAL_ERROR` 会提示该加哪一行）。
4. 构建与运行：
   - 先重新 configure（新增子目录必须），再只编目标：
     `cmake --build <build目录> --target <Target>`（MSVC 下先调 `vcvars64.bat` 环境，或用 CLion 内建 MSVC 环境）。
   - 开发期运行目录设为**构建根目录**（`<Target>.exe` 和 `assets/` 都在那），代码里统一用 `"assets/texture/xxx.png"` 相对路径；打包版直接运行 `package/.../<Target>.exe` 即可脱离构建目录独立运行。
   - **资源路径不要用 exe 绝对目录推导去改 cwd 假设**（项目约定就是相对工作目录 `assets/...`，`gameengine_dev_runtime` 与 `_Package` 都保证 `assets` 与 exe 同级）。
5. 纯逻辑（规则核心、不依赖 SDL/引擎的部分）建议单独拆纯 `.cpp` 编 `<Target>CoreTests`（参考 `TetrisCoreTests`）：只链接 `TestFramework.cpp` + `TestMain.cpp`，跑得快、无头零风险。

- **各工程配置分层**：引擎全局默认参数/上限在 `engine/src/Config.h`（`engine::config`）；游戏工程配置在各自 `src/Config.h`（`cityblock` 用 `namespace citycfg`、`visualnovel` 用 `vncfg`、`tetris` 用 `TetrisConfig`、`demo` 用 `Config`）；插件容量参数放插件自己的 `src/Config.h`（如 `RayTracePlugin` 的 `raytrace::config`）或公开 `Config` 结构体（如 `devtool::Config`）。
- **防同名头冲突铁律**：`Config.h` 同名文件多，任何头/源引用它时**禁止裸写 `#include "Config.h"` 依赖 include 目录顺序**——引擎内部必须用相对路径（如 `engine/src/core/` 写 `"../Config.h"`，`render-chain/` 写 `"../../../Config.h"`），游戏子目录（如 `cityblock/src/core/`）写 `"../Config.h"`；只有与该 `Config.h` 同目录的 cpp 才直接写 `"Config.h"`。否则游戏编译时 `engine/src` 里的 `"Config.h"` 会搜到游戏的 `Config.h` 导致编译报错。
- **引擎 Config.h 细节**：：目前含 `kMaxSceneLights`（64，GLSL 同步）、`kFallbackSpriteSize`（32px 无贴图兜底精灵边长）、`kSfxPoolSize`（16 音效池轨）、`kDefaultFontSize`/`kDefaultFontPath`（`TextLabelComp` 默认字号/字体）、`kJsonMaxDepth`（256）。游戏关卡/手感参数放各游戏 `src/Config.h`，插件参数放插件自己的 `Config` 结构体；GPU 布局定值（64B `GpuLight`、16 floats `frag_params`）属 ABI 不可当配置乱改。

### 6.9 DevToolPlugin（F5 热重载 / F8 人工反馈打点插件）

路径 `plugins/DevToolPlugin/`，动态库 `DevToolPlugin.dll`，公开头 `src/DevTool.h`（命名空间 `devtool`）。根 `CMakeLists.txt` 显式 `add_subdirectory(plugins/DevToolPlugin)`，游戏在自己的 `CMakeLists.txt` 显式 `if(NOT TARGET DevToolPlugin) FATAL_ERROR` 并链接 `DevToolPlugin`（`$<TARGET_RUNTIME_DLLS>` 会自动把 `DevToolPlugin.dll` 拷到构建根和打包目录）。Windows 下链接 `user32/gdi32` 做 BitBlt 截屏，非 Windows 走 `src/platform/WindowCaptureStub.cpp` 只写文本；测试目标 `DevToolPluginTests` / CTest `DevToolPlugin.unit`。

- 用法：`auto dev = std::make_unique<devtool::DevTool>(); dev->configure(cfg);` 后设置三个回调（均可按需给）：`setHotReloadHandler(std::function<bool(std::string&)>)`、`setFeedbackContextProvider(std::function<FeedbackContext()>)`、`setNoticeHandler(std::function<void(const std::string&)>)`；在每帧 `update()` 里调 `dev->update(window, scene)`。
- **插件本身不绑任何游戏逻辑**：F5 只负责监听按键并调用回调；回调抛 `std::exception` 时插件捕获、保留旧现场并 `noticeHandler` 报错。F8 的附近实体来自通用 `collectNearbyNamedEntities(scene, origin, radius, maxCount, excludePrefixes)`（扫描 `ecs::Name`+`Transform3DComp`，用 `TransformSceneUtil::computeLocalToWorldTransform` 算真实世界坐标）。
- **F8 备注流程**：按 F8 立即冻结快照（截图/坐标/区域/附近实例），弹出底部备注输入条并 `SDL_StartTextInput`（支持中文 IME）。`Enter` 保存带备注本条（中文输入法第一次 Enter 是选字，选完再按一次 Enter 才保存）；`Esc` 不丢点、以空备注直接保存本条，并吞掉 Esc 防止触发游戏退出。宿主接入要求：`handleEvent` 里 `if (devTool_->handleEvent(e)) return;`；`update` 里 `blocksGameInput()` 只跳过游戏快捷键段、**不要提前 return 掉 `scene_->update`**（否则输入条文字不刷新）；`fixed_update` 里 `isCapturingText()` 时把移动/油门输入清零。`Config::promptRemarkOnF8=false` 可退回按 F8 直接落盘。
- 配置 `devtool::Config`：`outputDir`（默认 `"feedback"`，相对于进程工作目录）、`hotReloadKey`（默认 F5）、`feedbackKey`（默认 F8）、`nearbyRadius`（默认 8m）、`nearbyMaxCount`（默认 8）、`captureScreenshot`（默认 true，PNG 失败回退 BMP）、`excludeNamePrefixes`（如 cityblock 传 `{"part:", "light:"}` 只留 `prefab:` 根实例）。
- 输出文件：`feedback.txt`（人读单行摘要，可直接复制发给 AI）、`feedback.jsonl`（`gamejson` 序列化单行 JSON，含 `seq/tag/time/image/area/hint/note/yawDeg/pitchDeg/pos/nearby[]`）与 `feedback_NNNN.png`（编号跨启动按 `feedback.txt` 行数续号不覆盖旧图）。注意 **BitBlt 截屏前提是窗口前台未被其它窗口遮挡**（玩的时候按 F8 正符合）。
- 热重载游戏侧正确姿势（参考 `CityApplication::reloadShowcaseFromJson`）：先在临时对象中完成解析+`applyPrefabSceneToBuilding` 静态审计（失败抛异常旧现场不动），成功后再 `prefabRuntime_->unloadBuilding` → 移动替换 `PrefabLibrary`（`std::map` 移动保节点地址，`PlacedPrefab.def` 指针不失效）与摆放向量（注意 `PlacedPrefab` 存 `def` 指针，所以 `InstanceRuntime` 先卸载再换 vector 内存）→ 原地赋值楼栋 `sb = rebuilt`（保持 `lb.data` 地址不变）→ `refreshWalkCollisionCache(true)`。若审计家具碰撞盒要重算，必须从「未加预制体 AABB 的干净楼栋基底」拷贝，避免旧预制体碰撞盒叠加翻倍。

## 7. OpenVisualNovel 复刻（已完成，位于 `games/visualnovel/`）

**目标**：把 `E:\projects\Cpp\OpenVisualNovel`（C++ 宿主 + Lua 剧本的视觉小说框架）复刻为 GameEngineQ 里的独立游戏工程。

**最终架构**：框架/运行时全部 C++；Lua 只负责**在加载期生成纯数据步骤表**（`return { [脚本名] = { ... } }`，`require("helpers")` 的辅助函数也只在加载期返回普通 table，不存闭包）。`VnScriptLoader` 用 `LuaPlugin` 的 `LuaRuntime` 一次性把所有步骤解析成 C++ `vn::VnCommand` 数组，**运行期不再进入 Lua**——因此快照/回滚/存档直接值拷贝纯 C++ `VnState`，没有闭包/协程序列化问题。

**重要设计约束（用户拍板）**：不做精灵直绘（不写立即模式精灵渲染器），所有画面内容（背景、立绘、UI 色块、按钮、文字、对话框、历史列表、悬停预览、离屏缩略图）**统一构造普通 ECS 实体**（`Transform2DComp` + `Drawable2DFlag` + `Enabled`），由 `SdlGpuRenderSystem` 的 `Render2DPass` 渲染。

**进度**：

| 里程碑 | 状态 | 落地位置与要点 |
|---|---|---|
| M0 `plugins/LuaPlugin`（Lua 5.4.2 原生 C API） | ✅ 完成 | `lua54` 静态库链接，无额外 lua.dll；7/7 测试通过 |
| M1 引擎侧 4 项通用能力 | ✅ 完成 | ① 文本换行：`TextLabelComp.wrapWidth`（`TextLabelSystem` 走 `TTF_RenderText_Blended_Wrapped`）；② 精灵/画面：统一 ECS 实体构造，未做直绘，`Render2DPass` 新增 `"uv_rect"`（`glm::vec4`）+ 复用 `2d_tint`（`"frag_params"` 前 4 值 RGBA 乘色含 alpha 透明度），`texture.vert.glsl` uniform 改为 `{mvp, uvRect}`；③ 离屏画布：`SoftRenderSystem(nullptr, 1920, 1080)` 纯离屏渲染临时场景实体存 PNG（`IMG_SavePNG` 返回 `bool` true 为成功）；④ 多轨音频：`AudioPlayer` 改为 BGM 轨 + 16 SFX 池轨 + 兼容轨并缓存 `MIX_Audio` |
| M2 `games/visualnovel` 骨架与统一实体构造 | ✅ 完成 | exe `VisualNovelGame`、测试 `VisualNovelCoreTests`（CTest `VisualNovelGame.unit`）、打包 `VisualNovelGame_Package`；核心在 `src/core/`（`Json`、`VnTypes/StateJson`、`VnCommands`、`VnScriptLoader`、`VnRuntime`），实体构造在 `src/render/VnEntityFactory.*`、`VnResourceStore.*`，界面状态机在 `src/VnUiController.*`，四回调入口 `src/main.cpp` + `VnApplication` |
| M3 界面与剧本推进 | ✅ 完成 | 主菜单（`进入游戏`/`诗词意境演示`/`快速读档`/`退出游戏`，按 `T` 进测试压测剧本）、ADV/NVL 对话框、选项菜单（防穿透，必须选选项）、历史页（右侧列表 + 悬停左侧场景预览 + 滚轮 + 点击行回溯 + 右键返回）、底栏 7 按钮（主菜单/回滚/历史/隐藏对话/自动/跳过/快速存档） |
| M4 存档/历史/动画/剧本迁移与双端验证（含后续 P0/P1 通用化收敛） | ✅ 完成 | JSON 存档 `saves/slot1.json` + 场景缩略图 `saves/slot1.png`（`F7` 快速读档）；8 种动画曲线与预设（含 `float` 循环）；历史快照回滚（含 `chooseOption` 菜单记录不差一句）；依赖插件已扩为 `LuaPlugin` + `SoftRenderPlugin` + `UiPlugin` + `AnimationPlugin`（CMake 全部 `FATAL_ERROR` 硬检查）；按钮/菜单/历史行改用 `UiPlugin` 的 `UiButtonComp`、滚动改用 `UiScrollViewComp`（悬停改色不再重建实体组），缓动曲线复用 `AnimationPlugin` 的 `anim::` 函数；Lua 剧本 5 个文件共 21 个脚本集（`onboot_script`、`start_game_script`、原作主线 8 集、`poetry_demo` 5 个诗词场景 + 结束页、`script1/2/3` 压测 20000 步）；**MSVC 与 MinGW GCC 15 下 CTest 9/9 套件全部通过**，打包版脱离构建目录独立运行实机验证通过 |

**踩过的关键坑（勿再犯）**：

1. **存档读档偏移一句**：`pause` 命令先自增 `nextScriptIndex` 再置 `pausing=true`，所以停在 `pause` 上时 `nextScriptIndex` 已指向下一条 `say`。若在此时把 `pausing=false` 直接续跑就会跳到下一句。`saveToFile` 对非菜单暂停态已把 `toSave.nextScriptIndex` 回退 1 格，读档后 `pausing=false` 重走该 `pause` 精确停回原台词；回归测试断言包含“读档后再 `update()` 仍停原句”。
2. **软渲染不读 `"uv_rect"` 材质键**：CPU 软渲染只看 `mesh` 顶点 UV，因此实体四边形顶点 UV 也按 `srcrect` 算好，保证 GPU 与软渲染结果一致。
3. **Y 方向与旋转**：屏幕逻辑左上 `(lx,ly)` 转世界坐标 `(lx - W/2, H/2 - ly)`；`rotation` 取 `-r`；`rotation` 的 pivot 放在 `Transform2DComp.position`、mesh 顶点写相对 pivot 的偏移。
4. **2D 画面不显示先查相机**：`SdlGpuRenderSystem::draw()` 只有场景里存在 `Camera2DComp` 实体才调用 `Render2DPass`。
5. **引用别名后被 clear 清空**：`handleUiRequest` 曾写 `const std::string& req = runtime->uiRequest; runtime->uiRequest.clear(); if (req == ...)`——`req` 是引用，clear 后 `req` 也变空串，`screen("mainmenu")` 永远进不去、启动画面停在黑屏（无 drawInfos 无 UI 实体）。必须写成 `const std::string req = ...` 值拷贝。已通过 CMake 10 套件全测与打包实机验证（MSVC 下 CTest 共 10 个 `*.unit` 套件 100% 通过，含新增 `UiPlugin.unit`；AnimationPlugin 测试 14 个用例）。

**参照实现**（可直接读）：`E:\projects\Cpp\OpenVisualNovel\build\lua\`
- `render_util.lua`（按 layer/order/id 排序绘制）、`gui.lua`（按钮命中/悬停）、`animation.lua`（fade/slide/rotate/shake/float）、`store_util.lua`（快照存档）
- `screens/{dialogue_screen,gameui_screen,mainmenu_screen,history_screen,screen_callbacks}.lua`
- `vn/script_manager.lua`（脚本表+索引推进+pause/wait/jump）、`vn/scripts/*.lua`（剧本内容）

## 7.5 室内与楼梯搭建规范（cityblock 防“挡路 + 穿模”机制）

主人明确要求：搭建时就要防住“楼梯看着挡路却能穿模”，不能靠物理近似糊弄。当前机制分三层，改户型/加家具/加摆件时必须遵守：

1. **单一几何源（所见即碰撞）**：
   - 楼梯两跑铺满楼梯间两侧内墙之间的净宽（`innerX0=CORR_W+PART_T/2` 到 `innerX1=lw-PART_T/2`）并在中线相接，**不许在两梯段中间或梯段与墙之间留窄沟**（旧设计留沟会导致斜走掉进沟缝、卡进半空台阶）。
   - 踏步做成 **0.30m 厚阶梯盒**（相邻级上下重叠 0.15m 不漏缝，`minY = max(fy, top - 0.30)` 随坡抬升），**不要从本层地面 `fy` 一路填到台阶顶**（旧实心裙边会把上层台阶悬垂到 3.76m 底沿，压到下层 B 跑头部净高只剩 1.65m）。
   - 墙、门楣、家具、踏步、楼梯平台盒**同时**放进 `interiorBoxes`（显示）、`supportBoxes`（支撑）和 `blockers`（水平碰撞）；低于跨步高 `WALK_STEP_UP=0.38`（`resolveWalkerCircle` 用 0.37 阈值）的踏步自然放行，高于跨步高的侧壁自动挡人。楼板 `g0/salRects` 只进 `supportBoxes`。天花吸顶灯盘等不参与碰撞的装饰必须显式登记进 `nonSolidDecorBoxes`。
   - 不再给新楼梯单独填 `ramps`（`stepWalker` 保留 ramps 参数兼容，但当前楼梯靠真实踏步盒直接支撑）。
2. **生成期静态校验（`src/core/InteriorAudit.h/.cpp`，`generateBuilding` 两个返回分支都会调 `assertBuildingStructureValid`，不通过直接抛中文 `std::runtime_error`，不用宏吞错）**：
   - `visual_without_collider`：可见室内实心盒未登记碰撞/支撑。
   - `clearance_blocked`：走廊净区、楼梯门通行区、各内门门口缓冲盒在 `[fy+0.40, fy+2.20]` 高度带被 `blockers` 侵入。加新家具时除了避让门点，还要保证不侵入这些净空盒。
   - `stair_headroom`：沿 A 跑、北平台、B 跑中心线逐点采样，站立面以上 `0.12~1.90m` 内有悬空盒下沿压头（防爬楼撞头/被上层板封死）。
   - `room_path_blocked`（新增）：遍历 `b.roomDoorPtsLocal` 各门口内侧落点到房间中心线段，盒 XZ 收缩 `0.10m` 后做线段相交检测，保证“从门口一定走得进房间中心”。
   - 门洞净空遍历 `b.interiorDoorsLocal`（含楼梯门、走廊门、左右分隔门、R0-R1 门，支持沿 X/沿 Z 两种朝向），不再写死 3 段固定门。
3. **仿真验收（`CityBlockCoreTests`）**：
   - 用真 `stepWalker` 测 1F→顶楼→1F 双向爬楼、1F 与顶层每个房间进出，全程逐帧断言身体在完整半径 `WALKER_RADIUS` 下 **0 视觉穿模**；另有故意斜撞台阶侧壁测试与 `InteriorAudit` 反例自检（故意塞坏盒验证三种问题都能被抓住）。
   - `stepWalker` 内 `resolveWalkerCircle` 迭代 6 次，且在抬脚贴台阶/落地后按最终脚底高度再推挤一次，消除“抬脚后嵌进高一阶侧壁”的单帧穿模。

## 7.6 预制体系统、JSON 场景与交互（cityblock 薄荷楼）

设计原则：**JSON 只放纯数据（外观零件、碰撞开关、灯光、交互参数与文案），所有交互逻辑写在 C++**。JSON 解析器已上移到引擎 core：`engine/src/core/Json.h/.cpp`（命名空间 `gamejson`，`Value` 支持 `isNull/isObject/isArray/contains/get/set/push/asString/asNumber/asInt/asBool/dump/parse`，**没有 `isString()`，判类型用 `v.type == gamejson::Value::Type::String`**）。`games/visualnovel/src/core/Json.h` 只是薄包装（`namespace vnjson = gamejson;`），包装头里 `#include` 必须用相对路径 `../../../../engine/src/core/Json.h`（写 `"core/Json.h"` 会匹配到包装头自己被头保护宏吞掉）。

1. **纯数据层 `games/cityblock/src/core/Prefab.h/.cpp`（不依赖 glm/SDL/ECS，可独立测）**：
   - `PrefabLibrary::loadFromDirectory(dir)`：按文件名排序读 `assets/prefabs/*.json`（`{"prefabs": {"名字": {...}}}` 或顶层映射），同名预制体重复直接抛中文异常。
   - 零件 `parts[]`：`pos`（中心）、`size`（分量 ≥0.0008m）、`color`（`[r,g,b]` 或 `"#RRGGBB"`）、`shape="cylinder"` + `segments`、`yaw`、`pivot`、`id`、`solid`（默认 true，false 不占碰撞）、`unlit`（自发光/灯泡材质）、`faceMask`。**相同非空 `id` 的零件合并成一个可动子实体**（门板+把手、抽斗+拉手），旋转中心取第一个零件 `pivot`（缺省 `pos`）；同一 `id` 内混用 `unlit` 与 lit 直接报错。
   - 灯光 `lights[]`：`{id, offset, color, intensity, range}`，创建带 `PointLightComp` 的子实体（引擎 `collectSceneLightsForCamera` 自动按相机距离优先挑局部光，不超 `kMaxSceneLights` 总槽位）。
   - 交互 `interact`：`prompt`、`promptOff`（`state==1` 时提示）、`state`（默认 0）、`radius`（0.5~8m）、`noteTitle`、`note`、`onUse` 效果数组。`onUse` 效果 `type`：
     - `rotate`：`target` 零件 id，`angleOn`（默认 85）/`angleOff`（默认 0），0.36s smoothstep 补间 `rotation.y`；`collides: true` 时每帧用子实体当前世界位置/角度重算精确 AABB 加入步行碰撞（门叶所见即碰撞）。
     - `move`：`toOn`/`toOff` 相对基准位置偏移，0.30s 补间（抽屉、推拉门）。
     - `light`：`target` 灯光 id，`intensityOn`（-1 用默认强度）/`intensityOff`，`PointLightComp` 强度 + `ecs::Enabled` 同步开关。
     - `color`：`colorOn`/`colorOff` 改该命名零件子实体 `Drawable3DFlag` 材质 `frag_params` 前 4 个 float（材质按实体拷贝，不污染共享材质；用于屏幕切色、灯泡变暗）。
     - `spin`：开关连续旋转（吊扇叶片 `rotation.y` 持续累加）。
     - `note`：弹故事纸条卡（标题+正文+释放鼠标，`E`/`Esc` 合上），文案可被实例覆盖。
     - `sound`：播 `assets/sound/prefab/<sound>`，`soundOff` 在关态播放；`text` 非空时弹旁白 toast。一次性动作（弹琴、合成器、摸猫）用 `sound` + `text` 且不写 `promptOff` 即可不翻转 state。
     - `music`：开 `AudioPlayer::playBgm(..., 0.55f, -1)` 循环播放 `assets/sound/prefab/<music>`、关 `stopBgm()`；离开所在实例 26m 或实例卸载自动停音乐。
     - `togglesState()`：含 `rotate/move/light/color/music/spin` 或非空 `promptOff` 时为真（翻转 state），否则 state 不变执行 onUse（如 `note` 配 `sound`）。所有 `onUse.target` 在加载时校验必须存在本预制体命名零件/灯光 id。
   - 场景 `assets/scenes/*.json`：`name`、`buildingCenter:[cx,cz]`、`roomTitles`（键 `"m:roomIdx"`，`m` **0 起始楼层**，`roomIdx` 为 `roomsLocal` 下标）、`instances` 数组：`prefab`、`floor`（1 起始）、`room`（`roomsLocal` 下标，走廊不传或 -1）、`posMode`（`"room"` 相对房间中心偏移 / `"local"` 建筑规范局部 `lx,lz`）、`pos:[dx,dy,dz]`（dy 为本层地坪以上偏移）、`yaw`（规范局部角度）、`state`、`angleOn`（覆盖 rotate angleOn，用来决定门往哪侧开）、`tint`（实例乘色）、`interact:{prompt,promptOff,noteTitle,note}` 文案覆盖。注意 JSON 字段名是 **`instances`** 不是 `placements`。
   - `applyPrefabSceneToBuilding(b, lib, sc)` 要求 `b.prefabInterior==true` 且 `buildingCenter` 匹配（±0.05m）：把每个 `solid` 零件的世界 AABB 加进 `b.blockers`、`b.supportBoxes`、`b.furnitureBoxes`（不进 `interiorBoxes`，视觉由 ECS 画不重复），检查房间归属越界（>0.06m 容差）、跨实例 solid 碰撞盒互穿（三轴均 >0.06m，收集全部错误一次抛）、最后调 `assertBuildingStructureValid(b)`（门洞净空 + `room_path_blocked` + 净高 + 可见/碰撞一致）。**其它 157 栋非预制体楼仍走原程序化家具**，不受影响。

2. **ECS 运行时 `src/world/PrefabRuntime.h/.cpp`（严格遵守立即创建/销毁、不攒延迟队列）**：
   - `spawnBuilding(uid, placements)` 只登记轻量运行时状态（`state` 常驻）；`update(dt, listenerX, listenerY, listenerZ)` 里按 **XZ 距离 < 20m 且 `|listenerY - floorBaseY| < 1.95m`** 判断：需要时立即 `ecs::createEntity` 组装层级（root + 静态合批网格 + 各命名零件子实体 + 灯光实体），超距立即 `ecs::destroyEntity` 销毁全部 `ownedEntities` 但**保留 `inst.state`**，再次生成时按 `state` 对齐姿态/灯光（`snap=true` 不重复播音效）。全部动态创建/销毁，每帧 draw call 少、无全楼常驻网格。
   - 找交互目标 `findBestTarget`：用 `PlacedPrefab.worldFocusX/Z`（**零件包围盒中心的地面投影**，门是门扇中心而不是铰链）算距离与朝向点积；排除侧后方非贴身目标（`dot<0.05 且 dist>0.85` 跳过），`score = dist - dot*0.65` 取最小。这防住了“身后吸顶灯抢走正对房门的 E”。动态碰撞由 `CityApplication::stepWalk` 把门叶 `colliderParts` 实时 AABB 合并进 `walkMergedBlockers_` 传给 `stepWalker`。

3. **薄荷楼（`games/cityblock`）**：
   - 位置：钟楼喷泉广场街区 `(-56,-56)` East 排第二个槽位，中心 `(-24, -45.5)`，`iw=16.5, id=20, lw=8.4, rot=3, 4 层`，20 间房。`BuildingSpec/BuildingInstance` 加 `prefabInterior=true` 时跳过 `placeFurnitureForRoom` 和随机环门，房间 `lampPoints` 不进公共点光池（避免和预制体灯重复叠加），保留走廊灯；内门门洞汇总进 `interiorDoorsLocal`，门口落点进 `roomDoorPtsLocal`。
   - 房间矩形（`k=2`）：`room 0` = L0 `(2.8, 8.8, 8.4, 14.4)`，`room 1` = L1 `(2.8, 14.4, 8.4, 20.0)`，`room 2` = R0 `(8.4, 0, 16.5, 8.8)`，`room 3` = R1 `(8.4, 8.8, 16.5, 14.4)`，`room 4` = R2 `(8.4, 14.4, 16.5, 20)`。每层 6 扇门（楼梯门 `x=2.8,z=7.7` 常开、走廊门 `(2.8,11.6)/(2.8,17.2)`、分隔门 `(8.4,11.6)/(8.4,17.2)`、R1↔R0 门 `(12.45,8.8)`），全部 `door_interior` 预制体实现（含铰链 pivot、angleOn、碰撞盒）。
   - 资产重生成：`python games/cityblock/tools/gen_showcase_assets.py`（生成 116 个预制体 JSON、1 个场景 JSON 共 269 个实例，并会写出音效外的所有室内 JSON）。**改了 JSON 只重跑生成器不会触发 `POST_BUILD copy_directory`**，若 C++ 没重链要手动 `cmake -E copy_directory games/cityblock/assets <构建目录>/assets` 同步后再运行。音效 wav 在 `assets/sound/prefab/`（7 个静态文件，由 `AudioPlayer` 自管缓存；`CityApplication` 程序化贴图仍在 `ownedSurfaces_` 手动释放，`PrefabRuntime` 不拥有贴图 surface）。
   - 键位与找楼：`E` 交互（读纸条时合上纸条）、`B` 传送到薄荷楼正门外 6m 街面正对门脸、`Esc` 关纸条 → 释放鼠标 → 退出。薄荷楼正门上方的「薄荷楼」发光牌匾为不透明底板文字贴图（`TTF_RenderText_Blended` 画到不透明底板，规避 3D 无 alpha 混合），文字/底板/转换后 RGBA surface 中仅最终 surface `trackSurface` 交 `ownedSurfaces_` 手动释放，其余立即销毁；`B` 落点朝向走廊，楼外 16m 内标题显示「薄荷楼 · 正门」，小地图画绿金专属标记（图外贴边指示方向）并在地图下方放图例；`generateCuratedTown` 清掉正门前方 `wx∈[-15.5,-0.5], |wz+38.65|<4.8` 的 `trees`/`props` 形成门前小广场防行道树挡门牌。HUD 在楼内把左上角标题换成 `薄荷楼 · <房间故事名>`（`updateInteractAndRoomStoryHud` 写入 `curRoomStoryTitle_`，由 `updateHud` 统一应用，避免被覆盖），走廊显示 `薄荷楼 · 公共走廊`；toast 用底部居中自适应宽度条（y=556，不与左上任务面板/小地图/交互提示重叠）。

- **音频退出顺序（防退出时 0xC0000005 与 SDL_LockMutex_srw 断言）**：`AudioPlayer` 是静态单例，析构默认拖到进程退出阶段（在 `SDL_Quit()` 之后），此时直接 `MIX_DestroyMixer` 会访问已销毁的 SDL 音频互斥锁。已提供幂等 `AudioPlayer::shutdown()`（销毁轨道→销毁缓存 MIX_Audio→销毁 mixer→按计数 `MIX_Quit()`），`~AudioPlayer()` 也委托它；宿主必须在 `SDL_Quit()` 之前显式调用（`CityApplication::~CityApplication`、`VnApplication::~VnApplication` 均已调用）。角色等大 OBJ 网格在 `loadShowcaseCharacters` 用 `mesh.setPackedVertices` 代替 `vector<std::any>`，避免逐顶点堆分配。

4. **Debug 启动卡死教训（引擎与游戏通用）**：
   - 症状：MSVC Debug 调试模式启动后窗口一直卡住/白屏（`IsHungAppWindow=1`），运行模式正常。原因：SDL3 回调模式下 `init()`（即 `SDL_AppInit`）里同步跑重活 **6.49s 不泵 Win32 消息**，系统判无响应；挂调试器进一步放大。
   - 根因分项：程序化天空/墙贴图内层循环 12M 次 `exp` + `glm::vec3` 非内联运算（2.84s）；158 栋室内网格全量预建且 `vector<std::any>` 深拷贝（1.76s）；`scene->start` 等。
   - 修法：① 阶段之间 `SDL_PumpEvents()` 并打 `[CityBlock][Init]` 计时日志、窗口标题提示加载中；② 高斯天空改 1D 可分离因子 + 颜色 LUT 直写像素，其它贴图同样 LUT 直写；③ 室内网格按距离懒创建/超距 `destroyEntity`；④ `LoadedBuilding.data` 存指针而非深拷贝整栋数据；⑤ 大网格用 packed 顶点通道一次上传。修后 Debug `init()` 累计 **约 2.1~3.0s**，`IsHungAppWindow` 采样 0 次，进楼稳定 60 FPS（按需生成约 480 实体，同屏预制体实例约 15~40 个）。
   - 室内灯光不溢出经验：引擎无阴影贴图，两盏平行光（暖阳 1.05 + 蓝补光 0.46）会穿过屋顶照进室内，再叠点光很容易让墙面蓝通道先饱和发黄绿、或 `64×64` 高对比噪声贴图平铺出方格。当前做法：墙面 `plasterTex` 用极低对比颗粒（247~255）且 `p0≈0.33`，预制体家具用 `nullptr` 贴图（纯白）+ `p0≈0.48` 让零件顶点色干净呈现，灯具主光 `intensity` 0.65~0.85、range 4.4~8.5。

## 8. AI 操作规程（这台机器上）

- **通道**：优先 `POST /exec`（`shell: powershell`），工作目录显式 `cd`；`/file/*` 的路径白名单与 `/exec` 不一致，遇到 `PermissionError` 就换 `/exec`。
- **输出**：每条命令开头加 `[Console]::OutputEncoding=[System.Text.Encoding]::UTF8`，否则中文乱码。
- **改文件**：局部替换（读 → 替换 → 写），不要整文件重写；写文件用 UTF-8 无 BOM。大段代码走 `/file/write` 的 JSON body 容易失败。
- **退出码不可信**：PowerShell 会把 native stderr 记成 `NativeCommandError`，`exit_code=1` 也可能实际成功 → 以输出里的 `Configuring done` / `Built target` / `tests passed` 为准。
- **CLion MCP 别指望构建**：本机只 `check` / `list_directory_tree` 可用；`build_project`、`get_project_modules`、`inspect_schema` 均报 `Tool not found`。构建直接用上面的 cmake 命令。
- **汇报节奏**：每完成一个可验证节点就汇报（编译通过 / 测试通过 / 具体报错），不要一口气跑到底。

## 9. 不要做的事

- 不要在依赖缺失时强行全量构建（会 `FATAL_ERROR` 并清空临时目录，重试成本高）。
- 不要改 `package/`、`Binaries/`、`cmake-build-*/` 里的产物。
- 不要把具体游戏内容硬编码进 `engine/`（引擎只放通用能力，游戏内容放 `games/`）。
- 不要用 `file_operations` 的 `mount/wd_*` 路径指向本机磁盘（那是坚果云 WebDAV，不是 `E:\`）。
