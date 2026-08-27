#!/usr/bin/env python3

from pathlib import Path
import sys


PARTS = (
    (0x000000, "bootloader.bin", 0x008000),
    (0x008000, "partitions.bin", 0x006000),
    (0x00E000, "boot_app0.bin", 0x002000),
    (0x010000, "recovery.bin", 0x180000),
    (0x190000, "firmware.bin", 0x240000),
)


def merge(output: Path, files: dict[str, Path]) -> None:
    image = bytearray()
    for offset, name, limit in PARTS:
        path = files[name]
        data = path.read_bytes()
        if len(data) > limit:
            raise ValueError(
                f"{name} is {len(data)} bytes; partition limit is {limit}"
            )
        end = offset + len(data)
        if len(image) < end:
            image.extend(b"\xff" * (end - len(image)))
        image[offset:end] = data
    output.write_bytes(image)


def main() -> int:
    root = Path(__file__).resolve().parents[1]
    main_build = root / ".pio" / "build" / "esp32s3_supermini_ota"
    recovery_build = root / ".pio" / "build" / "esp32s3_supermini_recovery"
    framework = Path.home() / ".platformio" / "packages" / "framework-arduinoespressif32"
    files = {
        "bootloader.bin": main_build / "bootloader.bin",
        "partitions.bin": main_build / "partitions.bin",
        "boot_app0.bin": framework / "tools" / "partitions" / "boot_app0.bin",
        "recovery.bin": recovery_build / "firmware.bin",
        "firmware.bin": main_build / "firmware.bin",
    }
    missing = [str(path) for path in files.values() if not path.is_file()]
    if missing:
        print("Missing build output:\n" + "\n".join(missing), file=sys.stderr)
        return 1
    output = main_build / "firmware.factory.bin"
    merge(output, files)
    print(f"Factory image: {output} ({output.stat().st_size} bytes)")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
