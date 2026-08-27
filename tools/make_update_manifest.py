#!/usr/bin/env python3
"""Create the manifest consumed by SourceTX OTA."""

from __future__ import annotations

import argparse
import hashlib
import json
import re
from pathlib import Path


VERSION_PATTERN = re.compile(r"^[0-9]+\.[0-9]+(?:\.[0-9]+)?$")
DEFINE_PATTERN = re.compile(
    r'^#define\s+([A-Z0-9_]+)\s+"([^"]*)"\s*$', re.MULTILINE
)
REQUIRED_RELEASE_KEYS = {
    "SOURCETX_PRODUCT_NAME",
    "SOURCETX_FIRMWARE_VERSION",
    "SOURCETX_HARDWARE_ID",
    "SOURCETX_UPDATE_REPOSITORY",
}


def load_release_config(path: Path) -> dict[str, str]:
    if not path.is_file():
        raise SystemExit(f"Release configuration not found: {path}")
    values = dict(DEFINE_PATTERN.findall(path.read_text(encoding="utf-8")))
    missing = sorted(REQUIRED_RELEASE_KEYS - values.keys())
    if missing:
        raise SystemExit(
            f"Release configuration is missing: {', '.join(missing)}"
        )
    return values


def parse_args() -> argparse.Namespace:
    parser = argparse.ArgumentParser()
    parser.add_argument("--version")
    parser.add_argument("--firmware", required=True, type=Path)
    parser.add_argument("--signature", required=True)
    parser.add_argument("--repository")
    parser.add_argument("--tag", required=True)
    parser.add_argument("--output", required=True, type=Path)
    parser.add_argument("--hardware")
    parser.add_argument(
        "--channel", choices=("stable", "experimental"), default="stable"
    )
    parser.add_argument(
        "--release-config",
        type=Path,
        default=Path("include/ReleaseConfig.h"),
    )
    return parser.parse_args()


def main() -> None:
    args = parse_args()
    release = load_release_config(args.release_config)
    version = release["SOURCETX_FIRMWARE_VERSION"]
    repository = release["SOURCETX_UPDATE_REPOSITORY"]
    if args.version is not None and args.version != version:
        raise SystemExit(
            f"Requested version {args.version} does not match {version}"
        )
    if args.repository is not None and args.repository != repository:
        raise SystemExit(
            f"Requested repository {args.repository} does not match "
            f"{repository}"
        )
    if not VERSION_PATTERN.fullmatch(version):
        raise SystemExit(f"Invalid SourceTX version: {version}")
    if args.tag != f"v{version}":
        raise SystemExit(
            f"Release tag {args.tag} does not match firmware v{version}"
        )
    if not args.firmware.is_file():
        raise SystemExit(f"Firmware not found: {args.firmware}")

    digest = hashlib.sha256(args.firmware.read_bytes()).hexdigest()
    base_url = (
        f"https://github.com/{repository}/releases/download/{args.tag}"
    )
    hardware = args.hardware or release["SOURCETX_HARDWARE_ID"]
    if not re.fullmatch(r"[a-z0-9][a-z0-9-]*", hardware):
        raise SystemExit(f"Invalid SourceTX hardware identity: {hardware}")

    manifest = {
        "schema": 2,
        "product": release["SOURCETX_PRODUCT_NAME"],
        "hardware": hardware,
        "channel": args.channel,
        "version": version,
        "size": args.firmware.stat().st_size,
        "sha256": digest,
        "firmware_url": f"{base_url}/{args.firmware.name}",
        "signature_url": f"{base_url}/{args.signature}",
        "release_url": f"https://github.com/{repository}/releases/tag/{args.tag}",
    }
    args.output.parent.mkdir(parents=True, exist_ok=True)
    args.output.write_text(
        json.dumps(manifest, indent=2, sort_keys=True) + "\n",
        encoding="utf-8",
    )


if __name__ == "__main__":
    main()
