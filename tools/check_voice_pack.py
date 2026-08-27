#!/usr/bin/env python3
"""Validate a SourceTX DFPlayer `/01` prompt folder before copying it."""

from __future__ import annotations

import argparse
import re
from pathlib import Path


REQUIRED_TRACKS = set(range(1, 49)) | set(range(100, 132))
RESERVED_TRACKS = set(range(49, 100))
TRACK_NAME = re.compile(r"^(\d{3})\.mp3$", re.IGNORECASE)


def main() -> None:
    parser = argparse.ArgumentParser()
    parser.add_argument("folder", type=Path, help="Folder containing 001.mp3 etc.")
    args = parser.parse_args()
    if not args.folder.is_dir():
        raise SystemExit(f"Voice prompt folder not found: {args.folder}")

    found: set[int] = set()
    invalid: list[str] = []
    duplicates: list[int] = []
    for entry in sorted(args.folder.iterdir()):
        if not entry.is_file():
            continue
        match = TRACK_NAME.fullmatch(entry.name)
        if match is None:
            invalid.append(entry.name)
            continue
        track = int(match.group(1))
        if track in found:
            duplicates.append(track)
        found.add(track)

    missing = sorted(REQUIRED_TRACKS - found)
    occupied_reserved = sorted(RESERVED_TRACKS & found)
    print(
        f"Voice pack: {len(found)} numbered MP3 files; "
        f"{len(missing)} required tracks missing"
    )
    problems: list[str] = []
    if missing:
        problems.append("missing: " + ", ".join(f"{track:03d}" for track in missing))
    if duplicates:
        problems.append(
            "duplicate track numbers: " +
            ", ".join(f"{track:03d}" for track in duplicates)
        )
    if occupied_reserved:
        problems.append(
            "reserved tracks 049-099 are occupied: " +
            ", ".join(f"{track:03d}" for track in occupied_reserved)
        )
    if invalid:
        problems.append("unexpected file names: " + ", ".join(invalid))
    if problems:
        raise SystemExit("Voice pack validation failed\n- " + "\n- ".join(problems))
    print("SourceTX voice pack contract verified")


if __name__ == "__main__":
    main()
