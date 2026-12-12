#!/usr/bin/env python3
"""Turn station logo pictures into the BMPs Home's Radio page loads.

Home looks for \\SDMMC\\Home\\Radio\\<name>.bmp (24-bit BMP; Windows CE's SHLoadDIBitmap reads only BMP).
Save each logo (PNG, JPG, WEBP, GIF...) into one folder, named after the station's file name below
(e.g. fun_radio.png), then run:

    python3 tools/radio_logos.py <folder with the pictures> <SD card>/Home/Radio

Each picture is fitted into a 96 x 96 square on black (transparent parts become black) and written as
<name>.bmp. Pictures whose names are not in the list are converted too (the name stays), so a station Home
does not know yet only needs a matching entry in KNOWN (apps/home/home.c). Needs Pillow (pip install pillow).
"""
import sys
from pathlib import Path

NAMES = {  # file name -> station (KNOWN in apps/home/home.c)
    "radio_fm": "Rádio_FM 89.3", "radio_wien": "Radio Wien 89.9", "oe1": "Ö1 92.0", "radio_lumen": "Rádio Lumen 93.8",
    "fun_radio": "Fun Rádio 94.3", "radio_slovensko": "Rádio Slovensko 96.6", "radio_regina_zapad": "Rádio Regina Západ 99.3",
    "oe3": "Hitradio Ö3 99.9", "radio_vlna": "Rádio Vlna 101.8", "fm4": "FM4 103.8", "radio_devin": "Rádio Devín 104.4",
    "europa_2": "Europa 2 104.8", "kronehit": "Kronehit 105.8", "radio_melody": "Rádio Melody 106.6", "radio_expres": "Rádio Expres 107.6",
    "radio_viva": "Rádio Viva 93.3 / 94.9 / 101.1 (not in the default list)",
}
SIZE = 96   # the Radio page's logo box (100 x 100) less its 2 px border: drawn 1:1


def convert(src: Path, dst_dir: Path) -> Path:
    from PIL import Image
    im = Image.open(src)
    im = im.convert("RGBA")
    im.thumbnail((SIZE, SIZE), Image.LANCZOS)
    out = Image.new("RGB", (SIZE, SIZE), (0, 0, 0))
    out.paste(im, ((SIZE - im.width) // 2, (SIZE - im.height) // 2), im)
    from PIL import ImageDraw  # round the corners (black, like the page) so the box's rounded border shows
    mask = Image.new("L", (SIZE, SIZE), 0)
    ImageDraw.Draw(mask).rounded_rectangle([0, 0, SIZE - 1, SIZE - 1], radius=11, fill=255)
    out = Image.composite(out, Image.new("RGB", (SIZE, SIZE), (0, 0, 0)), mask)
    dst = dst_dir / (src.stem.lower() + ".bmp")
    out.save(dst, "BMP")
    return dst


def main() -> int:
    if len(sys.argv) != 3:
        print(__doc__)
        print("File names:")
        for k, v in NAMES.items():
            print(f"  {k:20} {v}")
        return 2
    src_dir, dst_dir = Path(sys.argv[1]), Path(sys.argv[2])
    dst_dir.mkdir(parents=True, exist_ok=True)
    done = set()
    for f in sorted(src_dir.iterdir()):
        if f.suffix.lower() not in (".png", ".jpg", ".jpeg", ".webp", ".gif", ".bmp"):
            continue
        try:
            d = convert(f, dst_dir)
        except Exception as e:  # a broken file should not stop the rest
            print(f"skip {f.name}: {e}")
            continue
        done.add(f.stem.lower())
        print(f"{f.name} -> {d}" + ("" if f.stem.lower() in NAMES else "  (not in Home's station list)"))
    missing = [k for k in NAMES if k not in done]
    if missing:
        print("No picture yet for: " + ", ".join(missing))
    return 0


if __name__ == "__main__":
    sys.exit(main())
