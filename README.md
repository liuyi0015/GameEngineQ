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
