# **使用了AI生成代码**

## 构建项目

### 环境要求
- Windows11操作系统
- Git
- CMake 4.0 或更高版本
- Ninja
- 支持 C++20 的编译器（如 MinGW GCC 或 MSVC）

请确保 Git、CMake、Ninja 和编译器已加入 PATH。

### 编译

在项目根目录执行：

```powershell
./build.ps1
```

`build.ps1` 用于配置 CMake 并编译项目（首次配置会自动拉取缺失的第三方依赖），后续修改代码后重复执行即可。

### 运行测试

编译测试程序：

```powershell
./build.ps1 -Target GameEngineQTests
```

运行全部单元测试：

```powershell
ctest --test-dir cmake-build --output-on-failure
```

测试位于 `tests/`，按被测模块分目录。新增 `.cpp` 文件后重新构建即可，不需要手动登记源文件。
测试默认不打开窗口，也不依赖 GPU、音频设备或外部测试框架。

默认构建目录为 `cmake-build`，可执行文件位于：

```text
cmake-build/GameEngineQDemo.exe
```

工具未加入 PATH 时，可以通过参数指定，如：

```powershell
./build.ps1 -CMakePath "C:\tools\cmake\bin\cmake.exe"
```

其他可选参数包括 `-NinjaPath`、`-CCompilerPath`、`-CXXCompilerPath` 和 `-BuildDir`。

---

## 引擎使用指南与开发约定

完整的引擎用法速查（主循环四回调、ECS、System 生命周期与所有权、2D/3D 材质与管线键、输入与事件总线、各插件最小示例、新建独立游戏工程的标准流程）已整理在 **[`AGENTS.md`](./AGENTS.md) 第 6 节「引擎使用指南」**。

现成参考工程：

- `demo/`：4 个示例场景（按 `1`/`2`/`3`/`4` 切换）：
  - `1`：2D 贴图 + GIF 帧动画（`AnimationPlugin` 的 `FrameTimeline`）+ TTF 文字 surface
  - `2`：3D OBJ 兔子 + 大理石/地砖贴图 + 平行光/彩色点光源多光源（`3d_tex_blinn_phong` / `3d_tex_lambert`）
  - `3`：3D 物理试验场（`Physics3DPlugin` 弹力球发射砸积木塔，`空格`/左键发射、`R` 重建）
  - `4`：CPU 光线追踪画廊（`RayTracePlugin`，软阴影/镜面反射/玻璃折射/AO，移动相机实时重渲，按 `P` 导出 1280×960 高清 PNG）
- `games/tetris/`：标准独立游戏工程骨架（自己的 `main.cpp` 四回调、`XxxApplication` + `SceneManager` 场景管理、`CMakeLists.txt` 显式声明依赖并调用 `gameengine_dev_runtime` / `gameengine_package`、纯逻辑核心单测）。
- `games/visualnovel/`：OpenVisualNovel 复刻版视觉小说（exe 目标 `VisualNovelGame`）：C++ 纯运行时推进 `VnState` 快照，Lua 仅在加载期生成纯数据剧本步骤表（`assets/scripts/`）；所有画面元素统一构造 ECS 实体渲染。支持 ADV/NVL 对话、分支菜单、回滚与历史悬停场景预览、动画、快速存读档（`F7` 读档，产物在 `saves/slot1.json` 与 `saves/slot1.png` 缩略图）及诗词意境演示。单测目标 `VisualNovelCoreTests`（CTest `VisualNovelGame.unit`），打包目标 `VisualNovelGame_Package`（输出 `package/<编译器ID>/VisualNovelGame`）。
- `games/cityblock/`：3D 手工固定大城区「夕坂」快递驾驶+步行探索游戏（exe 目标 `CityBlockGame`，仅链接 `GameEngineQ`、`Physics3DPlugin` 与 `ModelPlugin`）：固定世界边界约 `±228m`（外环路中心在 `±224`、路间距 `112m`），`src/core/TownPlan.cpp` 手工搭建 **4×4 = 16 个主题街区、158 栋**不同立面/屋顶/层数/配色的楼（7 种 `FacadeStyle`：人字坡洋房、阳台公寓、玻璃横带写字楼、骑楼商店、转角圆塔楼、工业大窗工坊、庭院茶室亭；每侧街墙线统一在街区中心外 `32m`，任意两楼轮廓间距 ≥ 2.93m，中央 3.7m 小巷直通带草坪/花床/喷泉的 44m 内院）。建筑外观一次性合并为路面/人行道/实体立面/自发光 4 个静态大网格，室内网格与碰撞按 25 个纯空间分桶管理（室内网格距相机 `54m` 内激活），无随机流式加载。每栋楼仍保留真实门洞、走廊、多房间与双跑楼梯（2~8 层可爬楼梯）；外环外有种满秋色树的防护林带收边，天空墙高 1900m（`1024×2048` 晚霞贴图按世界高度折算 UV，地平线精确等于雾色，抬头看不到天顶上沿）。支持载具 `V` 四档视角（追尾/车头/高位俯瞰/全城鸟瞰）、第一人称下车步行、上下车、室内点光源池、小地图、快递取送任务、可撞飞纸箱/垃圾桶，以及二次元角色展示。纯逻辑单测目标 `CityBlockCoreTests`（CTest `CityBlock.core`），打包目标 `CityBlockGame_Package`。

