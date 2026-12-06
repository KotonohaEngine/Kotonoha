#!/usr/bin/env python3
"""Read-only consistency check for CMake and Xcode metadata (Python 3.8+)."""
import json
import re
import subprocess
import sys
import xml.etree.ElementTree as ET
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
XCODE = ROOT / "buildsystems" / "xcode"
SCHEMES = XCODE / "Kotonoha.xcodeproj" / "xcshareddata" / "xcschemes"


def require(value, message):
    if not value:
        raise ValueError(message)




def validate_fork_retained_git_safety():
    """Forbid accidentally versioning commercial School Days or personal files."""
    tracked_result = subprocess.run(
        ["git", "ls-files", "-z"], cwd=ROOT, check=True,
        stdout=subprocess.PIPE, stderr=subprocess.PIPE,
    )
    tracked = [p.decode("utf-8") for p in tracked_result.stdout.split(b"\0") if p]
    allowlisted_assets = {
        "games/school-days/game-assets/.gitignore",
        "games/school-days/game-assets/README.txt",
        "games/school-days/game-assets/school-days-hq.ktnroute",
        "games/school-days/game-assets/styles.ass",
    }
    forbidden_suffixes = (".gpk", ".iso", ".img", ".vhd", ".vhdx",
                          ".apk", ".exe", ".msi", ".zip", ".7z",
                          ".rar", ".pfx", ".jks", ".keystore", ".pem")
    for name in tracked:
        lower = name.lower()
        parts = lower.split("/")
        require(not lower.endswith(forbidden_suffixes),
                f"Forbidden tracked commercial binary/archive: {name}")
        require(parts[0] not in ("build", "dist", "translations"),
                f"Forbidden generated or private directory: {name}")
        require("packs" not in parts and "save" not in parts,
                f"Forbidden retail pack/save directory: {name}")
        if lower.startswith("games/school-days/game-assets/"):
            require(name in allowlisted_assets,
                    f"Unexpected tracked private School Days asset: {name}")
    ignores = (ROOT / ".gitignore").read_text(encoding="utf-8")
    require("*.[Gg][Pp][Kk]" in ignores and "/translations/" in ignores,
            "Retail archives/private translations must remain ignored")

