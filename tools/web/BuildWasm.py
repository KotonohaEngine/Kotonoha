#!/usr/bin/env python3
"""Standard Python driver for Kotonoha WebAssembly (Emscripten + vcpkg) builds.

Works on Linux and macOS (replaces legacy shell scripts configure_wasm.sh and
build-wasm.sh). Resolves EMSCRIPTEN_ROOT from the environment, EMSDK, or the
`emcc` symlink on PATH (including Homebrew Cellar layouts), then runs `emcmake`
and `cmake --build`.

By default the `wasm-vcpkg` CMake preset is used: its binaryDir selects the
build tree (`out/build/wasm-vcpkg`) and it enables every WebAssembly-compatible
game port. Without `--target`, all configured targets are built.

    python3 tools/web/BuildWasm.py
    python3 tools/web/BuildWasm.py --all
    python3 tools/web/BuildWasm.py --target Kotonoha
    python3 tools/web/BuildWasm.py --preset wasm-vcpkg --configure-only
    python3 tools/web/BuildWasm.py --build-dir build-web --target RealLive
"""
from __future__ import annotations

import argparse
import json
import os
import shutil
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]


def say(message: str) -> None:
    print(f"[Kotonoha/BuildWasm] {message}", flush=True)


def valid_emscripten_root(path: Path | None) -> bool:
    return bool(path) and (path / "cmake/Modules/Platform/Emscripten.cmake").is_file()


def resolve_emscripten_root() -> Path:
    env_root = os.environ.get("EMSCRIPTEN_ROOT")
    if env_root and valid_emscripten_root(Path(env_root)):
        return Path(env_root).resolve()

    emsdk = os.environ.get("EMSDK")
    if emsdk:
        candidate = Path(emsdk) / "upstream/emscripten"
        if valid_emscripten_root(candidate):
            return candidate.resolve()

    emcc = shutil.which("emcc")
    if not emcc:
        raise RuntimeError(
            "emcc not found. Activate emsdk first (source /path/to/emsdk/emsdk_env.sh) "
            "or set EMSDK / EMSCRIPTEN_ROOT."
        )
    resolved = Path(emcc).resolve()
    for parent in resolved.parents:
        if valid_emscripten_root(parent):
            return parent
        if valid_emscripten_root(parent / "libexec"):
            return parent / "libexec"

    raise RuntimeError(
        "Emscripten.cmake not found near emcc. Set EMSCRIPTEN_ROOT to the directory "
        "containing cmake/Modules/Platform/Emscripten.cmake."
    )


def preset_binary_dir(preset: str) -> Path:
    """Return the binaryDir of a configure preset, following `inherits`."""
    presets_path = ROOT / "CMakePresets.json"
    data = json.loads(presets_path.read_text(encoding="utf-8"))
    by_name = {entry["name"]: entry for entry in data.get("configurePresets", [])}
    name = preset
    seen: set[str] = set()
    while name and name not in seen:
        seen.add(name)
        entry = by_name.get(name)
        if entry is None:
            raise RuntimeError(f"Unknown CMake configure preset: {preset}")
        if entry.get("binaryDir"):
            raw = entry["binaryDir"]
            raw = raw.replace("${sourceDir}", str(ROOT))
            raw = raw.replace("${presetName}", preset)
            path = Path(raw)
            return path if path.is_absolute() else ROOT / path
        parent = entry.get("inherits")
        if isinstance(parent, list):
            parent = parent[0] if parent else None
        name = parent
    raise RuntimeError(f"CMake preset {preset} has no binaryDir; pass --build-dir")


VALID_CONFIGS = ("Debug", "Release", "RelWithDebInfo")


