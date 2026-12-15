#!/usr/bin/env python3
"""Builds tests/render.cpp and runs it: every built-in trip must parse completely, draw something and not burn out.
Frames land in build/frames, a contact sheet in build/sheet.png (needs Pillow)."""
from pathlib import Path
from PIL import Image, ImageDraw, ImageFont

import glob
import os
import shutil
import subprocess
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
PROJ = os.path.dirname(HERE)
SDK = os.path.abspath(os.environ.get("MPC_SDK") or os.path.join(PROJ, "..", ".."))


def compiler():
    target = ["-target", "x86_64-windows-gnu"] if os.name == "nt" else []
    zig = os.environ.get("ZIG")
    if zig:
        if os.path.basename(zig).lower().startswith("python"):
            return [zig, "-m", "ziglang", "c++"] + target
        return [zig, "c++"] + target
    if shutil.which("zig"):
        return ["zig", "c++"] + target
    for rel in (("Scripts", "python.exe"), ("bin", "python")):
        vpy = os.path.join(SDK, ".sdk-tools", "zigenv", *rel)
        if os.path.isfile(vpy):
            return [vpy, "-m", "ziglang", "c++"] + target
    return [shutil.which("c++") or shutil.which("g++") or sys.exit("no compiler: set ZIG")]


def main():
    subprocess.check_call([sys.executable, os.path.join(HERE, "presets.py")])
    out = os.path.join(PROJ, "build", "frames")
    os.makedirs(out, exist_ok=True)
    for f in glob.glob(os.path.join(out, "*.rgb")):
        os.remove(f)
    exe = os.path.join(PROJ, "build", "render" + (".exe" if os.name == "nt" else ""))
    subprocess.check_call(compiler() + ["-std=c++17", "-O2", "-Wall", "-I" + os.path.join(PROJ, "src"),
                                        "-I" + os.path.join(SDK, "framework"), os.path.join(PROJ, "tests", "render.cpp"), "-o", exe])
    r = subprocess.call([exe, out, "480", "300"])
    subprocess.call([sys.executable, os.path.join(HERE, "sheet.py"), out, "480", "300", os.path.join(PROJ, "build", "sheet.png"), "8"])
    if r == 0:
        # These are the actual rendered frames at Medium detail.
        sheet = Image.new("RGB", (1080, 263), (18, 18, 27))
        labels = ImageDraw.Draw(sheet)
        font = ImageFont.truetype(os.path.join(HERE, "fonts", "BarlowSemiCondensed-SemiBold.ttf"), 21)
        for column, name in enumerate(("Aurora", "Strata", "Iris")):
            raw = (Path(out) / ("94_%d.rgb" % (12 + column))).read_bytes()
            frame = Image.frombytes("RGB", (480, 300), raw)
            sheet.paste(frame.resize((360, 225), Image.Resampling.LANCZOS), (column * 360, 0))
            labels.text((column * 360 + 14, 245), name, font=font, anchor="lm", fill=(237, 239, 244))
        sheet.save(os.path.join(PROJ, "docs", "pictures", "studio.png"))
    sys.exit(r)


if __name__ == "__main__":
    main()
