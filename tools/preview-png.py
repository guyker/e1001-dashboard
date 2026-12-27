"""Convert preview PBM frames to PNG and build a labelled contact sheet.

Usage: preview-png.py <preview-dir> <contact-sheet.png>

Every <name>.pbm in <preview-dir> becomes <name>.png (and the PBM is removed). The contact
sheet shows each dashboard screen at half size with its file name, system screens last.
"""

import sys
from pathlib import Path

from PIL import Image, ImageDraw

SCALE = 2
COLUMNS = 3
LABEL_HEIGHT = 24
GAP = 16
# Same order as core::kAllSampleStates; unknown states sort last.
STATE_ORDER = ["ok", "stale", "failed", "error", "low_battery"]


def sort_key(path: Path):
    if path.stem.startswith("system-"):
        return (1, path.stem, 0)
    dashboard, _, state = path.stem.partition("-")
    rank = STATE_ORDER.index(state) if state in STATE_ORDER else len(STATE_ORDER)
    return (0, dashboard, rank)


def main() -> int:
    if len(sys.argv) != 3:
        print(__doc__, file=sys.stderr)
        return 2
    preview_dir = Path(sys.argv[1])
    sheet_path = Path(sys.argv[2])

    frames = sorted(preview_dir.glob("*.pbm"), key=sort_key)
    if not frames:
        print(f"No PBM frames in {preview_dir}", file=sys.stderr)
        return 1

    thumbnails = []
    for pbm in frames:
        image = Image.open(pbm).convert("L")
        image.save(pbm.with_suffix(".png"))
        pbm.unlink()
        if pbm.stem != "system-icons":
            thumbnails.append((pbm.stem, image.resize((image.width // SCALE, image.height // SCALE), Image.LANCZOS)))

    cell_w = thumbnails[0][1].width
    cell_h = thumbnails[0][1].height + LABEL_HEIGHT
    rows = (len(thumbnails) + COLUMNS - 1) // COLUMNS
    sheet = Image.new("L", (COLUMNS * (cell_w + GAP) + GAP, rows * (cell_h + GAP) + GAP), 200)
    draw = ImageDraw.Draw(sheet)
    for index, (name, thumb) in enumerate(thumbnails):
        x = GAP + (index % COLUMNS) * (cell_w + GAP)
        y = GAP + (index // COLUMNS) * (cell_h + GAP)
        draw.text((x, y + 4), name, fill=0)
        sheet.paste(thumb, (x, y + LABEL_HEIGHT))
        draw.rectangle((x - 1, y + LABEL_HEIGHT - 1, x + cell_w, y + cell_h), outline=0)
    sheet.save(sheet_path)
    print(sheet_path)
    return 0


if __name__ == "__main__":
    sys.exit(main())
