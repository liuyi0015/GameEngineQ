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

运行时工作目录设为构建根目录（exe 与 `assets/` 已同级）。依赖根 `CMakeLists.txt` 登记 `plugins/Physics3DPlugin`、`plugins/ModelPlugin`、`plugins/DevToolPlugin` 与 `games/cityblock`（不需要 Lua/Ui 等插件）。操控：
- 驾驶：`W/↑` 油门、`S/↓` 刹车倒车、`A D/←→` 转向、`Space` 手刹、`V` 循环切换追尾/车头/高位俯瞰/全城鸟瞰视角、鼠标滚轮调追尾距离、`F` 下车（车速过快会先提示刹停）、`R` 复位到最近马路。
- 步行：`WASD` 移动、`←→` 转向（或**鼠标左键点画面**锁定鼠标视角，`Esc` 只释放鼠标不退出；下车默认不锁鼠标）、`Shift` 奔跑、`Space` 跳跃、`F` 上车（靠近车 4.8m 内）、`T` 传送回自己车旁、`E` 与门/家具/信件交互、`B` 直达薄荷楼正门。
- 角色预览与通用：`G` 开关角色近景环绕相机（`←→` 环绕、`↑↓` 远近）、`C` 下车并站到主角色身旁、`H` 开关说明卡、`Esc`（未锁鼠标时）干净退出。
- 手搓调场景辅助（`DevToolPlugin`）：**`F5`** 热重读 `assets/prefabs/*.json` 与 `assets/scenes/mint_house.json` 并立即重摆（先在干净基底跑静态审计，JSON 写错会弹错误提示且保留原场景不崩，修好后按 F5 即可恢复；不用重编译、不用重进游戏）。**`F8`** 打点反馈：在当前进程工作目录 `feedback/` 下保存 `feedback_NNNN.png` 窗口截图，并向 `feedback.txt`（可直接复制发人的一行摘要）与 `feedback.jsonl`（含精确坐标、朝向、当前房间/提示、半径 8m 内最近 8 个 `prefab:` 实例 ID 和距离）追加一条记录，编号跨启动续号。给 AI 报 bug 只要按 F8 后说一句“第 N 个点哪里不对”即可。
- 调试信息：右上角实时调试面板显示 FPS/帧耗时、场景存活实体总数、启用的 3D 网格数与 2D 精灵数、启用三角形数估算与楼栋数（`F3` 开关面板）；控制台启动即打印一次 `[CityBlock]` 统计并每秒打印一次（已 `fflush`），按 `P` 立即打印一次完整统计。自动化测试可设环境变量 `CITY_TELEMETRY=<csv路径>` 让游戏按约 0.12s 输出玩家位置/朝向/所在楼层。

**薄荷楼（预制体 + JSON 场景精细样板间）**：
- **位置与进入**：钟楼喷泉广场街区东侧（楼中心 `(-24, -45.5)`），或游戏内任何位置直接按 **`B`** 传送到薄荷楼正门外 6m 街面。正门上挂发光「薄荷楼」牌匾、正门前清出无树小广场，左上标题在楼外显示「薄荷楼 · 正门」、入楼显示「公共走廊」或房间故事名；左下小地图画绿金专属标记（不在图内时贴边指示方向）并配图例。4 层共 **20 个独立故事房间**（1F 晚风便利店/房东收发小站/松风茶室/白昼咖啡馆/青葵花房；2F 雨夜漫画家/独立游戏开发屋/胶片暗房客厅/乐队排练大套间/猫与调色盘客厅；3F 夜班护士单人房/考研自习室/老夫妇木工坊/旅行摄影师地图客厅/香草花园厨房；4F 儿童星空帐篷房/复古 CRT 游戏收藏室/手作拼布坊/阁楼观星室/顶楼舞厅钢琴室）。
- **可交互内容（按 `E`）**：推门/带门（门叶真实旋转碰撞，关门挡人、开门通行）；顶灯/吊灯/纸灯笼/台灯/落地灯/暗房红灯/电暖气/霓虹/串灯开关；衣柜对开门、抽屉拉出、冰箱开门；电脑/CRT 电视切屏；收音机与黑胶唱机放音乐（走远自动停）；钢琴与合成器弹奏和弦旋律；摸猫、地球仪转动、吊扇开关；读 30+ 封便签/信件/请柬（`E`/`Esc` 合上）。默认有几扇门故意关着（如 1F 房东收发室、2F 漫画家房、3F 厨房门），按 `E` 推开即可。
- **数据与逻辑分离**：预制体在 `assets/prefabs/01~07_*.json`（116 个），场景在 `assets/scenes/mint_house.json`（269 个实例、20 条 `roomTitles`）；JSON 只放纯数据，补间、碰撞、灯光、音效、纸条逻辑全在 C++（`src/core/Prefab.cpp` 与 `src/world/PrefabRuntime.cpp` 按距离与同层立即创建/销毁实体并保留状态）。引擎 JSON 解析器位于 `engine/src/core/Json.h`（`gamejson` 命名空间），可跨游戏/插件复用。重生成运行 `python games/cityblock/tools/gen_showcase_assets.py`（只改 JSON 未重链时需手动同步 `assets/` 到构建目录）。
- **搭建校验与性能**：摆放自动纳入 `solid` 世界 AABB 并跑 `InteriorAudit`（越界、互穿、门洞净空、门口到房间中心通路、楼梯净高等，不合格抛中文异常）。单测覆盖 24 扇门与全楼楼梯实走；Debug 启动已优化到约 2~3s 不假死（MinGW 实测约 1.7s），楼内约 60 FPS。音频在退出前由 `AudioPlayer::shutdown()` 显式释放，保证正常退出码 0。
- **打包**：`CityBlockGame_Package` 输出到 `package/MSVC/CityBlockGame/`，包含全部 `assets/prefabs/`、`assets/scenes/`、`assets/sound/prefab/` 与着色器。

角色资源：`assets/model/anime_girl.obj/.mtl` + 贴图（由 Tripo API 生成 GLB 后经脚本转为米制 OBJ，身高 1.62m、脚底 `y=0`、本地 `+X` 为正面），游戏运行期通过 `ModelPlugin` 的 `loadObjModel` + `splitModelByMaterial` 加载为 `Vertex3D` 网格，配 `3d_tex_lambert_fog` 管线与城市共享光照/雾；贴图 `SDL_Surface` 登记在 `ownedSurfaces_` 由本文件析构手动释放。