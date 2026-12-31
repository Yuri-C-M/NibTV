#!/usr/bin/env python3
"""Builds the browser installer's firmware into web/firmware/.

It builds from a clean copy of the project, so the download contains only the project's own
pictures and never the wallpapers cut for your own board."""
import hashlib, json, os, pathlib, shutil, subprocess, sys, tempfile

root = pathlib.Path(__file__).resolve().parent.parent
pio = next((str(p) for p in (root / ".venv/bin/pio", pathlib.Path.home() / "pioenv/bin/pio") if p.exists()), shutil.which("pio"))
boot_app0 = pathlib.Path.home() / ".platformio/packages/framework-arduinoespressif32/tools/partitions/boot_app0.bin"
if not pio:
    sys.exit("PlatformIO not found; run ./setup.sh first")

with tempfile.TemporaryDirectory() as tmp:
    clean = pathlib.Path(tmp)
    files = subprocess.check_output(["git", "-C", str(root), "ls-files", "-co", "--exclude-standard", "-z"])
    for name in filter(None, files.decode().split("\0")):
        if (root / name).is_file() and not name.startswith(("art/", "web/")):
            (clean / name).parent.mkdir(parents=True, exist_ok=True)
            shutil.copy2(root / name, clean / name)
    subprocess.check_call([sys.executable, str(clean / "tools/make_assets.py")])
    pictures = sorted(p.name for p in (clean / "art").iterdir())
    if not pictures or not all(p.startswith("nib~") for p in pictures):
        sys.exit(f"refusing to publish pictures that are not the project's own: {pictures}")
    subprocess.check_call([pio, "run", "-d", str(clean)])

    build = clean / ".pio/build/nmtv"
    out = root / "web/firmware"
    out.mkdir(parents=True, exist_ok=True)
    parts = []
    # NVS, at 0x9000, is deliberately not written: it holds pets, scores and Wi-Fi settings.
    for address, src in ((0x1000, build / "bootloader.bin"), (0x8000, build / "partitions.bin"),
                         (0xE000, boot_app0), (0x10000, build / "firmware.bin")):
        data = src.read_bytes()
        (out / src.name).write_bytes(data)
        parts.append({"file": src.name, "address": address, "sha256": hashlib.sha256(data).hexdigest()})
    (out / "manifest.json").write_text(json.dumps({"parts": parts}, indent=2) + "\n")
shutil.copy2(root / "docs/screens.png", root / "web/screens.png")
shutil.copy2(root / "THIRD_PARTY.md", root / "web/THIRD_PARTY.md")  # notices travel with the download
shutil.copytree(root / "third_party", root / "web/third_party", dirs_exist_ok=True)
print("built web/. Try it with: python3 -m http.server -d web 8000  (then open http://localhost:8000)")