def prompt_build_type() -> str:
    while True:
        answer = input("CMake WASM build type ([1] Release (default) / [2] Debug): ").strip().lower()
        if answer in ("", "1", "release", "r"):
            return "Release"
        if answer in ("2", "debug", "d"):
            return "Debug"
        if answer == "relwithdebinfo":
            return "RelWithDebInfo"
        print("Invalid choice. Choose Release or Debug.")


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument(
        "--preset",
        default=os.environ.get("KOTONOHA_WASM_PRESET", "wasm-vcpkg"),
        help="CMake configure preset (default: $KOTONOHA_WASM_PRESET or wasm-vcpkg)",
    )
    parser.add_argument(
        "--build-dir", type=Path, default=None,
        help="Override the preset binaryDir with an explicit build directory",
    )
    parser.add_argument(
        "--config", "--build-type", dest="config",
        choices=VALID_CONFIGS,
        default=None,
        help="Single CMake build type (default: $KOTONOHA_WASM_CONFIG, interactive prompt on TTY, or Release)",
    )
    parser.add_argument(
        "--target",
        default=os.environ.get("KOTONOHA_WASM_TARGET"),
        help="Build only this CMake target (default: all configured targets)",
    )
    parser.add_argument(
        "--all", action="store_true",
        default=os.environ.get("KOTONOHA_WASM_ALL") == "1",
        help="Build all configured targets (the default when --target is omitted)",
    )
    parser.add_argument(
        "--configure-only", action="store_true",
        default=os.environ.get("KOTONOHA_WASM_CONFIGURE_ONLY") == "1",
        help="Only configure CMake without building",
    )
    parser.add_argument("--clean", action="store_true", help="Remove build directory before configuring")
    parser.add_argument(
        "--jobs", "-j", type=int,
        default=int(os.environ.get("KOTONOHA_WASM_JOBS", "0") or 0),
        help="Parallel build jobs",
    )
    parser.add_argument(
        "extra_cmake_args", nargs=argparse.REMAINDER,
        help="Additional arguments forwarded to CMake configure (prefix with --)",
    )
    args = parser.parse_args()

    config = args.config or os.environ.get("KOTONOHA_WASM_CONFIG", "").strip()
    if not config:
        config = prompt_build_type() if sys.stdin.isatty() else "Release"
    if config not in VALID_CONFIGS:
        print(
            f"error: [Kotonoha/BuildWasm] Invalid build type {config!r}; "
            f"choose one of {', '.join(VALID_CONFIGS)}",
            file=sys.stderr,
        )
        return 1

    extra = list(args.extra_cmake_args)
    if extra and extra[0] == "--":
        extra = extra[1:]

    target = None if args.all else args.target
    use_preset = args.build_dir is None

    try:
        em_root = resolve_emscripten_root()
        vcpkg_root_raw = os.environ.get("VCPKG_ROOT", "")
        if not vcpkg_root_raw:
            raise RuntimeError("Set VCPKG_ROOT to your vcpkg checkout")
        vcpkg_toolchain = Path(vcpkg_root_raw).expanduser().resolve() / "scripts/buildsystems/vcpkg.cmake"
        if not vcpkg_toolchain.is_file():
            raise RuntimeError(f"vcpkg.cmake not found: {vcpkg_toolchain}")

        env = dict(os.environ)
        env["EMSCRIPTEN_ROOT"] = str(em_root)
        env["PATH"] = f"{em_root}{os.pathsep}{env.get('PATH', '')}"
        # Homebrew's Emscripten entry points honour EMSDK_PYTHON. Without it,
        # emcc may pick the Xcode Command Line Tools Python 3.9 from PATH,
        # which Emscripten 7+ rejects (it requires Python 3.10 or newer).
        if not env.get("EMSDK_PYTHON") and sys.version_info >= (3, 10):
            env["EMSDK_PYTHON"] = sys.executable

        emcmake = shutil.which("emcmake", path=env["PATH"])
        if not emcmake:
            raise RuntimeError("emcmake not found on PATH. Activate emsdk first.")

        build_dir = preset_binary_dir(args.preset) if use_preset else args.build_dir
        if not build_dir.is_absolute():
            build_dir = ROOT / build_dir
        if args.clean and build_dir.exists():
            say(f"Removing existing build directory: {build_dir}")
            shutil.rmtree(build_dir)

        say(f"EMSCRIPTEN_ROOT={em_root}")
        say(f"preset: {args.preset}" if use_preset else "preset: (explicit --build-dir)")
        say(f"build dir: {build_dir} ({config})")

        if use_preset:
            # emcmake injects its own CMAKE_TOOLCHAIN_FILE on the command line,
            # which outranks the preset's cache variables. Re-apply the vcpkg
            # toolchain (+ Emscripten chainload) explicitly so the preset keeps
            # its binaryDir and game options without losing vcpkg.
            configure_cmd = [
                emcmake, "cmake", "--preset", args.preset,
                f"-DCMAKE_BUILD_TYPE={config}",
                f"-DCMAKE_TOOLCHAIN_FILE={vcpkg_toolchain}",
                f"-DVCPKG_CHAINLOAD_TOOLCHAIN_FILE={em_root / 'cmake/Modules/Platform/Emscripten.cmake'}",
                *extra,
            ]
        else:
            configure_cmd = [
                emcmake, "cmake", "-S", str(ROOT), "-B", str(build_dir), "-G", "Ninja",
                f"-DCMAKE_BUILD_TYPE={config}",
                f"-DCMAKE_TOOLCHAIN_FILE={vcpkg_toolchain}",
                f"-DVCPKG_CHAINLOAD_TOOLCHAIN_FILE={em_root / 'cmake/Modules/Platform/Emscripten.cmake'}",
                "-DVCPKG_TARGET_TRIPLET=wasm32-emscripten",
                f"-DVCPKG_OVERLAY_PORTS={ROOT / 'vcpkg-overlays/ports'}",
                "-DVCPKG_MANIFEST_FEATURES=sdl-vcpkg;imgui-vcpkg",
                "-DKOTONOHA_SDL_PROVIDER=VCPKG",
                "-DKOTONOHA_IMGUI_PROVIDER=VCPKG",
                "-DKOTONOHA_BUILD_EXAMPLE=ON",
                "-DBUILD_TESTING=OFF",
                *extra,
            ]
        subprocess.run(configure_cmd, check=True, cwd=ROOT, env=env)
        if args.configure_only:
            say("WASM configure complete.")
            return 0

        build_cmd = ["cmake", "--build", str(build_dir)]
        if target:
            build_cmd.extend(["--target", target])
        if args.jobs > 0:
            build_cmd.extend(["--parallel", str(args.jobs)])
        subprocess.run(build_cmd, check=True, cwd=ROOT, env=env)
        location = build_dir / "outputs" / target if target else build_dir / "outputs"
        say(f"WASM build complete: {location}")
    except (OSError, RuntimeError, subprocess.CalledProcessError) as exc:
        print(f"error: [Kotonoha/BuildWasm] {exc}", file=sys.stderr)
        return 1
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
