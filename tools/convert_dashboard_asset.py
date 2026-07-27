from pathlib import Path
import sys

from PIL import Image


WIDTH = 128
HEIGHT = 82


def rgb565(red: int, green: int, blue: int) -> int:
    return ((red & 0xF8) << 8) | ((green & 0xFC) << 3) | (blue >> 3)


def main() -> None:
    if len(sys.argv) not in (4, 5):
        raise SystemExit(
            "usage: convert_dashboard_asset.py input.png preview.png output.cpp [symbol]"
        )

    source_path = Path(sys.argv[1])
    preview_path = Path(sys.argv[2])
    output_path = Path(sys.argv[3])
    symbol = sys.argv[4] if len(sys.argv) == 5 else "sourceTxDashboardBuggy"
    data_symbol = f"{symbol}Data"

    source = Image.open(source_path).convert("RGBA")
    bounds = source.getbbox()
    if bounds is not None:
        source = source.crop(bounds)
    source.thumbnail((WIDTH, HEIGHT), Image.Resampling.LANCZOS)

    canvas = Image.new("RGBA", (WIDTH, HEIGHT), (0, 0, 0, 0))
    canvas.alpha_composite(
        source,
        ((WIDTH - source.width) // 2, (HEIGHT - source.height) // 2),
    )
    preview_path.parent.mkdir(parents=True, exist_ok=True)
    canvas.save(preview_path)

    color_bytes = bytearray()
    alpha_bytes = bytearray()
    for red, green, blue, alpha in canvas.getdata():
        color = rgb565(red, green, blue)
        color_bytes.extend((color & 0xFF, color >> 8))
        alpha_bytes.append(alpha)
    payload = color_bytes + alpha_bytes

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
        "        LV_COLOR_FORMAT_RGB565A8,\n"
        "        0,\n"
        f"        {WIDTH},\n"
        f"        {HEIGHT},\n"
        f"        {WIDTH * 2},\n"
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
