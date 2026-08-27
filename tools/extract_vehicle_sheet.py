from collections import deque
from pathlib import Path
import sys

import numpy as np
from PIL import Image


# Source boxes for the fixed 1448x1086 vehicle sheet.
VEHICLES = (
    ("buggy_orange", (12, 8, 478, 302)),
    ("monster_blue", (463, 8, 963, 314)),
    ("short_course_red", (932, 12, 1438, 309)),
    ("touring_blue", (12, 301, 480, 570)),
    ("drift_purple", (452, 306, 925, 576)),
    ("crawler_tan", (930, 297, 1438, 596)),
    ("monster_flame", (12, 568, 467, 842)),
    ("buggy_blue", (447, 560, 930, 846)),
    ("trail_truck_tan", (932, 568, 1438, 849)),
    ("rally_red", (397, 820, 1005, 1078)),
)


def background_candidate(rgb: np.ndarray) -> np.ndarray:
    """Return pixels compatible with the checkerboard and its gray shadow."""
    minimum = rgb.min(axis=2)
    maximum = rgb.max(axis=2)
    # Flood low-saturation exterior shadows without crossing vehicle outlines.
    return (minimum >= 140) & ((maximum - minimum) <= 24)


def exterior_background(candidate: np.ndarray) -> np.ndarray:
    """Flood only checkerboard connected to a crop edge, preserving white paint."""
    height, width = candidate.shape
    exterior = np.zeros((height, width), dtype=bool)
    queue: deque[tuple[int, int]] = deque()

    def seed(y: int, x: int) -> None:
        if candidate[y, x] and not exterior[y, x]:
            exterior[y, x] = True
            queue.append((y, x))

    for x in range(width):
        seed(0, x)
        seed(height - 1, x)
    for y in range(height):
        seed(y, 0)
        seed(y, width - 1)

    while queue:
        y, x = queue.popleft()
        for dy in (-1, 0, 1):
            for dx in (-1, 0, 1):
                if dx == 0 and dy == 0:
                    continue
                ny, nx = y + dy, x + dx
                if (
                    0 <= ny < height
                    and 0 <= nx < width
                    and candidate[ny, nx]
                    and not exterior[ny, nx]
                ):
                    exterior[ny, nx] = True
                    queue.append((ny, nx))
    return exterior


def remove_tiny_components(pixels: np.ndarray) -> None:
    """Discard crop overlap specks without dropping real detached RC parts."""
    occupied = pixels[:, :, 3] > 0
    height, width = occupied.shape
    visited = np.zeros((height, width), dtype=bool)
    components: list[list[tuple[int, int]]] = []
    for y in range(height):
        for x in range(width):
            if not occupied[y, x] or visited[y, x]:
                continue
            component: list[tuple[int, int]] = []
            queue: deque[tuple[int, int]] = deque([(y, x)])
            visited[y, x] = True
            while queue:
                cy, cx = queue.popleft()
                component.append((cy, cx))
                for dy in (-1, 0, 1):
                    for dx in (-1, 0, 1):
                        if dx == 0 and dy == 0:
                            continue
                        ny, nx = cy + dy, cx + dx
                        if (
                            0 <= ny < height
                            and 0 <= nx < width
                            and occupied[ny, nx]
                            and not visited[ny, nx]
                        ):
                            visited[ny, nx] = True
                            queue.append((ny, nx))
            components.append(component)

    if not components:
        return
    minimum_size = max(20, int(max(map(len, components)) * 0.01))
    for component in components:
        if len(component) >= minimum_size:
            continue
        for y, x in component:
            pixels[y, x, :3] = 0
            pixels[y, x, 3] = 0


def extract(source: Image.Image, box: tuple[int, int, int, int]) -> Image.Image:
    crop = source.crop(box).convert("RGBA")
    pixels = np.asarray(crop).copy()
    exterior = exterior_background(background_candidate(pixels[:, :, :3]))
    pixels[exterior, :3] = 0
    pixels[exterior, 3] = 0
    remove_tiny_components(pixels)

    alpha = pixels[:, :, 3]
    nonempty = np.argwhere(alpha > 0)
    if nonempty.size == 0:
        raise RuntimeError(f"no vehicle pixels found inside crop {box}")
    y0, x0 = nonempty.min(axis=0)
    y1, x1 = nonempty.max(axis=0) + 1
    padding = 6
    x0 = max(0, int(x0) - padding)
    y0 = max(0, int(y0) - padding)
    x1 = min(crop.width, int(x1) + padding)
    y1 = min(crop.height, int(y1) + padding)
    return Image.fromarray(pixels, "RGBA").crop((x0, y0, x1, y1))


def main() -> None:
    if len(sys.argv) != 3:
        raise SystemExit(
            "usage: extract_vehicle_sheet.py input-sheet.png output-directory"
        )
    input_path = Path(sys.argv[1])
    output_directory = Path(sys.argv[2])
    output_directory.mkdir(parents=True, exist_ok=True)
    source = Image.open(input_path).convert("RGB")
    if source.size != (1448, 1086):
        raise SystemExit(f"unexpected concept-sheet size: {source.size}")

    for name, box in VEHICLES:
        output = output_directory / f"source_tx_modern_{name}.png"
        extract(source, box).save(output)
        print(output)


if __name__ == "__main__":
    main()
