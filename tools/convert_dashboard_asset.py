from pathlib import Path
import sys

from PIL import Image


DEFAULT_WIDTH = 128
DEFAULT_HEIGHT = 82
PALETTE_COLORS = 256


def main() -> None:
    if len(sys.argv) not in (4, 5, 7):
        raise SystemExit(
            "usage: convert_dashboard_asset.py input.png preview.png "
            "output.cpp [symbol [width height]]"
        )

    source_path = Path(sys.argv[1])
    preview_path = Path(sys.argv[2])
    output_path = Path(sys.argv[3])
    symbol = sys.argv[4] if len(sys.argv) == 5 else "sourceTxDashboardBuggy"
    if len(sys.argv) == 7:
        symbol = sys.argv[4]
        width = int(sys.argv[5])
        height = int(sys.argv[6])
    else:
        width = DEFAULT_WIDTH
        height = DEFAULT_HEIGHT
    if width <= 0 or height <= 0:
        raise SystemExit("image dimensions must be positive")
    data_symbol = f"{symbol}Data"

    source = Image.open(source_path).convert("RGBA")
    bounds = source.getbbox()
    if bounds is not None:
        source = source.crop(bounds)
    source.thumbnail((width, height), Image.Resampling.LANCZOS)

    canvas = Image.new("RGBA", (width, height), (0, 0, 0, 0))
    canvas.alpha_composite(
        source,
        ((width - source.width) // 2, (height - source.height) // 2),
    )
    # LVGL I8: 256-entry BGRA palette followed by pixel indices.
    indexed = canvas.quantize(
        colors=PALETTE_COLORS,
        method=Image.Quantize.FASTOCTREE,
        dither=Image.Dither.NONE,
    )
    preview_path.parent.mkdir(parents=True, exist_ok=True)
    indexed.convert("RGBA").save(preview_path)

    rgba_palette = indexed.getpalette("RGBA")
    if rgba_palette is None or len(rgba_palette) != PALETTE_COLORS * 4:
        raise RuntimeError("Pillow did not return a complete RGBA palette")
    payload = bytearray()
    for offset in range(0, len(rgba_palette), 4):
        red, green, blue, alpha = rgba_palette[offset : offset + 4]
        payload.extend((blue, green, red, alpha))
    payload.extend(indexed.tobytes())

    lines = []
    for offset in range(0, len(payload), 16):
        chunk = payload[offset : offset + 16]
        lines.append("    " + ", ".join(f"0x{value:02X}" for value in chunk) + ",")

    output_path.write_text(
        "#include \"DashboardAssets.h\"\n\n"
        "LV_ATTRIBUTE_MEM_ALIGN\n"
        f"static const uint8_t {data_symbol}[] = {{\n"
        + "\n".join(lines)
        + "\n};\n\n"
        f"const lv_image_dsc_t {symbol} = {{\n"
        "    {\n"
        "        LV_IMAGE_HEADER_MAGIC,\n"
        "        LV_COLOR_FORMAT_I8,\n"
        "        0,\n"
        f"        {width},\n"
        f"        {height},\n"
        f"        {width},\n"
        "        0\n"
        "    },\n"
        f"    {len(payload)},\n"
        f"    {data_symbol},\n"
        "    nullptr,\n"
        "    nullptr\n"
        "};\n",
        encoding="utf-8",
    )


if __name__ == "__main__":
    main()
