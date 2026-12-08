#!/usr/bin/env python3
"""Stage a CPython 3.14 static Emscripten build for the Ren'Py VM."""

from __future__ import annotations

import argparse
import os
import shutil
import subprocess
import zipfile
from pathlib import Path


def stage(source: Path, build: Path, prefix: Path, output: Path) -> None:
    python_archive = build / "python" / "libpython3.14.a"
    pyconfig = build / "python" / "pyconfig.h"
    python_stdlib = build / "python" / "python3.14.zip"
    hacl_objects = [
        build / "python" / "Modules" / "_hacl" / f"{name}.o"
        for name in (
            "Hacl_Hash_MD5",
            "Hacl_Hash_SHA1",
            "Hacl_Hash_SHA2",
            "Hacl_Hash_SHA3",
            "Hacl_Hash_Blake2s",
            "Hacl_Hash_Blake2b",
            "Lib_Memzero0",
        )
    ]
    hacl_archive = build / "python" / "libhacl.a"
    emar = shutil.which("emar")
    if not emar:
        raise RuntimeError("emar not found; activate the Emscripten SDK first")
    for obj in hacl_objects:
        if not obj.is_file():
            raise FileNotFoundError(f"Required CPython HACL object missing: {obj}")
    subprocess.run(
        [emar, "rcs", str(hacl_archive), *(str(obj) for obj in hacl_objects)],
        check=True,
    )
    dependencies = {
        "libffi.a": prefix / "lib" / "libffi.a",
        "libmpdec.a": prefix / "lib" / "libmpdec.a",
        "libhacl.a": hacl_archive,
        "libexpat.a": build / "python" / "Modules" / "expat" / "libexpat.a",
    }
    required_files = [
        python_archive,
        pyconfig,
        python_stdlib,
        *dependencies.values(),
    ]
    for required in required_files:
        if not required.is_file():
            raise FileNotFoundError(f"Required CPython build artifact missing: {required}")

    include = output / "include" / "python3.14"
    libraries = output / "lib"
    include.mkdir(parents=True, exist_ok=True)
    libraries.mkdir(parents=True, exist_ok=True)
    shutil.copytree(source / "Include", include, dirs_exist_ok=True)
    shutil.copy2(pyconfig, include / "pyconfig.h")
    staged_python_archive = libraries / python_archive.name
    shutil.copy2(python_archive, staged_python_archive)
    # CPython 3.14's Emscripten syscalls object implements asynchronous WASI
    # fd_read/poll with __externref_t (WebAssembly reference values). Binaryen's
    # Asyncify pass rejects those types, while Kotonoha suspends through
    # Asyncify. The object is not needed by the game runtime; Emscripten's
    # synchronous libc syscall implementations remain available. Strip it only
    # from the staged copy, never from the upstream build archive.
    members = subprocess.run(
        [emar, "t", str(staged_python_archive)],
        check=True,
        capture_output=True,
        text=True,
    ).stdout.splitlines()
    syscall_member = "emscripten_syscalls.o"
    if syscall_member not in members:
        raise RuntimeError(
            "Expected CPython Emscripten syscall object was not found in "
            f"{python_archive}; review the Asyncify compatibility workaround"
        )
    subprocess.run(
        [emar, "d", str(staged_python_archive), syscall_member],
        check=True,
    )
    remaining_members = subprocess.run(
        [emar, "t", str(staged_python_archive)],
        check=True,
        capture_output=True,
        text=True,
    ).stdout.splitlines()
    if syscall_member in remaining_members:
        raise RuntimeError(
            f"Failed to remove {syscall_member} from staged CPython archive"
        )
    print(
        "Removed CPython's externref-based async syscall overrides from the "
        "staged archive; Emscripten libc syscalls remain available"
    )
    for name, path in dependencies.items():
        shutil.copy2(path, libraries / name)

    zip_path = libraries / "python314.zip"
    shutil.copy2(python_stdlib, zip_path)
    source_zip = libraries / "python314-source.zip"
    with zipfile.ZipFile(zip_path) as archive:
        bad_member = archive.testzip()
        if bad_member:
            raise RuntimeError(
                f"Corrupt CPython stdlib member in {zip_path}: {bad_member}"
            )
        with zipfile.ZipFile(source_zip, "w", zipfile.ZIP_DEFLATED) as sources:
            for member in archive.namelist():
                if not member.endswith(".pyc"):
                    continue
                relative_source = Path(member[:-1])
                source_file = source / "Lib" / relative_source
                if source_file.is_file():
                    sources.write(source_file, relative_source.as_posix())
    with zipfile.ZipFile(source_zip) as archive:
        has_encodings = "encodings/__init__.py" in archive.namelist()
    if not has_encodings:
        raise RuntimeError(
            f"CPython stdlib source archive is missing encodings: {source_zip}"
        )
    os.replace(source_zip, zip_path)
    print(
        "Staged CPython 3.14 Emscripten runtime: "
        f"libpython={python_archive.stat().st_size} bytes, "
        f"stdlib_source_zip={zip_path.stat().st_size} bytes"
    )


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--source", type=Path, required=True,
                        help="CPython source checkout")
    parser.add_argument("--build", type=Path, required=True,
                        help="CPython cross-build/wasm32-emscripten/build")
    parser.add_argument("--prefix", type=Path, required=True,
                        help="CPython cross-build/wasm32-emscripten/prefix")
    parser.add_argument(
        "--output",
        type=Path,
        required=True,
        help=(
            "Staging directory used by "
            "KOTONOHA_RENPY_EMSCRIPTEN_PYTHON_ROOT"
        ),
    )
    args = parser.parse_args()
    stage(args.source.resolve(), args.build.resolve(), args.prefix.resolve(),
          args.output.resolve())


if __name__ == "__main__":
    main()
