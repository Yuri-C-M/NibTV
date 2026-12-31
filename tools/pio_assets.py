# Run by PlatformIO before building: makes the generated picture files if they are missing.
import os, subprocess
Import("env")  # noqa: F821

root = env["PROJECT_DIR"]  # noqa: F821
if not all(os.path.exists(os.path.join(root, f)) for f in ("art.bin", "src/art_index.h")):
    python = os.path.join(root, ".venv/bin/python")
    if not os.path.exists(python):
        raise SystemExit("Run ./setup.sh first.")
    subprocess.check_call([python, os.path.join(root, "tools/make_assets.py")])
