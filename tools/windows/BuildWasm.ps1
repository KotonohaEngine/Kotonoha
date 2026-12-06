#requires -Version 5.1
<#
.SYNOPSIS
    PowerShell driver for Kotonoha's WebAssembly (Emscripten + vcpkg) builds on Windows.

.DESCRIPTION
    Configures and builds Kotonoha for WebAssembly using the checked-in CMake
    preset (`wasm-vcpkg` by default, Ninja single-config) and the official
    Emscripten SDK (emsdk). Because Ninja uses a single build directory per
    preset, you select one build type (Release or Debug) per run.
    Environment-neutral: uses cmake/VCPKG_ROOT/EMSDK from the environment, with
    standard Visual Studio / E:\emsdk / C:\emsdk fallbacks. Does not depend on MSYS2.

.EXAMPLE
    powershell -ExecutionPolicy Bypass -File tools\windows\BuildWasm.ps1 -Configuration Release
    powershell -ExecutionPolicy Bypass -File tools\windows\BuildWasm.ps1 -Configuration Debug -Target Kotonoha
    powershell -ExecutionPolicy Bypass -File tools\windows\BuildWasm.ps1 -ConfigureOnly
    powershell -ExecutionPolicy Bypass -File tools\windows\BuildWasm.ps1 -Clean -Jobs 4
#>
[CmdletBinding()]
param(
    [string]$Preset = 'wasm-vcpkg',
    [Alias('BuildType', 'Config')]
    [ValidateSet('', 'Debug', 'Release', 'RelWithDebInfo')] [string]$Configuration = '',
    [string]$Target = '',
    [switch]$ConfigureOnly,
    [switch]$Clean,
    [int]$Jobs = 0,
    [string[]]$ExtraCMakeArgs = @()
)

$ErrorActionPreference = 'Stop'
$Root = Split-Path -Parent (Split-Path -Parent $PSScriptRoot)
$presetName = $Preset

function Say([string]$Message) {
    Write-Host "[Kotonoha/BuildWasm] $Message"
}

function Test-IsInteractive {
    try {
        return [Environment]::UserInteractive -and (-not [Console]::IsInputRedirected)
    } catch {
        return $false
    }
}

function Read-CMakeBuildType {
    while ($true) {
        $answer = (Read-Host 'Configuracao CMake WASM ([1] Release (padrao) / [2] Debug)').Trim().ToLowerInvariant()
        switch ($answer) {
            ''               { return 'Release' }
            '1'              { return 'Release' }
            'release'        { return 'Release' }
            'r'              { return 'Release' }
            '2'              { return 'Debug' }
            'debug'          { return 'Debug' }
            'd'              { return 'Debug' }
            'relwithdebinfo' { return 'RelWithDebInfo' }
            default          { Write-Host 'Opcao invalida. Digite Release ou Debug.' }
        }
    }
}

if (-not $Configuration) {
    if ($env:KOTONOHA_WASM_CONFIG) {
        $Configuration = $env:KOTONOHA_WASM_CONFIG
    } elseif (Test-IsInteractive) {
        $Configuration = Read-CMakeBuildType
    } else {
        $Configuration = 'Release'
    }
}
if ($Configuration -notin @('Debug', 'Release', 'RelWithDebInfo')) {
    throw "Configuracao CMake WASM invalida: '$Configuration'. Escolha Debug, Release ou RelWithDebInfo."
}

$cmakeExe = (Get-Command cmake.exe -ErrorAction SilentlyContinue).Source
if (-not $cmakeExe) {
    $vswhere = Join-Path ${env:ProgramFiles(x86)} 'Microsoft Visual Studio\Installer\vswhere.exe'
    $vsInstall = $null
    if (Test-Path -LiteralPath $vswhere) {
        $vsInstall = & $vswhere -latest -products '*' -property installationPath 2>$null | Select-Object -First 1
    }
    if (-not $vsInstall) {
        $vsInstall = Join-Path ${env:ProgramFiles} 'Microsoft Visual Studio\18\Community'
    }
    $cmakeExe = Join-Path $vsInstall 'Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin\cmake.exe'
}
if (-not (Test-Path -LiteralPath $cmakeExe)) {
    throw "cmake.exe nao encontrado (instale CMake ou Visual Studio C++ CMake tools)"
}

