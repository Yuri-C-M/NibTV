#!/usr/bin/env python3
"""Builds the fonts and the wallpaper pack. Pictures: art/<theme>~<name>.png, any size.
Run with .venv/bin/python (needs Pillow)."""
import pathlib, sys
from PIL import Image, ImageDraw, ImageFont, ImageOps

root = pathlib.Path(__file__).resolve().parent.parent
TTF = "/usr/share/fonts/Adwaita/AdwaitaSans-Regular.ttf"
FONTS = {"caption": (15, "SemiBold", None), "body": (19, "Medium", None),
         "title": (30, "Bold", None), "huge": (68, "Bold", "0123456789:-")}

def make_fonts():
    out = ["#pragma once", "#include <stdint.h>",
           "struct Glyph { uint32_t at; uint8_t w, h, adv; int8_t x, y; };",
           "struct Font { const uint8_t *bits; const Glyph *g; uint8_t ascent, cap; };"]
    for name, (size, weight, only) in FONTS.items():
        font = ImageFont.truetype(TTF, size)
        font.set_variation_by_name(weight)
        bits, table = [], []
        for code in range(32, 127):
            ch = chr(code)
            if only and ch not in only:
                table.append("{0,0,0,0,0,0}")
                continue
            adv = round(font.getlength(ch))
            x0, y0, x1, y1 = font.getbbox(ch, anchor="ls")
            w, h = max(0, x1 - x0), max(0, y1 - y0)
            img = Image.new("L", (max(w, 1), max(h, 1)))
            ImageDraw.Draw(img).text((-x0, -y0), ch, 255, font=font, anchor="ls")
            px = [(v + 8) // 17 for v in img.tobytes()][: w * h]
            at = len(bits)
            px += [0] * (len(px) % 2)
            bits += [px[i] << 4 | px[i + 1] for i in range(0, len(px), 2)]
            table.append(f"{{{at},{w},{h},{adv},{x0},{y0}}}")
        cap = -font.getbbox("H", anchor="ls")[1] if not only else -font.getbbox("0", anchor="ls")[1]
        out.append(f"static const uint8_t {name}Bits[] = {{{','.join(map(str, bits))}}};")
        out.append(f"static const Glyph {name}Glyphs[] = {{{','.join(table)}}};")
        out.append(f"static const Font F_{name.upper()} = {{{name}Bits, {name}Glyphs, {font.getmetrics()[0]}, {cap}}};")
    (root / "src/fonts.h").write_text("\n".join(out) + "\n")


if pathlib.Path(TTF).exists():
    make_fonts()
else:
    print(f"{TTF} not found, keeping the fonts already in src/fonts.h")

# Pictures are shown in the order listed here, then alphabetically.
FIRST = ["retro-82~7-the-journey", "kanagawa~1-kanagawa"]
art = root / "art"
art.mkdir(exist_ok=True)

def pictures():
    return sorted((p for p in art.iterdir() if p.suffix.lower() in (".png", ".jpg", ".jpeg", ".webp")),
                  key=lambda p: (FIRST.index(p.stem) if p.stem in FIRST else len(FIRST), p.stem))

def placeholders():
    """Simple original landscapes, for when there are no wallpapers to use."""
    for name, sky, low, sun, hill in (("dusk", (38, 30, 82), (242, 130, 92), (255, 214, 150), (32, 28, 60)),
                                      ("dawn", (60, 120, 170), (250, 200, 160), (255, 244, 214), (38, 84, 90)),
                                      ("night", (8, 12, 34), (40, 60, 110), (220, 228, 250), (10, 20, 36))):
        img = Image.new("RGB", (240, 240))
        d = ImageDraw.Draw(img)
        for y in range(240):
            d.line([(0, y), (240, y)], fill=tuple(round(a + (b - a) * y / 239) for a, b in zip(sky, low)))
        d.ellipse((132, 64, 188, 120), fill=sun)
        d.polygon([(0, 190), (60, 120), (130, 186), (185, 140), (240, 180), (240, 240), (0, 240)], fill=hill)
        d.polygon([(0, 215), (100, 170), (240, 222), (240, 240), (0, 240)], fill=tuple(v * 3 // 5 for v in hill))
        img.save(art / f"nib~{name}.png")

files = pictures()
if not files:
    placeholders()
    files = pictures()
if len(files) > 26:
    sys.exit("more than 26 pictures will not fit in the flash")

BAYER = [0, 8, 2, 10, 12, 4, 14, 6, 3, 11, 1, 9, 15, 7, 13, 5]
pack = bytearray()
names = []
for f in files:
    img = ImageOps.fit(Image.open(f).convert("RGB"), (240, 240), Image.LANCZOS)
    px = img.load()
    for y in range(240):
        for x in range(240):
            d = BAYER[(y % 4) * 4 + x % 4] / 16 - 0.47  # ordered dither hides 16-bit banding
            r, g, b = px[x, y]
            r5 = min(31, max(0, int(r * 31 / 255 + d + 0.5)))
            g6 = min(63, max(0, int(g * 63 / 255 + d + 0.5)))
            b5 = min(31, max(0, int(b * 31 / 255 + d + 0.5)))
            pack += (r5 << 11 | g6 << 5 | b5).to_bytes(2, "little")
    theme, _, title = f.stem.partition("~")
    title = title.lstrip("0123456789-").replace("-", " ").capitalize() or theme
    names.append(f'{{"{theme}","{title}"}}')
(root / "art.bin").write_bytes(pack)
(root / "src/art_index.h").write_text(
    "#pragma once\nstruct ArtInfo { const char *theme, *title; };\n"
    f"static const ArtInfo ART[] = {{{','.join(names)}}};\nstatic const int ART_COUNT = {len(names)};\n")
print(f"{len(files)} pictures, {len(pack) // 1024} KB")
