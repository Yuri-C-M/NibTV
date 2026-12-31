#!/usr/bin/env python3
"""Cuts the squares in art/ from the Omarchy wallpapers. Run make_assets.py afterwards.

The number is where the square starts, in pixels from the left of the picture scaled
to 240 high. None means the middle."""
import glob, pathlib, subprocess, sys

PICKS = {
    "retro-82": {"0-the-forgotten-boat": None, "1-in-the-groove": 10, "2-dusk-guardian": None,
                 "4-gateway": None, "5-zen-boat": 318, "6-abstract-pyramids": None,
                 "7-the-journey": 113, "8-glitter-glass": None},
    "kanagawa": {"1-kanagawa": 0},
    "tokyo-night": {"0-liftoff": None, "1-winding-road": None, "2-quattro": 28, "3-swirl-buck": None},
    "ethereal": {"1-cosmic": None}, "everforest": {"1-tree-tops": None}, "gruvbox": {"5-leaves": None},
    "hackerman": {"1-synth-scape": None}, "jade-horse": {"03-carved-jade-horse": 163},
    "last-horizon": {"4-new-horizons": None}, "lupine": {"01-cherry-blossom-bokeh": 22},
    "matte-black": {"0-ship-at-sea": None}, "nord": {"1-black-moon": None},
    "ristretto": {"3-industrial-moon": 42}, "starship": {"2-flight14-dawn": None},
}

art = pathlib.Path(__file__).resolve().parent.parent / "art"
art.mkdir(exist_ok=True)
for theme, names in PICKS.items():
    for name, x in names.items():
        src = glob.glob(f"/usr/share/omarchy/themes/{theme}/backgrounds/{name}.*")
        if not src:
            print(f"skipping {theme}/{name}: not installed")
            continue
        src = src[0] + "[0]"
        w, h = map(int, subprocess.check_output(["magick", "identify", "-format", "%w %h", src]).split())
        width = round(w * 240 / h)
        left = (width - 240) // 2 if x is None else max(0, min(width - 240, x))
        subprocess.run(["magick", src, "-resize", "x240", "-crop", f"240x240+{left}+0", "+repage",
                        "-depth", "8", str(art / f"{theme}~{name}.png")], check=True)
        if x is not None:
            print(f"{name}: width {width}, starts at {left}")
