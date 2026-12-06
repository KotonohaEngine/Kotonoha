#!/usr/bin/env python3
"""Standard Python driver for Kotonoha's Android Gradle builds.

    python3 tools/android/BuildAndroid.py --flavor example --build-type debug
    python3 tools/android/BuildAndroid.py --flavor schoolDays --build-type dist --abis arm64-v8a
    python3 tools/android/BuildAndroid.py --flavor realLive --abis arm64-v8a,armeabi-v7a
"""
from __future__ import annotations

import argparse
import os
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
ANDROID_DIR = ROOT / "buildsystems/android"


def say(message: str) -> None:
    print(f"[Kotonoha/BuildAndroid] {message}", flush=True)


def gradle_executable() -> Path:
    name = "gradlew.bat" if os.name == "nt" else "gradlew"
    wrapper = ANDROID_DIR / name
    if not wrapper.is_file():
        raise FileNotFoundError(f"Gradle wrapper not found: {wrapper}")
    return wrapper


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument(
        "--flavor", default="example",
        help="Android product flavor (e.g. example, schoolDays, realLive, launcher)",
    )
    parser.add_argument(
        "--build-type", choices=("debug", "release", "dist", "all"), default="debug",
        help="Gradle build type (separate output folders per variant; 'all' builds debug, release and dist)",
    )
    parser.add_argument(
        "--action", choices=("assemble", "bundle"), default="assemble",
        help="Gradle packaging action (default: assemble)",
    )
    parser.add_argument(
        "--task", default=None,
        help="Explicit Gradle task override (e.g. :app:assembleExampleDebug)",
    )
    parser.add_argument(
        "--abis", default=None,
        help="Comma-separated ABI filter passed as -Pabis=... (e.g. arm64-v8a,armeabi-v7a)",
    )
    parser.add_argument(
        "--discord-sdk", type=Path, default=None,
        help="Optional extracted Discord Social SDK root (-PdiscordSocialSdkDir=...)",
    )
    parser.add_argument("--clean", action="store_true", help="Prepend clean task")
    parser.add_argument(
        "extra_gradle_args", nargs=argparse.REMAINDER,
        help="Additional arguments forwarded to Gradle (prefix with --)",
    )
    args = parser.parse_args()

    extra = list(args.extra_gradle_args)
    if extra and extra[0] == "--":
        extra = extra[1:]

    try:
        gradlew = gradle_executable()
        tasks: list[str] = []
        if args.task:
            tasks.append(args.task)
        else:
            flavor_cap = args.flavor[0].upper() + args.flavor[1:]
            build_types = ("debug", "release", "dist") if args.build_type == "all" else (args.build_type,)
            for build_type in build_types:
                build_cap = build_type[0].upper() + build_type[1:]
                tasks.append(f":app:{args.action}{flavor_cap}{build_cap}")

        cmd = [str(gradlew)]
        if args.clean:
            cmd.append("clean")
        cmd.extend(tasks)
        if args.abis:
            cmd.append(f"-Pabis={args.abis}")
        if args.discord_sdk:
            cmd.append(f"-PdiscordSocialSdkDir={args.discord_sdk.expanduser().resolve()}")
        cmd.extend(extra)

        say(" ".join(cmd))
        subprocess.run(cmd, check=True, cwd=ANDROID_DIR)
    except (OSError, subprocess.CalledProcessError) as exc:
        print(f"error: [Kotonoha/BuildAndroid] {exc}", file=sys.stderr)
        return 1

    say("OK")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
