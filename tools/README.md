# Kotonoha Tools

**English (US)** | [Português (Brasil)](README.pt-BR.md)

All build, packaging, validation, and development scripts are organized by platform and role:

| Directory | Language Policy | Contents |
|---|---|---|
| `tools/windows/` | PowerShell (`*.ps1`) only | `BuildWindows.ps1`, `BuildWasm.ps1`, `PrepareVisualStudio.ps1`, `GenerateVisualStudioExports.ps1` |
| `tools/apple/` | Python (`*.py`) + CMake fixture | macOS & iOS build/prepare/smoke/Xcode scripts (`PrepareApple.py`, `BuildApple.py`, `BuildIOS.py`, `BuildMatrix.py`, `SmokeTestApps.py`, `StandardizeXcodePreActions.py`, `capture_menu.py`, `check_xcode_sources.py`, `check_xcode_presence.py`, `check_renpy_apple_bundle.py`, `test_nested_python_bundle.cmake`) |
| `tools/android/` | Python (`*.py`) scripts | Android Gradle driver & checks (`BuildAndroid.py`, `check_android_neon.py`, `check_school_days_apk.py`, `make_school_days_setup_fixture.py`, `test_school_days_launcher_strings.py`, plus `s0-spike/`) |
| `tools/linux/` | Python (`*.py`) only | Linux CMake/CTest/CPack build driver (`BuildLinux.py`) |
| `tools/web/` | Python (`*.py`) & Node (`*.js`) | Generic Linux/macOS WASM build driver (`BuildWasm.py`), HTTP Range server, manifest/PWA icon generators, Asyncify/disc checks, browser smoke tests |
| `tools/brand/` | Python (`*.py`) | Canonical brand icon/splash generator and regression tests |
| `tools/checks/` | Python (`*.py`) | Cross-platform repository, build metadata, VFS, CPack, Visual Studio, and port contract validators |
| `tools/qa-lab/` | Python (`*.py`) | Synthetic School Days QA lab and MCP harness |
| `tools/schooldays_lxh/` | Docs | Local School Days LxH overlay documentation |
| `tools/schooldays_parity/` | Python (`*.py`) | School Days retail parity analysis tools |
