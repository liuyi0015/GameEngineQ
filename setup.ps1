[CmdletBinding()]
param(
    [string]$GitPath = $env:GAMEENGINE_GIT_PATH
)

Set-StrictMode -Version Latest
$ErrorActionPreference = 'Stop'

if ([string]::IsNullOrWhiteSpace($GitPath)) {
    $gitPath = 'git'
} else {
    if (-not (Test-Path -LiteralPath $GitPath -PathType Leaf)) {
        throw "Git path does not exist: $GitPath"
    }
    $gitPath = (Resolve-Path -LiteralPath $GitPath).ProviderPath
}

$thirdPartyDir = Join-Path $PSScriptRoot 'engine/thirdparty'
New-Item -ItemType Directory -Path $thirdPartyDir -Force | Out-Null

$dependencies = @(
    @{ Name = 'box3d'; Repository = 'https://github.com/erincatto/box3d.git'; Branch = 'v0.1.0' }
    @{ Name = 'box2d'; Repository = 'https://github.com/erincatto/box2d.git'; Branch = 'v3.1.1' }
    @{ Name = 'SDL'; Repository = 'https://github.com/libsdl-org/SDL.git'; Branch = 'release-3.4.0' }
    @{ Name = 'SDL_ttf'; Repository = 'https://github.com/libsdl-org/SDL_ttf.git'; Branch = 'release-3.2.2' }
    @{ Name = 'SDL_image'; Repository = 'https://github.com/libsdl-org/SDL_image.git'; Branch = 'release-3.2.6' }
    @{ Name = 'SDL_mixer'; Repository = 'https://github.com/libsdl-org/SDL_mixer.git'; Branch = 'release-3.2.4' }
    @{ Name = 'glm'; Repository = 'https://github.com/g-truc/glm.git'; Branch = $null }
    @{ Name = 'tinyobjloader'; Repository = 'https://github.com/tinyobjloader/tinyobjloader.git'; Branch = 'release' }
)

foreach ($dependency in $dependencies) {
    $destination = Join-Path $thirdPartyDir $dependency.Name
    $dependencyCmakePath = Join-Path $destination 'CMakeLists.txt'

    if (-not (Test-Path $destination -PathType Container)) {
        Write-Host "Cloning $($dependency.Name)..."
        $cloneArguments = @('clone', '--depth', '1')
        if ($dependency.Branch) {
            $cloneArguments += @('--branch', $dependency.Branch)
        }
        $cloneArguments += @('--', $dependency.Repository, $destination)

        & $gitPath @cloneArguments
        if ($LASTEXITCODE -ne 0) {
            throw "Failed to clone $($dependency.Name); exit code $LASTEXITCODE."
        }
    } elseif (-not (Test-Path (Join-Path $destination '.git'))) {
        if (Test-Path $dependencyCmakePath -PathType Leaf) {
            Write-Host "Using local dependency: $($dependency.Name)"
            continue
        }
        throw "Incomplete dependency directory: $destination. Fix or remove it and rerun setup.ps1."
    }

    $submoduleArguments = @('-C', $destination, 'submodule', 'update', '--init', '--depth', '1', '--jobs', '4')
    $retryArguments = @('-C', $destination, 'submodule', 'update', '--init')
    if ($dependency.Name -ne 'SDL_image') {
        $submoduleArguments += '--recursive'
        $retryArguments += '--recursive'
    }

    & $gitPath @submoduleArguments
    if ($LASTEXITCODE -ne 0) {
        Write-Host "Retrying $($dependency.Name) submodules without shallow cloning..."
        & $gitPath @retryArguments
        if ($LASTEXITCODE -ne 0) {
            throw "Failed to initialize $($dependency.Name) submodules; exit code $LASTEXITCODE. Rerun setup.ps1 to resume."
        }
    }
}

Write-Host 'Dependency setup complete.'
