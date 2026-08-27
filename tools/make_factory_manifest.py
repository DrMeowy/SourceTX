#!/usr/bin/env python3
"""Create the signed factory-install manifest consumed by SourceTX Companion."""

from __future__ import annotations

import argparse
import hashlib
import json
import re
from pathlib import Path

from make_update_manifest import VERSION_PATTERN, load_release_config


REQUIRED_FACTORY_KEYS = {
    "SOURCETX_FACTORY_CHIP",
    "SOURCETX_FACTORY_FLASH_SIZE",
    "SOURCETX_FACTORY_FLASH_MODE",
    "SOURCETX_FACTORY_FLASH_FREQUENCY",
    "SOURCETX_FACTORY_FLASH_OFFSET",
    "SOURCETX_MINIMUM_COMPANION_VERSION",
}
SAFE_ASSET = re.compile(r"^[A-Za-z0-9][A-Za-z0-9._-]*$")


def parse_args() -> argparse.Namespace:
    parser = argparse.ArgumentParser()
    parser.add_argument("--version")
    parser.add_argument("--factory", required=True, type=Path)
    parser.add_argument("--signature", required=True)
    parser.add_argument("--repository")
    parser.add_argument("--tag", required=True)
    parser.add_argument("--output", required=True, type=Path)
    parser.add_argument("--hardware")
    parser.add_argument(
        "--channel", choices=("stable", "experimental"), default="stable"
    )
    parser.add_argument("--chip")
    parser.add_argument("--flash-size")
    parser.add_argument("--flash-mode")
    parser.add_argument("--flash-frequency")
    parser.add_argument("--flash-offset")
    parser.add_argument("--minimum-companion-version")
    parser.add_argument(
        "--release-config",
        type=Path,
        default=Path("include/ReleaseConfig.h"),
    )
    return parser.parse_args()


def main() -> None:
    args = parse_args()
    release = load_release_config(args.release_config)
    overrides = {
        "SOURCETX_FACTORY_CHIP": args.chip,
        "SOURCETX_FACTORY_FLASH_SIZE": args.flash_size,
        "SOURCETX_FACTORY_FLASH_MODE": args.flash_mode,
        "SOURCETX_FACTORY_FLASH_FREQUENCY": args.flash_frequency,
        "SOURCETX_FACTORY_FLASH_OFFSET": args.flash_offset,
        "SOURCETX_MINIMUM_COMPANION_VERSION": args.minimum_companion_version,
    }
    missing = sorted(
        key for key in REQUIRED_FACTORY_KEYS
        if not overrides[key] and key not in release
    )
    if missing:
        raise SystemExit(
            f"Release configuration is missing: {', '.join(missing)}"
        )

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
    if not args.factory.is_file():
        raise SystemExit(f"Factory image not found: {args.factory}")
    if not SAFE_ASSET.fullmatch(args.factory.name):
        raise SystemExit(f"Unsafe factory asset name: {args.factory.name}")
    if not SAFE_ASSET.fullmatch(args.signature):
        raise SystemExit(f"Unsafe signature asset name: {args.signature}")

    hardware = args.hardware or release["SOURCETX_HARDWARE_ID"]
    if not re.fullmatch(r"[a-z0-9][a-z0-9-]*", hardware):
        raise SystemExit(f"Invalid SourceTX hardware identity: {hardware}")
    target = {
        key: overrides[key] or release[key]
        for key in REQUIRED_FACTORY_KEYS
    }

    digest = hashlib.sha256(args.factory.read_bytes()).hexdigest()
    base_url = (
        f"https://github.com/{repository}/releases/download/{args.tag}"
    )
    manifest = {
        "schema": 1,
        "product": release["SOURCETX_PRODUCT_NAME"],
        "hardware": hardware,
        "channel": args.channel,
        "version": version,
        "chip": target["SOURCETX_FACTORY_CHIP"],
        "flash_size": target["SOURCETX_FACTORY_FLASH_SIZE"],
        "flash_mode": target["SOURCETX_FACTORY_FLASH_MODE"],
        "flash_frequency": target["SOURCETX_FACTORY_FLASH_FREQUENCY"],
        "flash_offset": target["SOURCETX_FACTORY_FLASH_OFFSET"],
        "minimum_companion_version": target[
            "SOURCETX_MINIMUM_COMPANION_VERSION"
        ],
        "size": args.factory.stat().st_size,
        "sha256": digest,
        "factory_url": f"{base_url}/{args.factory.name}",
        "signature_url": f"{base_url}/{args.signature}",
        "release_url": (
            f"https://github.com/{repository}/releases/tag/{args.tag}"
        ),
    }
    args.output.parent.mkdir(parents=True, exist_ok=True)
    args.output.write_text(
        json.dumps(manifest, indent=2, sort_keys=True) + "\n",
        encoding="utf-8",
    )


if __name__ == "__main__":
    main()
