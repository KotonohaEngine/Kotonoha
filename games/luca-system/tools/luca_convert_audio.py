#!/usr/bin/env python3
"""Convert extracted LucaSystem audio without modifying source files."""

import argparse
from pathlib import Path
import shutil
import subprocess
import tempfile


def convert(source: Path, destination: Path, mode: str, ffmpeg: str) -> None:
    codec = "libmp3lame" if mode == "mp3" else "libvorbis"
    # Explicit formats allow a staging path without its final extension.
    muxer = "mp3" if mode == "mp3" else "ogg"
    subprocess.run(
        [ffmpeg, "-nostdin", "-hide_banner", "-loglevel", "error", "-n",
         "-i", str(source), "-map", "0:a:0", "-vn", "-c:a", codec,
         "-q:a", "4", "-f", muxer, str(destination)],
        check=True,
    )


def run(source: Path, destination: Path, mode: str, ffmpeg: str) -> int:
    if not source.exists():
        raise ValueError("Input does not exist")
    if destination.exists() or destination.is_symlink():
        raise ValueError("Output must not exist")
    if not destination.parent.is_dir():
        raise ValueError("Output parent must exist")
    suffix = ".mp3" if mode == "mp3" else ".ogg"
    if source.is_dir():
        inputs = sorted(p for p in source.iterdir() if p.is_file()
                        and p.suffix.lower() in {".ogg", ".wav", ".mp3",
                                                ".flac", ".bin", ".opus"})
        if not inputs:
            raise ValueError("No supported input audio files")
        names = [p.stem + suffix for p in inputs]
        if len({n.casefold() for n in names}) != len(names):
            raise ValueError("Multiple inputs have the same output name")
        with tempfile.TemporaryDirectory(dir=destination.parent) as temp:
            stage = Path(temp) / "audio"
            stage.mkdir()
            for path, name in zip(inputs, names):
                convert(path, stage / name, mode, ffmpeg)
            if destination.exists() or destination.is_symlink():
                raise ValueError("Output appeared during conversion")
            stage.rename(destination)
        return len(inputs)
    if not source.is_file() or destination.suffix.lower() != suffix:
        raise ValueError("Output file extension must match the requested format")
    with tempfile.TemporaryDirectory(dir=destination.parent) as temp:
        stage = Path(temp) / ("audio" + suffix)
        convert(source, stage, mode, ffmpeg)
        if destination.exists() or destination.is_symlink():
            raise ValueError("Output appeared during conversion")
        stage.rename(destination)
    return 1


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("source", type=Path)
    parser.add_argument("destination", type=Path)
    parser.add_argument("--to", choices=["mp3", "native"], required=True)
    parser.add_argument("--ffmpeg", default="ffmpeg")
    args = parser.parse_args()
    try:
        ffmpeg = shutil.which(args.ffmpeg)
        if not ffmpeg:
            raise ValueError("FFmpeg executable not found")
        count = run(args.source.resolve(), args.destination.absolute(),
                    args.to, ffmpeg)
        print(f"Converted {count} audio file(s)")
        return 0
    except (OSError, ValueError, subprocess.CalledProcessError) as error:
        parser.exit(1, f"luca_convert_audio: {error}\n")


if __name__ == "__main__":
    raise SystemExit(main())