if (-not $env:VCPKG_ROOT) {
    $vswhere = Join-Path ${env:ProgramFiles(x86)} 'Microsoft Visual Studio\Installer\vswhere.exe'
    $vsInstall = $null
    if (Test-Path -LiteralPath $vswhere) {
        $vsInstall = & $vswhere -latest -products '*' -property installationPath 2>$null | Select-Object -First 1
    }
    if (-not $vsInstall) {
        $vsInstall = Join-Path ${env:ProgramFiles} 'Microsoft Visual Studio\18\Community'
    }
    $env:VCPKG_ROOT = Join-Path $vsInstall 'VC\vcpkg'
}
if (-not (Test-Path -LiteralPath (Join-Path $env:VCPKG_ROOT 'scripts\buildsystems\vcpkg.cmake'))) {
    throw "vcpkg.cmake nao encontrado em VCPKG_ROOT=$env:VCPKG_ROOT"
}

# Emscripten SDK oficial: EMSDK do ambiente, senao E:\emsdk ou C:\emsdk.
$emsdk = $env:EMSDK
if (-not $emsdk) {
    foreach ($candidate in @('E:\emsdk', 'C:\emsdk')) {
        if (Test-Path -LiteralPath (Join-Path $candidate 'upstream\emscripten\emcc.py')) {
            $emsdk = $candidate
            break
        }
    }
}
if (-not $emsdk -or -not (Test-Path -LiteralPath (Join-Path $emsdk 'upstream\emscripten\emcc.py'))) {
    throw "emsdk oficial nao encontrado (defina EMSDK). Instale: git clone https://github.com/emscripten-core/emsdk.git E:\emsdk; emsdk install latest; emsdk activate latest"
}
$emsdk = (Resolve-Path -LiteralPath $emsdk).Path
$env:EMSDK = $emsdk

$emRoot = Join-Path $emsdk 'upstream\emscripten'
if ($env:EMSCRIPTEN_ROOT -and (Test-Path -LiteralPath (Join-Path $env:EMSCRIPTEN_ROOT 'emcc.py'))) {
    $emRoot = $env:EMSCRIPTEN_ROOT
}
$env:EMSCRIPTEN_ROOT = $emRoot
$env:EM_CONFIG = Join-Path $emsdk '.emscripten'
$env:BINARYEN_ROOT = Join-Path $emsdk 'upstream'
$env:EMSDK_NODE = (Get-ChildItem -LiteralPath (Join-Path $emsdk 'node') -Directory -ErrorAction SilentlyContinue |
    Select-Object -First 1 -ExpandProperty FullName)
$env:EMSDK_PYTHON = (Get-ChildItem -LiteralPath (Join-Path $emsdk 'python') -Recurse -Filter 'python.exe' -ErrorAction SilentlyContinue |
    Select-Object -First 1 -ExpandProperty FullName)
if ($env:EMSDK_NODE) { $env:PATH = "$env:EMSDK_NODE;$env:PATH" }
if ($env:EMSDK_PYTHON) { $env:PATH = "$env:EMSDK_PYTHON;$env:PATH" }
$env:PATH = "$env:BINARYEN_ROOT\bin;$emRoot;$emsdk;$env:PATH"

# Ninja e' o gerador dos presets; aceita qualquer instalacao disponivel.
$ninja = (Get-Command ninja.exe -ErrorAction SilentlyContinue).Source
if (-not $ninja -and (Test-Path -LiteralPath 'C:\msys64\ucrt64\bin\ninja.exe')) {
    $env:PATH = "$env:PATH;C:\msys64\ucrt64\bin"
}

Set-Location $Root
if ($Clean) {
    $buildDir = Join-Path $Root "out\build\$presetName"
    if (Test-Path -LiteralPath $buildDir) {
        Say "Removendo build anterior: $buildDir"
        Remove-Item -Recurse -Force -LiteralPath $buildDir
    }
}

Say "preset=$presetName config=$Configuration EMSDK=$emsdk EMSCRIPTEN_ROOT=$emRoot VCPKG_ROOT=$env:VCPKG_ROOT"

$configureArgs = @('--preset', $presetName, "-DCMAKE_BUILD_TYPE=$Configuration")
if ($ExtraCMakeArgs.Count -gt 0) {
    $configureArgs += $ExtraCMakeArgs
}
& $cmakeExe @configureArgs
if ($LASTEXITCODE -ne 0) { throw "configure WASM falhou (exit $LASTEXITCODE)" }
if ($ConfigureOnly -or $env:KOTONOHA_WASM_CONFIGURE_ONLY -eq '1') {
    Say 'Configuracao WASM concluida.'
    exit 0
}

$buildArgs = @('--build', '--preset', $presetName)
if ($Target) { $buildArgs += @('--target', $Target) }
if ($Jobs -gt 0) { $buildArgs += @('--parallel', "$Jobs") }
& $cmakeExe @buildArgs
if ($LASTEXITCODE -ne 0) { throw "build WASM falhou (exit $LASTEXITCODE)" }
Say "Build WASM ($Configuration) concluido."
exit 0
