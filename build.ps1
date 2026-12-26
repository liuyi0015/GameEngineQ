[CmdletBinding()]
param(
    [string]$BuildDir = 'cmake-build',
    [string]$Target = '',
    [switch]$Clean,

    [string]$CMakePath = $env:GAMEENGINE_CMAKE_PATH,
    [string]$NinjaPath = $env:GAMEENGINE_NINJA_PATH,
    [string]$CCompilerPath = $env:GAMEENGINE_C_COMPILER_PATH,
    [string]$CXXCompilerPath = $env:GAMEENGINE_CXX_COMPILER_PATH
)

Set-StrictMode -Version Latest
$ErrorActionPreference = 'Stop'

function Get-ToolCommand {
    param(
        [string]$Value,
        [string]$DefaultCommand
    )

    if ([string]::IsNullOrWhiteSpace($Value)) {
        return $DefaultCommand
    }
    if ([IO.Path]::IsPathRooted($Value) -or $Value.Contains('/') -or $Value.Contains('\')) {
        if (-not (Test-Path -LiteralPath $Value -PathType Leaf)) {
            throw "Tool path does not exist: $Value"
        }
        return (Resolve-Path -LiteralPath $Value).ProviderPath
    }
    return $Value
}

$cmakeCommand = Get-ToolCommand -Value $CMakePath -DefaultCommand 'cmake'

if ([IO.Path]::IsPathRooted($BuildDir)) {
    $buildDirectory = $BuildDir
} else {
    $buildDirectory = Join-Path $PSScriptRoot $BuildDir
}

$cachePath = Join-Path $buildDirectory 'CMakeCache.txt'
$cmakeArguments = @(
    '-S', $PSScriptRoot,
    '-B', $buildDirectory,
    '-G', 'Ninja',
    '-DCMAKE_BUILD_TYPE=Debug',
    '-DBUILD_SHARED_LIBS=ON',
    '-DSDLIMAGE_AVIF=OFF'
)

if (-not (Test-Path $cachePath -PathType Leaf)) {
    if (-not [string]::IsNullOrWhiteSpace($NinjaPath)) {
        $ninjaCommand = Get-ToolCommand -Value $NinjaPath -DefaultCommand 'ninja'
        $cmakeArguments += "-DCMAKE_MAKE_PROGRAM=$ninjaCommand"
    }
    if (-not [string]::IsNullOrWhiteSpace($CCompilerPath)) {
        $cCompilerCommand = Get-ToolCommand -Value $CCompilerPath -DefaultCommand 'gcc'
        $cmakeArguments += "-DCMAKE_C_COMPILER=$cCompilerCommand"
    }
    if (-not [string]::IsNullOrWhiteSpace($CXXCompilerPath)) {
        $cxxCompilerCommand = Get-ToolCommand -Value $CXXCompilerPath -DefaultCommand 'c++'
        $cmakeArguments += "-DCMAKE_CXX_COMPILER=$cxxCompilerCommand"
    }
}

& $cmakeCommand @cmakeArguments
if ($LASTEXITCODE -ne 0) {
    throw "CMake configuration failed with exit code $LASTEXITCODE."
}

$buildArguments = @('--build', $buildDirectory, '--parallel')
if ($Clean) {
    $buildArguments += '--clean-first'
}
if ($Target) {
    $buildArguments += @('--target', $Target)
}

& $cmakeCommand @buildArguments
if ($LASTEXITCODE -ne 0) {
    throw "Build failed with exit code $LASTEXITCODE."
}

$executablePath = Join-Path $buildDirectory 'demo/GameEngineQDemo.exe'
if (Test-Path $executablePath -PathType Leaf) {
    Write-Host "Build complete: $executablePath"
} else {
    Write-Host "Build complete: $buildDirectory"
}