def validate():
    manifest = json.loads((XCODE / "ProjectManifest.json").read_text(encoding="utf-8"))
    # All native macOS app targets invoke ConfigureMacOSIcon.sh, which reads
    # the versioned design/generated/ source of truth. Ensure the real binary
    # resource exists, not just a reference in ProjectManifest.
    icon = (ROOT / "design" / "generated" / "generic" / "icon.icns").read_bytes()
    require(len(icon) >= 8 and icon[:4] == b"icns" and
            int.from_bytes(icon[4:8], "big") == len(icon),
            "Missing or malformed design/generated/generic/icon.icns")

    root = (ROOT / "CMakeLists.txt").read_text(encoding="utf-8")
    modules = ("KotonohaGames", "KotonohaAndroid", "KotonohaOptions", "KotonohaReport")
    positions = [root.index(name + ".cmake") for name in modules]
    require(positions == sorted(positions), "CMake includes must remain ordered")
    require(root.index("KotonohaAndroid.cmake") < root.index("project(Kotonoha"),
            "Android toolchain selection must precede project()")
    matrix = (ROOT / "buildsystems/cmake/games/KotonohaGames.cmake").read_text(encoding="utf-8")
    rows = re.findall(r'"([A-Z0-9_]+)\|([^|"\n]+)\|(games/[^"\n]+)"', matrix)
    require(len(rows) == len(manifest["games"]), "Incorrect number of CMake games")
    require({path: slug for _, slug, path in rows} ==
            {"games/" + slug: slug for slug in manifest["games"].values()},
            "CMake game IDs differ from Xcode ProjectManifest")
    require(len({option for option, _, _ in rows}) == len(rows),
            "Duplicate CMake build option")
    options = (ROOT / "buildsystems/cmake/KotonohaOptions.cmake").read_text(encoding="utf-8")
    require("KOTONOHA_BUILD_GAME" in options and "KOTONOHA_BUILD_" in options,
            "Missing CMake game selection")

    # The detached host must always be emitted beside the launcher in outputs/.
    launcher_cmake = (ROOT / "launcher" / "CMakeLists.txt").read_text(encoding="utf-8")
    outputs_cmake = (ROOT / "buildsystems" / "cmake" / "packaging" /
                     "KotonohaOutputs.cmake").read_text(encoding="utf-8")
    require("kotonoha_configure_helper_output(KotonohaGameHost KotonohaLauncher)"
            in launcher_cmake,
            "KotonohaGameHost must share the KotonohaLauncher output folder")
    require("function(kotonoha_configure_helper_output" in outputs_cmake,
            "Missing CMake helper-output rule for KotonohaGameHost")

    for config in (XCODE / "Config").glob("*.xcconfig"):
        content = config.read_text(encoding="utf-8")
        for inc in re.findall(r'^\s*#include\s+"([^"]+)"', content, re.M):
            require((config.parent / inc).is_file(), f"{config.name}: missing {inc}")

    pbx = (XCODE / "Kotonoha.xcodeproj/project.pbxproj").read_text(encoding="utf-8")
    expected = {(platform, name): data["target"]
                for key, data in manifest["targets"].items()
                for platform, name in [key.split("/", 1)]
                if name not in ("KotonohaEngine", "KotonohaImGui")}
    # A CMake/Android port is NOT automatically an Xcode scheme. Missing
    # macOS/iOS schemes must be explicitly reported and may not silently be
    # counted as Apple-compatible.
    pending_xcode = set()
    for cmake_target, slug in manifest["games"].items():
        platforms = {platform for platform in ("macOS", "iOS")
                     if (platform, cmake_target) in expected}
        if not platforms:
            pending_xcode.add(slug)
        else:
            require(platforms == {"macOS", "iOS"},
                    f"Partial Xcode target for {slug}: {sorted(platforms)}")
    require(pending_xcode == set(manifest.get("xcode_pending", [])),
            f"Untracked Xcode scheme gap: {sorted(pending_xcode)}")

    schemes = list(SCHEMES.glob("*.xcscheme"))
    require(len(schemes) == len(expected) == manifest["schemes"],
            "Incorrect number of Xcode schemes")
    seen = set()
    for scheme in schemes:
        match = re.fullmatch(r"(.+) \((macOS|iOS)\)\.xcscheme", scheme.name)
        require(match, f"Unexpected/duplicate scheme: {scheme.name}")
        name, platform = match.groups()
        key = platform, name
        require(key in expected and key not in seen, f"Unexpected scheme: {scheme.name}")
        seen.add(key)
        xml = ET.parse(scheme).getroot()
        refs = xml.findall(".//BuildableReference")
        require(refs, f"Missing Xcode buildable reference: {scheme.name}")
        for ref in refs:
            require(ref.get("ReferencedContainer") == "container:Kotonoha.xcodeproj",
                    f"Stale Xcode project reference: {scheme.name}")
            # Framework and helper targets may be explicit build-action
            # dependencies of the launcher scheme; they are not independent schemes.
            blueprint_name = ref.get("BlueprintName", "")
            if (blueprint_name.startswith("KotonohaLauncherCore-")
                    or blueprint_name.startswith("KotonohaGameHost-")):
                continue
            require(ref.get("BlueprintIdentifier") == expected[key],
                    f"Incorrect target ID: {scheme.name}")
        require(expected[key] in pbx, f"Target absent from project.pbxproj: {scheme.name}")
        actions = xml.findall(".//BuildAction/PreActions/ExecutionAction/ActionContent")
        require(any("PrepareApple.py" in action.get("scriptText", "") for action in actions),
                f"Missing preparation step: {scheme.name}")
    require(seen == set(expected), "Some Xcode schemes are missing")

    # Visual Studio solution: same read-only consistency guarantees as Xcode.
    sys.path.insert(0, str(Path(__file__).resolve().parent))
    import check_visual_studio_sources as vs  # noqa: E402
    vs.validate()

    # Build-script convention:
    # - tools/windows/: PowerShell (.ps1) only, including Windows WASM build.
    # - tools/linux/: Python (.py) only (Linux native build).
    # - tools/web/: Web/WASM generic build driver (BuildWasm.py), server, tests.
    # - tools/android/: Python (.py) scripts (outside s0-spike Gradle fixture).
    # - tools/apple/: Apple (macOS/iOS) build, prepare and validation scripts.
    vs_dir = ROOT / "buildsystems" / "visualstudio"
    vs_sources = [p for p in vs_dir.rglob("*")
                  if p.is_file() and not any(part in ("out", "obj", "vcpkg")
                                             for part in p.relative_to(vs_dir).parts)]
    require(not any(p.suffix in (".sh", ".bat", ".cmd", ".py") for p in vs_sources),
            "Visual Studio build scripts must be PowerShell (.ps1) only")
    for name in ("build-wasm.sh", "build-wasm.ps1", "BuildWasm.ps1", "BuildWasm.py"):
        require(not (ROOT / name).exists(), f"{name} must live under tools/")

    win_dir = ROOT / "tools" / "windows"
    win_files = [p for p in win_dir.iterdir() if p.is_file()]
    require(win_files and all(p.suffix == ".ps1" for p in win_files),
            "All scripts in tools/windows/ must be PowerShell (.ps1)")
    for name in ("BuildWindows.ps1", "BuildWasm.ps1",
                 "PrepareVisualStudio.ps1", "GenerateVisualStudioExports.ps1"):
        require((win_dir / name).is_file(), f"Missing tools/windows/{name}")

    linux_dir = ROOT / "tools" / "linux"
    linux_files = [p for p in linux_dir.iterdir() if p.is_file()]
    require(linux_files and all(p.suffix == ".py" for p in linux_files),
            "All scripts in tools/linux/ must be Python (.py)")
    require((linux_dir / "BuildLinux.py").is_file(), "Missing tools/linux/BuildLinux.py")

    web_dir = ROOT / "tools" / "web"
    require((web_dir / "BuildWasm.py").is_file(), "Missing tools/web/BuildWasm.py")

    android_dir = ROOT / "tools" / "android"
    android_scripts = [p for p in android_dir.iterdir()
                       if p.is_file() and p.suffix in (".py", ".sh", ".ps1", ".bat", ".cmd")]
    require(android_scripts and all(p.suffix == ".py" for p in android_scripts),
            "All scripts in tools/android/ must be Python (.py)")
    for name in ("BuildAndroid.py", "check_android_neon.py"):
        require((android_dir / name).is_file(), f"Missing tools/android/{name}")

    apple_dir = ROOT / "tools" / "apple"
    for name in ("PrepareApple.py", "BuildApple.py", "BuildIOS.py"):
        require((apple_dir / name).is_file(), f"Missing tools/apple/{name}")

    validate_fork_retained_git_safety()
    print(f"[Kotonoha] OK: {len(rows)} CMake games; {len(schemes)} existing Xcode "
          f"schemes; Xcode pending: {', '.join(sorted(pending_xcode)) or 'none'}")


if __name__ == "__main__":
    try:
        validate()
    except (ValueError, OSError, ET.ParseError, subprocess.CalledProcessError) as exc:
        print(f"[Kotonoha] Validation failed: {exc}", file=sys.stderr)
        sys.exit(1)
