# Windows builds (MSVC, MinGW and MinGW cross)

**English (US)** | [Português (Brasil)](BUILD_WINDOWS.pt-BR.md)

For the native Visual Studio solution (no CMake; Win32/x64/ARM64, Debug and
Release, toolset v145 / VS 18), see
[BUILD_VISUAL_STUDIO.md](BUILD_VISUAL_STUDIO.md).

Configure CMake either with a preset from [`CMakePresets.json`](../CMakePresets.json)
(for example `windows-x64-msvc-vcpkg` or `windows-x64-mingw-system`) or directly
with `cmake -S . -B <build-dir> -G Ninja`. Ninja presets are single-config, so
`CMAKE_BUILD_TYPE` selects Debug or Release.

Desktop application targets land in `<build-dir>/outputs/<target>/`. CMake
always emits `KotonohaGameHost` into the **same** folder as `KotonohaLauncher`
(`outputs/KotonohaLauncher/`) via `kotonoha_configure_helper_output()`; the
detached host must never be left behind in `bin/`.

## MSVC (Windows host)

Use the Visual Studio developer prompt matching the target architecture
(`vcvarsall.bat x64`, `x86` or `arm64`) so `cl.exe` and the SDK are visible. With
vcpkg, point the toolchain at `$VCPKG_ROOT` and select `x64-windows`,
`x86-windows` or `arm64-windows` as `VCPKG_TARGET_TRIPLET`. MSVC + `SYSTEM`
dependencies require an ABI-compatible installation: never mix MSYS2 `*.dll.a`
with MSVC `*.lib`. CMake warns about that combination.

```sh
cmake -S . -B build-msvc -G Ninja -DCMAKE_BUILD_TYPE=Release \
  -DCMAKE_TOOLCHAIN_FILE="$VCPKG_ROOT/scripts/buildsystems/vcpkg.cmake" \
  -DVCPKG_TARGET_TRIPLET=x64-windows \
  -DKOTONOHA_BUILD_EXAMPLE=ON
cmake --build build-msvc --target Kotonoha
```

For a multi-config Visual Studio build, select a Visual Studio generator
instead of Ninja and build with `cmake --build <dir> --config Release`; in that
case `CMAKE_BUILD_TYPE` is ignored.

## Windows build driver

Build drivers follow the platform convention: **Windows uses PowerShell
(`.ps1`)**, while macOS/Linux use Python (`tools/apple/BuildApple.py`,
`tools/apple/BuildIOS.py`, `tools/apple/BuildMatrix.py`). Do not add a Python driver for
the Windows/MSVC path.

`tools/windows/BuildWindows.ps1` is the Windows counterpart of `tools/apple/BuildApple.py`. It
runs the native MSBuild matrix and the MSVC CMake presets against the shared
vcpkg roots under `out/build/windows-<arch>-msvc-vcpkg/vcpkg_installed`:

```powershell
powershell -ExecutionPolicy Bypass -File tools\windows\BuildWindows.ps1
powershell -ExecutionPolicy Bypass -File tools\windows\BuildWindows.ps1 -Target msbuild -Arch x64
powershell -ExecutionPolicy Bypass -File tools\windows\BuildWindows.ps1 -Target msbuild -Arch x64 -Configuration Release
powershell -ExecutionPolicy Bypass -File tools\windows\BuildWindows.ps1 -Target cmake -Arch arm64 -Configuration Release
powershell -ExecutionPolicy Bypass -File tools\windows\BuildWindows.ps1 -Target msbuild -Install -CleanObjs
```

`-Target` selects `msbuild` or `cmake` (when omitted in an interactive terminal,
the script prompts for the buildsystem). Because MSBuild keeps `Debug` and
`Release` in separate output directories, `-Target msbuild` defaults to
`-Configuration all` (both `Debug` and `Release`, or choose a single one).
Because the CMake presets use Ninja (single-config in `out/build/<preset>`),
`-Target cmake` requires choosing either `Release` or `Debug` (never `all`).
`-Arch` accepts `all`, `x86`, `x64`, or `arm64`. `-Install` runs
`PrepareVisualStudio.ps1 -Mode Install` first; `-CleanObjs` removes stale
`buildsystems/visualstudio/obj/<Platform>` intermediates.

The driver applies these toolchain workarounds:

- Ninja calls `cl.exe` directly, so it needs the `vcvarsall.bat` environment
  (`x86`, `amd64`, `amd64_arm64`). Without it the compiler cannot find standard
  headers (`cstddef: No such file or directory`).
- An x64 host cannot execute the `arm64-windows` CPython interpreter. The ARM64
  CMake configure passes the host interpreter through `-DPython3_EXECUTABLE`
  while still linking the ARM64 Development component from vcpkg.
