#!/usr/bin/env python3
"""Validate the inputs used to build and publish a SourceTX release."""

from __future__ import annotations

import argparse
import ast
import json
import re
import subprocess
import sys
import tempfile
from pathlib import Path


ROOT = Path(__file__).resolve().parents[1]
REQUIRED_FILES = (
    "platformio.ini",
    "include/ReleaseConfig.h",
    "include/SourceTxUpdateKey.h",
    "keys/SourceTX-release-public.pem",
    "sourcetx_ota.csv",
    "sourcetx_recovery_build.csv",
    "sourcetx_usb.csv",
    "sourcetx_ota_8mb.csv",
    "sourcetx_ota_16mb.csv",
    "tools/make_update_manifest.py",
    "tools/make_factory_manifest.py",
    "tools/package_4mb_factory.py",
    "tools/build_4mb_factory.ps1",
)
DEFINE = re.compile(r'^#define\s+([A-Z0-9_]+)\s+"([^"]*)"\s*$', re.MULTILINE)
IGNORED_DIRECTORIES = {
    ".git", ".pio", ".vscode", "__pycache__", "diagnostics", "dist", "tmp"
}


def fail(errors: list[str], message: str) -> None:
    errors.append(message)


def release_values() -> dict[str, str]:
    source = (ROOT / "include/ReleaseConfig.h").read_text(encoding="utf-8")
    return dict(DEFINE.findall(source))


def embedded_public_key() -> str:
    source = (ROOT / "include/SourceTxUpdateKey.h").read_text(encoding="utf-8")
    match = re.search(
        r"#define\s+SOURCETX_UPDATE_PUBLIC_KEY_PEM\s+"
        r"((?:\\\r?\n\s*\"(?:\\.|[^\"\\])*\"\s*)+)",
        source,
    )
    if match is None:
        return ""
    return "".join(
        ast.literal_eval(item)
        for item in re.findall(r'\"(?:\\.|[^\"\\])*\"', match.group(1))
    )


def repository_files():
    for path in ROOT.rglob("*"):
        if not path.is_file():
            continue
        relative = path.relative_to(ROOT)
        if any(part in IGNORED_DIRECTORIES for part in relative.parts):
            continue
        yield path


def check_dependencies(errors: list[str]) -> None:
    platformio = (ROOT / "platformio.ini").read_text(encoding="utf-8")
    if re.search(r"@[\^~*]|@\s*(?:latest|develop)\b", platformio):
        fail(errors, "platformio.ini contains a ranged or floating dependency")
    platform_match = re.search(r"^platform\s*=\s*(\S+)$", platformio, re.MULTILINE)
    if platform_match is None or "/download/" not in platform_match.group(1):
        fail(errors, "The ESP32 platform is not pinned to an immutable release URL")


def check_public_key(errors: list[str]) -> None:
    embedded = embedded_public_key()
    public_key_path = ROOT / "keys/SourceTX-release-public.pem"
    if not embedded.startswith("-----BEGIN PUBLIC KEY-----\n"):
        fail(errors, "The embedded OTA public key is missing or malformed")
        return
    if public_key_path.is_file():
        public_key = public_key_path.read_text(encoding="ascii")
        if public_key != embedded:
            fail(errors, "The release public key differs from the firmware key")


def run_manifest_tool(script: str, artifact: Path, output: Path, version: str) -> dict:
    signature = artifact.name + ".sig"
    command = [
        sys.executable,
        str(ROOT / "tools" / script),
        "--tag", f"v{version}",
        "--signature", signature,
        "--output", str(output),
    ]
    if script == "make_update_manifest.py":
        command.extend(("--firmware", str(artifact)))
    else:
        command.extend(("--factory", str(artifact)))
    subprocess.run(command, cwd=ROOT, check=True, capture_output=True, text=True)
    return json.loads(output.read_text(encoding="utf-8"))


def check_reproducible_metadata(
    errors: list[str], values: dict[str, str]
) -> None:
    version = values.get("SOURCETX_FIRMWARE_VERSION", "")
    try:
        with tempfile.TemporaryDirectory() as folder:
            temporary = Path(folder)
            artifact = temporary / "firmware.bin"
            artifact.write_bytes(b"SourceTX release check\n")
            for script in ("make_update_manifest.py", "make_factory_manifest.py"):
                first = temporary / f"{script}.first.json"
                second = temporary / f"{script}.second.json"
                first_data = run_manifest_tool(script, artifact, first, version)
                second_data = run_manifest_tool(script, artifact, second, version)
                if first.read_bytes() != second.read_bytes():
                    fail(errors, f"{script} does not produce deterministic metadata")
                if first_data != second_data:
                    fail(errors, f"{script} produced inconsistent metadata")
                if first_data.get("version") != version:
                    fail(errors, f"{script} version differs from ReleaseConfig.h")
                if first_data.get("product") != values.get("SOURCETX_PRODUCT_NAME"):
                    fail(errors, f"{script} product differs from ReleaseConfig.h")
                if first_data.get("hardware") != values.get("SOURCETX_HARDWARE_ID"):
                    fail(errors, f"{script} hardware differs from ReleaseConfig.h")
    except (OSError, subprocess.CalledProcessError, json.JSONDecodeError) as exc:
        fail(errors, f"Manifest generation failed: {exc}")


def check_private_keys(errors: list[str]) -> None:
    markers = (
        b"-----BEGIN " + b"PRIVATE KEY-----",
        b"-----BEGIN RSA " + b"PRIVATE KEY-----",
        b"-----BEGIN EC " + b"PRIVATE KEY-----",
    )
    for path in repository_files():
        try:
            data = path.read_bytes()
        except OSError:
            continue
        if any(marker in data for marker in markers):
            fail(errors, f"Private key material found in {path.relative_to(ROOT)}")


def main() -> None:
    parser = argparse.ArgumentParser()
    parser.add_argument("--release-version")
    args = parser.parse_args()
    errors: list[str] = []

    for relative in REQUIRED_FILES:
        if not (ROOT / relative).is_file():
            fail(errors, f"Required release input is missing: {relative}")

    if errors:
        for error in errors:
            print(f"ERROR: {error}")
        raise SystemExit(f"Release checks failed with {len(errors)} error(s)")

    values = release_values()
    version = values.get("SOURCETX_FIRMWARE_VERSION", "")
    if not re.fullmatch(r"[0-9]+\.[0-9]+(?:\.[0-9]+)?", version):
        fail(errors, f"Invalid firmware version: {version!r}")
    if args.release_version is not None and args.release_version != version:
        fail(errors, f"Requested release {args.release_version} does not match firmware {version}")

    check_dependencies(errors)
    check_public_key(errors)
    check_reproducible_metadata(errors, values)
    check_private_keys(errors)

    if errors:
        for error in errors:
            print(f"ERROR: {error}")
        raise SystemExit(f"Release checks failed with {len(errors)} error(s)")
    print(f"SourceTX v{version} release inputs passed")


if __name__ == "__main__":
    main()
