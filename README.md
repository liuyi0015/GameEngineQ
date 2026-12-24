# *使用了AI生成*

## 构建项目

### 环境要求

- Git
- CMake 4.0 或更高版本
- Ninja
- 支持 C++20 的编译器（如 MinGW GCC 或 MSVC）

请确保 Git、CMake、Ninja 和编译器已加入 PATH。

### 下载第三方库
```powershell
./setup.ps1
```
### 编译

在项目根目录执行：

```powershell
./build.ps1
```

`setup.ps1` 用于下载和初始化第三方依赖，通常只需运行一次。
`build.ps1` 用于配置 CMake 并编译项目，后续修改代码后重复执行即可。

默认构建目录为 `cmake-build`，可执行文件位于：

```text
cmake-build/GameEngineQDemo.exe
```

工具未加入 PATH 时，可以通过参数指定，如：

```powershell
./build.ps1 -CMakePath "C:\tools\cmake\bin\cmake.exe"
```

其他可选参数包括 `-NinjaPath`、`-CCompilerPath`、`-CXXCompilerPath` 和 `-BuildDir`。
