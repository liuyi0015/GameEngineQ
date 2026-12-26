# **使用了AI生成代码**

主工程是使用引擎库的示例
## 构建项目

### 环境要求
- Windows11操作系统
- Git
- CMake 4.0 或更高版本
- Ninja
- 支持 C++20 的编译器（如 MinGW GCC 或 MSVC）

请确保 Git、CMake、Ninja 和编译器已加入 PATH。

### 第三方依赖（模块本地缓存）

第三方源码缓存放在引擎模块自己的 `engine/thirdparty/` 目录（构建中间产物才放在各构建目录的 `_deps/`），由 CMake 统一挂载，无需单独下载脚本：

- **优先复用本地缓存**：`engine/thirdparty/<库>` 已有源码时直接原地使用，不联网、不改动它的 git 仓库，多个构建目录共享同一份缓存。
- **支持自带依赖接入**：直接把包含 `CMakeLists.txt` 的第三方源码目录放进 `engine/thirdparty/`（解压目录、拷贝源码均可，不要求带 `.git`），CMake 会自动识别并优先使用。
- **缺失才自动补齐**：只有当对应目录不存在时才浅克隆指定 tag（`glm`、`tinyobjloader` 为 `master`、`release` 分支）到临时目录，连子模块一并拉取成功后整体移入 `engine/thirdparty/`；失败会自动清理临时目录、不留半成品。自动补齐需要本机 `git` 且能访问 GitHub；若手动放好了自带源码，则没有 `git` 也能配置。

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
cmake-build/demo/GameEngineQDemo.exe
```

工具未加入 PATH 时，可以通过参数指定，如：

```powershell
./build.ps1 -CMakePath "C:\tools\cmake\bin\cmake.exe"
```

其他可选参数包括 `-NinjaPath`、`-CCompilerPath`、`-CXXCompilerPath` 和 `-BuildDir`。
