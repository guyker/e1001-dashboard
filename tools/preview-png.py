"""Convert preview PBM frames to PNG and build a labelled contact sheet.

Usage: preview-png.py <preview-dir> [contact-sheet.png]
       preview-png.py --diff <before.png> <after.png> <comparison.png>

Every <name>.pbm in <preview-dir> becomes <name>.png (and the PBM is removed). The contact
sheet shows each dashboard screen at half size with its file name, system screens last.
"""

import sys
from pathlib import Path

from PIL import Image, ImageChops, ImageDraw, ImageOps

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
    if len(sys.argv) == 5 and sys.argv[1] == "--diff":
        before = Image.open(sys.argv[2]).convert("L")
        after = Image.open(sys.argv[3]).convert("L")
        if before.size != after.size:
            print("Baseline and current PNG dimensions must match.", file=sys.stderr)
            return 1
        changed = ImageOps.invert(ImageChops.difference(before, after))
        width, height = after.size
        comparison = Image.new("L", (width * 3, height + LABEL_HEIGHT), 255)
        draw = ImageDraw.Draw(comparison)
        for index, (label, panel) in enumerate(
            [("Before", before), ("After", after), ("Changed pixels (dark)", changed)]
        ):
            x = index * width
            draw.text((x + GAP, 4), label, fill=0)
            comparison.paste(panel, (x, LABEL_HEIGHT))
        comparison.save(sys.argv[4])
        print(sys.argv[4])
        return 0
    if len(sys.argv) not in (2, 3):
        print(__doc__, file=sys.stderr)
        return 2
    preview_dir = Path(sys.argv[1])
    sheet_path = Path(sys.argv[2]) if len(sys.argv) == 3 else None

    frames = sorted(preview_dir.glob("*.pbm"), key=sort_key)
    if not frames:
        print(f"No PBM frames in {preview_dir}", file=sys.stderr)
        return 1

    thumbnails = []
    for pbm in frames:
        image = Image.open(pbm).convert("L")
        image.save(pbm.with_suffix(".png"))
        pbm.unlink()
        if sheet_path is not None and pbm.stem != "system-icons":
            thumbnails.append((pbm.stem, image.resize((image.width // SCALE, image.height // SCALE), Image.LANCZOS)))

    if sheet_path is None:
        return 0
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
