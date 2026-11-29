#!/usr/bin/env python3
"""Standard Python driver for Kotonoha's Linux CMake builds, tests and packaging.

Build settings live in ``CMakePresets.json``; this script selects a preset and
only forwards explicit command-line overrides.

    python3 tools/linux/BuildLinux.py --target Kotonoha
    python3 tools/linux/BuildLinux.py --provider system --all --test
    python3 tools/linux/BuildLinux.py --provider vcpkg --all --rich-presence
    python3 tools/linux/BuildLinux.py --preset linux-x64-vcpkg --all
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
PRESETS = {"system": "linux-x64-system", "vcpkg": "linux-x64-vcpkg"}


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
        "--provider", choices=tuple(PRESETS), default="system",
        help="Dependency provider, selects linux-x64-system or linux-x64-vcpkg",
    )
    parser.add_argument(
        "--preset", default=None,
        help="Explicit CMake configure preset (overrides --provider)",
    )
    parser.add_argument(
        "--build-dir", type=Path, default=None,
        help="CMake build directory (default: out/build/<preset>)",
    )
    parser.add_argument(
        "--build-type", "--config", dest="build_type",
        choices=("Debug", "Release", "RelWithDebInfo"),
        default=None,
        help="Override CMAKE_BUILD_TYPE from the preset (interactive prompt on TTY)",
    )
    parser.add_argument(
        "--target", action="append", default=[],
        help="CMake target to build (repeatable; defaults to all configured)",
    )
    parser.add_argument(
        "--all", action=argparse.BooleanOptionalAction, default=None,
        help="Override KOTONOHA_BUILD_ALL from the preset",
    )
    parser.add_argument(
        "--rich-presence", action=argparse.BooleanOptionalAction, default=None,
        help="Override KOTONOHA_BUILD_RICH_PRESENCE from the preset",
    )
    parser.add_argument(
        "--testing", action=argparse.BooleanOptionalAction, default=None,
        help="Override BUILD_TESTING from the preset",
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

    preset = args.preset or PRESETS[args.provider]

    presets_file = ROOT / "CMakePresets.json"
    try:
        data = json.loads(presets_file.read_text(encoding="utf-8"))
    except (OSError, json.JSONDecodeError) as exc:
        print(f"error: [Kotonoha/BuildLinux] cannot read {presets_file}: {exc}", file=sys.stderr)
        return 1
    if preset not in {p.get("name") for p in data.get("configurePresets", [])}:
        print(
            f"error: [Kotonoha/BuildLinux] unknown configure preset '{preset}' "
            f"in {presets_file}",
            file=sys.stderr,
        )
        return 1

    extra = list(args.extra_cmake_args)
    if extra and extra[0] == "--":
        extra = extra[1:]

    if (
        args.build_type is None
        and sys.stdin.isatty()
        and not any(arg.startswith("-DCMAKE_BUILD_TYPE=") for arg in extra)
    ):
        args.build_type = prompt_build_type()

    overrides: list[str] = []
    for option, value in (
        ("CMAKE_BUILD_TYPE", args.build_type),
        ("KOTONOHA_BUILD_ALL", args.all),
        ("KOTONOHA_BUILD_RICH_PRESENCE", args.rich_presence),
        ("BUILD_TESTING", args.testing),
    ):
        if value is not None:
            rendered = ("ON" if value else "OFF") if isinstance(value, bool) else value
            overrides.append(f"-D{option}={rendered}")
    overrides.extend(extra)

    if "vcpkg" in preset:
        vcpkg_root = os.environ.get("VCPKG_ROOT", "")
        toolchain = Path(vcpkg_root) / "scripts/buildsystems/vcpkg.cmake"
        if not vcpkg_root or not toolchain.is_file():
            print(
                "error: [Kotonoha/BuildLinux] VCPKG_ROOT must point to a vcpkg checkout",
                file=sys.stderr,
            )
            return 1

    build_dir = args.build_dir or (ROOT / "out" / "build" / preset)
    if args.build_dir is not None and not build_dir.is_absolute():
        build_dir = ROOT / build_dir
    if args.build_dir is not None and "vcpkg" in preset:
        # Keep a custom build tree's dependencies with that tree instead of
        # sharing (and potentially deleting) the preset's vcpkg_installed.
        overrides.append(f"-DVCPKG_INSTALLED_DIR={build_dir / 'vcpkg_installed'}")
    if args.clean and build_dir.exists():
        say(f"Removing existing build directory: {build_dir}")
        shutil.rmtree(build_dir)

    configure = ["cmake", "--preset", preset]
    if args.build_dir is not None:
        configure.extend(["-B", str(build_dir)])
    configure.extend(overrides)

    try:
        run(configure)
        if args.configure_only:
            return 0
        if args.build_dir is not None:
            build_cmd = ["cmake", "--build", str(build_dir)]
        else:
            build_cmd = ["cmake", "--build", "--preset", preset]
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
