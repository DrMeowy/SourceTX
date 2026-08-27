#!/usr/bin/env python3
"""Fail a release build before it consumes the OTA partition reserve."""

from __future__ import annotations

import argparse
from pathlib import Path


def main() -> None:
    parser = argparse.ArgumentParser()
    parser.add_argument("firmware", type=Path)
    parser.add_argument("--max-bytes", type=int, required=True)
    args = parser.parse_args()
    if not args.firmware.is_file():
        raise SystemExit(f"Firmware image not found: {args.firmware}")
    size = args.firmware.stat().st_size
    remaining = args.max_bytes - size
    print(
        f"Firmware size: {size:,} bytes; release budget: "
        f"{args.max_bytes:,} bytes; reserve: {remaining:,} bytes"
    )
    if remaining < 0:
        raise SystemExit("Firmware exceeds the SourceTX OTA release budget")


if __name__ == "__main__":
    main()