### 一个最小可编译的游戏工程 CMakeLists 要点

游戏自己的 `CMakeLists.txt` 显式写依赖目标与链接，不依赖隐藏全局变量；插件没加进根 `CMakeLists.txt` 时直接 `FATAL_ERROR`：

```cmake
add_executable(MyGame src/main.cpp src/MyApplication.cpp)
target_link_libraries(MyGame PRIVATE GameEngineQ AnimationPlugin ModelPlugin)

# 开发期：exe 输出到构建根目录，并同步 DLL、着色器与 assets（运行目录设为构建根目录即可）
gameengine_dev_runtime(MyGame "${CMAKE_CURRENT_SOURCE_DIR}/assets")
# 打包：生成非默认构建的 MyGame_Package 目标，输出到 package/<编译器ID>/MyGame
gameengine_package(MyGame "${CMAKE_CURRENT_SOURCE_DIR}/assets")
```

然后在根 `CMakeLists.txt` 手动加一行 `add_subdirectory(games/mygame)` 并重新 configure 即可。

#### visualnovel 构建与运行

```powershell
cmake --build <构建目录> --target VisualNovelGame
ctest --test-dir <构建目录> -R VisualNovelGame.unit --output-on-failure
# 打包版：
cmake --build <构建目录> --target VisualNovelGame_Package
```

运行时工作目录需含 `assets/`（`gameengine_dev_runtime` 已把 exe 放到构建根目录）。依赖根 `CMakeLists.txt` 已登记 `plugins/LuaPlugin`、`plugins/SoftRenderPlugin`、`plugins/UiPlugin`、`plugins/AnimationPlugin` 与 `games/visualnovel`。

#### cityblock 构建与运行

```powershell
cmake --build <构建目录> --target CityBlockGame
ctest --test-dir <构建目录> -R CityBlock.core --output-on-failure
# 打包版：
cmake --build <构建目录> --target CityBlockGame_Package
```

运行时工作目录设为构建根目录（exe 与 `assets/` 已同级）。依赖根 `CMakeLists.txt` 登记 `plugins/Physics3DPlugin`、`plugins/ModelPlugin` 与 `games/cityblock`（不需要 Lua/Ui 等插件）。操控：
- 驾驶：`W/↑` 油门、`S/↓` 刹车倒车、`A D/←→` 转向、`Space` 手刹、`V` 循环切换追尾/车头/高位俯瞰/全城鸟瞰视角、鼠标滚轮调追尾距离、`F` 下车（车速过快会先提示刹停）、`R` 复位到最近马路。
- 步行：`WASD` 移动、`←→` 转向（或**鼠标左键点画面**锁定鼠标视角，`Esc` 只释放鼠标不退出；下车默认不锁鼠标）、`Shift` 奔跑、`Space` 跳跃、`F` 上车（靠近车 4.8m 内）、`T` 传送回自己车旁。
- 角色预览与通用：`G` 开关角色近景环绕相机（`←→` 环绕、`↑↓` 远近）、`C` 下车并站到主角色身旁、`H` 开关说明卡、`Esc`（未锁鼠标时）干净退出。
- 调试信息：右上角实时调试面板显示 FPS/帧耗时、场景存活实体总数、启用的 3D 网格数与 2D 精灵数、启用三角形数估算与楼栋数（`F3` 开关面板）；控制台启动即打印一次 `[CityBlock]` 统计并每秒打印一次（已 `fflush`），按 `P` 立即打印一次完整统计。自动化测试可设环境变量 `CITY_TELEMETRY=<csv路径>` 让游戏按约 0.12s 输出玩家位置/朝向/所在楼层。

角色资源：`assets/model/anime_girl.obj/.mtl` + 贴图（由 Tripo API 生成 GLB 后经脚本转为米制 OBJ，身高 1.62m、脚底 `y=0`、本地 `+X` 为正面），游戏运行期通过 `ModelPlugin` 的 `loadObjModel` + `splitModelByMaterial` 加载为 `Vertex3D` 网格，配 `3d_tex_lambert_fog` 管线与城市共享光照/雾；贴图 `SDL_Surface` 登记在 `ownedSurfaces_` 由本文件析构手动释放。