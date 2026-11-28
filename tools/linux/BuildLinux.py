#!/usr/bin/env python3
"""Standard Python driver for Kotonoha's Linux CMake builds, tests and packaging.

    python3 tools/linux/BuildLinux.py --target Kotonoha
    python3 tools/linux/BuildLinux.py --all --test
    python3 tools/linux/BuildLinux.py --provider vcpkg --all --rich-presence
"""
from __future__ import annotations

import argparse
import os
import shutil
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]


def say(message: str) -> None:
    print(f"[Kotonoha/BuildLinux] {message}", flush=True)


def run(command: list[str], *, env: dict[str, str] | None = None) -> None:
    say(" ".join(command))
    subprocess.run(command, check=True, cwd=ROOT, env=env)


def prompt_build_type() -> str:
    while True:
        answer = input("CMake build type ([1] Release (default) / [2] Debug): ").strip().lower()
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
        "--provider", choices=("system", "vcpkg"), default="system",
        help="Dependency provider: system packages or vcpkg manifest",
    )
    parser.add_argument(
        "--build-dir", type=Path, default=None,
        help="CMake build directory (default: out/build/linux-<provider>)",
    )
    parser.add_argument(
        "--build-type", "--config", dest="build_type",
        choices=("Debug", "Release", "RelWithDebInfo"),
        default=None,
        help="Single CMake build type (Ninja/single-config; interactive prompt if omitted on TTY, else Release)",
    )
    parser.add_argument(
        "--target", action="append", default=[],
        help="CMake target to build (repeatable; defaults to all configured)",
    )
    parser.add_argument(
        "--all", action="store_true",
        help="Enable KOTONOHA_BUILD_ALL=ON (all desktop games and launcher)",
    )
    parser.add_argument(
        "--rich-presence", action=argparse.BooleanOptionalAction, default=True,
        help="Enable Discord Rich Presence IPC transport (default: enabled)",
    )
    parser.add_argument(
        "--testing", action=argparse.BooleanOptionalAction, default=True,
        help="Configure CTest targets (default: enabled)",
    )
    parser.add_argument("--test", action="store_true", help="Run headless CTest after building")
    parser.add_argument("--cpack", action="store_true", help="Run CPack after building")
    parser.add_argument("--configure-only", action="store_true", help="Stop after CMake configure")
    parser.add_argument("--clean", action="store_true", help="Remove build directory before configuring")
    parser.add_argument("--jobs", "-j", type=int, default=0, help="Parallel build jobs")
    parser.add_argument(
        "extra_cmake_args", nargs=argparse.REMAINDER,
        help="Additional arguments forwarded to CMake configure (prefix with --)",
    )
    args = parser.parse_args()

    build_type = args.build_type
    if build_type is None:
        build_type = prompt_build_type() if sys.stdin.isatty() else "Release"

    extra = list(args.extra_cmake_args)
    if extra and extra[0] == "--":
        extra = extra[1:]

    build_dir = args.build_dir or (ROOT / "out/build" / f"linux-{args.provider}")
    if args.clean and build_dir.exists():
        say(f"Removing existing build directory: {build_dir}")
        shutil.rmtree(build_dir)

    configure = [
        "cmake", "-S", str(ROOT), "-B", str(build_dir),
        f"-DCMAKE_BUILD_TYPE={build_type}",
        f"-DKOTONOHA_BUILD_RICH_PRESENCE={'ON' if args.rich_presence else 'OFF'}",
        f"-DBUILD_TESTING={'ON' if args.testing else 'OFF'}",
    ]
    if shutil.which("ninja"):
        configure.extend(["-G", "Ninja"])
    if args.all:
        configure.append("-DKOTONOHA_BUILD_ALL=ON")
    else:
        configure.append("-DKOTONOHA_BUILD_EXAMPLE=ON")

    if args.provider == "vcpkg":
        vcpkg_root = os.environ.get("VCPKG_ROOT", "")
        toolchain = Path(vcpkg_root) / "scripts/buildsystems/vcpkg.cmake"
        if not vcpkg_root or not toolchain.is_file():
            print(
                "error: [Kotonoha/BuildLinux] VCPKG_ROOT must point to a vcpkg checkout",
                file=sys.stderr,
            )
            return 1
        configure.extend([
            f"-DCMAKE_TOOLCHAIN_FILE={toolchain}",
            "-DVCPKG_MANIFEST_FEATURES=sdl-vcpkg;imgui-vcpkg",
            "-DKOTONOHA_DEPS_PROVIDER=VCPKG",
            "-DKOTONOHA_SDL_PROVIDER=VCPKG",
            "-DKOTONOHA_IMGUI_PROVIDER=VCPKG",
        ])
    else:
        configure.extend([
            "-DKOTONOHA_DEPS_PROVIDER=SYSTEM",
            "-DKOTONOHA_SDL_PROVIDER=SYSTEM",
        ])

    configure.extend(extra)

    try:
        run(configure)
        if args.configure_only:
            return 0
        build_cmd = ["cmake", "--build", str(build_dir)]
        for target in args.target:
            build_cmd.extend(["--target", target])
        if args.jobs > 0:
            build_cmd.extend(["--parallel", str(args.jobs)])
        run(build_cmd)

        if args.test:
            test_env = dict(os.environ)
            test_env.setdefault("SDL_VIDEO_DRIVER", "dummy")
            test_env.setdefault("SDL_AUDIO_DRIVER", "dummy")
            run(["ctest", "--test-dir", str(build_dir), "--output-on-failure"], env=test_env)

        if args.cpack:
            run(["cpack", "--config", str(build_dir / "CPackConfig.cmake")])
    except (OSError, subprocess.CalledProcessError) as exc:
        print(f"error: [Kotonoha/BuildLinux] {exc}", file=sys.stderr)
        return 1

    say("OK")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
