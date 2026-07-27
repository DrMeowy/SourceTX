#!/usr/bin/env python3
"""Create the small, deterministic manifest consumed by SourceTX OTA."""

from __future__ import annotations

import argparse
import hashlib
import json
import re
from pathlib import Path


HARDWARE_ID = "sourcetx-s3-st7796-ft6x36"
VERSION_PATTERN = re.compile(r"^[0-9]+\.[0-9]+(?:\.[0-9]+)?$")


def parse_args() -> argparse.Namespace:
    parser = argparse.ArgumentParser()
    parser.add_argument("--version", required=True)
    parser.add_argument("--firmware", required=True, type=Path)
    parser.add_argument("--signature", required=True)
    parser.add_argument("--repository", required=True)
    parser.add_argument("--tag", required=True)
    parser.add_argument("--output", required=True, type=Path)
    return parser.parse_args()


def main() -> None:
    args = parse_args()
    if not VERSION_PATTERN.fullmatch(args.version):
        raise SystemExit(f"Invalid SourceTX version: {args.version}")
    if not args.firmware.is_file():
        raise SystemExit(f"Firmware not found: {args.firmware}")

    digest = hashlib.sha256(args.firmware.read_bytes()).hexdigest()
    base_url = (
        f"https://github.com/{args.repository}/releases/download/{args.tag}"
    )
    manifest = {
        "schema": 1,
        "product": "SourceTX",
        "hardware": HARDWARE_ID,
        "channel": "stable",
        "version": args.version,
        "size": args.firmware.stat().st_size,
        "sha256": digest,
        "firmware_url": f"{base_url}/{args.firmware.name}",
        "signature_url": f"{base_url}/{args.signature}",
        "release_url": f"https://github.com/{args.repository}/releases/tag/{args.tag}",
    }
    args.output.parent.mkdir(parents=True, exist_ok=True)
    args.output.write_text(
        json.dumps(manifest, indent=2, sort_keys=True) + "\n",
        encoding="utf-8",
    )


if __name__ == "__main__":
    main()
