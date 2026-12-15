"""Contact sheet of the raw frames tests/render.cpp wrote:  sheet.py <dir> <w> <h> <out.png> [columns]"""
import glob, os, sys
from PIL import Image, ImageDraw
d, w, h, out = sys.argv[1], int(sys.argv[2]), int(sys.argv[3]), sys.argv[4]
cols = int(sys.argv[5]) if len(sys.argv) > 5 else 6
fs = sorted(glob.glob(os.path.join(d, "*.rgb")))
tw, th = 320, 200
im = Image.new("RGB", (cols * (tw + 4), ((len(fs) + cols - 1) // cols) * (th + 4)), (60, 60, 60))
for i, f in enumerate(fs):
    t = Image.frombytes("RGB", (w, h), open(f, "rb").read()).resize((tw, th), Image.BILINEAR)
    ImageDraw.Draw(t).text((4, 3), os.path.basename(f)[:-4], fill=(255, 255, 255))
    im.paste(t, (i % cols * (tw + 4), i // cols * (th + 4)))
im.save(out)