- MSVC 14.52's ARM64 cross compiler hits `C1001` on
  `SchoolDaysBackLogPresenter.cpp` with `/O2`. The driver passes
  `-DCMAKE_CXX_FLAGS_RELEASE=/Od` for ARM64 by default; use `-Optimization on`
  to override once the compiler is fixed.
- Stale Win32 objects built against the old ImGui headers fail to link with an
  unresolved `ImDrawList::AddLine`. Use `-CleanObjs` after changing the ImGui
  provider.

## MinGW native (Windows host)

Run from an MSYS2 shell. `SYSTEM` uses pacman/UCRT packages:
`KotonohaDepsProvider.cmake` adds `$MSYSTEM_PREFIX` (for example
`C:/msys64/ucrt64`) to `CMAKE_PREFIX_PATH` and `PKG_CONFIG_PATH`. `VCPKG` uses
the `*-mingw-dynamic` triplets and sets `VCPKG_HOST_TRIPLET` to the same triplet.

```sh
cmake -S . -B build-mingw -G Ninja -DCMAKE_BUILD_TYPE=Release \
  -DKOTONOHA_DEPS_PROVIDER=SYSTEM \
  -DKOTONOHA_BUILD_EXAMPLE=ON
cmake --build build-mingw --target Kotonoha
```

## Windows XP x86 (legacy MinGW)

Use the dedicated `windows-x86-legacy-mingw` preset from PowerShell or an
MSYS2 MinGW32 shell. It targets PE32/i386 with Windows subsystem version 5.1,
uses the `x86-mingw-xp-dynamic` vcpkg triplet, and applies XP compatibility
adjustments while deploying runtime DLLs:

```powershell
cmake --preset windows-x86-legacy-mingw
cmake --build out/build/windows-x86-legacy-mingw --parallel 14
```

The deployment patches GCC's `libstdc++-6.dll` to use the XP
`GetTimeZoneInformation` API instead of the unavailable dynamic-time-zone API.
It also omits FFmpeg's optional `avdevice` DLL, which none of the Kotonoha
executables imports and whose MSVCRT dependency is unavailable on XP. The
launcher uses the XP-supported `_wputenv` function for its native environment
update.

A successful PE audit or a run on XP SP3 does not establish execution on XP RTM.
Record static checks, XP SP3 testing and XP RTM testing separately.

## MinGW cross (macOS / Linux host)

**vcpkg is mandatory here.** apt/Homebrew packages describe the host, not the
Windows target, so `KOTONOHA_DEPS_PROVIDER=SYSTEM` is rejected with:

```
[Kotonoha] MinGW cross-compilation requires VCPKG: system packages (apt/brew)
cannot provide Windows target libraries.
```

Prerequisites: CMake 3.21+, Ninja, `VCPKG_ROOT` and a mingw-w64 toolchain on
`PATH`. The chainload toolchain
`$VCPKG_ROOT/scripts/toolchains/mingw.cmake` locates the compilers by their
standard names on both hosts:

- `x64-mingw-dynamic`: `x86_64-w64-mingw32-g++`
- `x86-mingw-dynamic`: `i686-w64-mingw32-g++`
- `arm64-mingw-dynamic`: `aarch64-w64-mingw32-g++`

On Linux install `mingw-w64` / `gcc-mingw-w64-*` (plus `binutils-mingw-w64-*`);
on macOS use `brew install mingw-w64`. Do not pin bare compiler names in the
CMake cache: let the chainload toolchain resolve them.

```sh
cmake -S . -B build-mingw-cross -G Ninja -DCMAKE_BUILD_TYPE=Release \
  -DCMAKE_TOOLCHAIN_FILE="$VCPKG_ROOT/scripts/buildsystems/vcpkg.cmake" \
  -DVCPKG_CHAINLOAD_TOOLCHAIN_FILE="$VCPKG_ROOT/scripts/toolchains/mingw.cmake" \
  -DVCPKG_TARGET_TRIPLET=x64-mingw-dynamic \
  '-DVCPKG_MANIFEST_FEATURES=sdl-vcpkg;imgui-vcpkg' \
  -DKOTONOHA_DEPS_PROVIDER=VCPKG \
  -DKOTONOHA_BUILD_EXAMPLE=ON
cmake --build build-mingw-cross --target Kotonoha
```

Replace `x64` with `x86` or `arm64` for the other targets.

## Runtime DLL deployment

`kotonoha_is_mingw_toolchain()` in
`buildsystems/cmake/packaging/KotonohaAppPackaging.cmake` detects these builds
via `WIN32` plus `MINGW` / compiler / `-mingw` triplet checks. There is no
`APPLE AND MINGW` gate: macOS-only code paths additionally require
`CMAKE_SYSTEM_NAME STREQUAL "Darwin"`, which is false for a MinGW cross-build
(`CMAKE_SYSTEM_NAME` is `Windows`). The MinGW runtime DLL search handles both
Homebrew symlinked compilers and Linux mingw-w64 installations.
