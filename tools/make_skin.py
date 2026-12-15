#!/usr/bin/env python3
"""Milkcratez skin: writes Plugin Skins (TUI.json, Q-Links.json, every PNG) from code, plus previews.

One page, VISUALS, drawn as two windows of a late-90s desktop music player (our own pixels, no brand name or logo): blue-grey
metal, a title bar with gold lines, a black display with green print, silver keys with lamps. The left window is the
visualizer: the trip's name, a live lamp grid of the picture that is on (the same drawing as full screen, posted
into the lamps because a skin cannot hold free pixels), a touch list of the pictures, a short live bar
strip, PREVIOUS / NEXT, the order and the FULL SCREEN key. The right window holds four
Q-Link columns, read top to bottom:
    SHOW  Visual Preset Auto Blend   MOVE  Speed Motion Trails Wave   COLOR  Hue Color Light Mirror   LOOK  Look Fall Width Sens
and a strip of touch switches (Peaks, Detail, Frames, Screen).
The wordmark and the GreasyCratez signature live on this page only: full screen shows the picture and nothing else.

While Full Screen is on, a black sheet with 19 big bars and one page-sized key lies over everything. Where the plugin gets
its own display layer nobody sees it; where it does not, this is the full-screen view, and three taps on it end it.

Usage:  make_skin.py <build/params.json> <out skins dir> [--preview <dir>]
"""
import json
import math
import os
import random
import re
import shutil
import sys

import numpy as np
from PIL import Image, ImageDraw, ImageFilter, ImageFont

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(os.environ.get("MPC_SDK") or os.path.join(HERE, "..", "..", ".."), "tools"))
from gen_ui import (label_data, Obj, obj, dump_json, entry, component_definition, action, knob_filmstrip_data, button_data,  # noqa: E402
                    knob_overlay_data, overlay_component)

W, H = 1280, 628
HW, HH = W // 2, H // 2          # the chrome is drawn at half size and doubled: every "pixel" is 2 x 2, like the old players
SS = 3
SEMI = os.path.join(HERE, "fonts", "BarlowSemiCondensed-SemiBold.ttf")
LOGO = os.path.join(HERE, "brand", "greasy-wtf.png")
PIX = os.path.join(HERE, "fonts", "Silkscreen-Regular.ttf")
PIXB = os.path.join(HERE, "fonts", "Silkscreen-Bold.ttf")

DESK = (9, 9, 14)
INK = (12, 12, 22)               # outlines
BODY0, BODY1 = (74, 76, 110), (46, 48, 76)      # the window's blue-grey metal, top to bottom
HI, LO = (134, 138, 174), (24, 24, 42)          # bevel light and shade
PANEL = (36, 38, 60)
BAR = (26, 26, 46)               # title bar
SILV0, SILV1 = (228, 231, 240), (140, 145, 168)  # the keys
KEYINK = (22, 24, 40)
PRINT = (196, 200, 228)
GOLD, GOLD_D = (232, 206, 142), (122, 96, 54)
BONE = (236, 233, 224)
GREEN = (0, 226, 0)              # the display's green
# the spectrum, bottom row to top row, and its peak line
VIS = [(24, 132, 8), (41, 148, 0), (49, 156, 8), (57, 181, 16), (50, 190, 16), (41, 206, 16), (148, 222, 33), (189, 222, 41),
       (214, 181, 33), (222, 165, 24), (198, 123, 8), (214, 115, 0), (214, 102, 0), (214, 90, 0), (206, 41, 16), (239, 49, 16)]
PEAK = (150, 150, 150)

COLS = [("SHOW", ["Visual", "Preset", "Auto", "Blend"]), ("MOVE", ["Speed", "Motion", "Trails", "Wave"]),
        ("COLOR", ["Hue", "Color", "Light", "Mirror"]), ("LOOK", ["Look", "Fall", "Width", "Sens"])]
CX = [672, 838, 1004, 1170]
CY = [100, 216, 332, 448]
KN = 76                          # knob frame, px
SWITCHES = [("PEAKS", "Peaks", ["OFF", "ON"], 598, 52), ("DETAIL", "Detail", ["LOW", "MED", "HIGH"], 718, 56),
            ("FRAMES", "Frames", ["15", "20", "30", "60"], 902, 40), ("SCREEN", "Screen", ["NORMAL", "FLIP"], 1070, 88)]
SWY, SWH = 564, 38
WIN_L, WIN_R = (8, 4, 282, 306), (290, 4, 632, 306)         # the two windows, in half pixels
NAMEBOX = (32, 46, 516, 28)
GW, GH, CW, CH = 16, 10, 14, 18
GRID = (36, 102, GW * CW, GH * CH)
STYLE_X, SCENE_X, LIST_Y, LIST_W, ROW_H = 268, 408, 102, 136, 36
BARS, BX, BY, BP, BW, SEG = 19, 44, 298, 26, 20, 4
BIGH = 30                        # one row of the page view; 17 frames x 480 px stays under 8192
KEYY, KEYW, FULLY, FULLH = 376, 120, 428, 76
LCDBOX = (32, 46, 516, FULLY + FULLH - 46)   # the full-screen key is as wide as this block


def f(path, size):
    return ImageFont.truetype(path, size)


def text(d, xy, s, font, fill, track=0.0, anchor="m"):
    ws = [d.textlength(c, font=font) for c in s]
    x = xy[0] - ((sum(ws) + track * (len(s) - 1)) / 2 if anchor == "m" else 0)
    for c, w in zip(s, ws):
        d.text((x, xy[1]), c, font=font, fill=fill, anchor="lm")
        x += w + track


def argb(c, a=255):
    return "%02x%02x%02x%02x" % ((a,) + tuple(c))


def mix(a, b, t):
    return tuple(int(round(a[i] + (b[i] - a[i]) * t)) for i in range(3))


def up(im):
    return im.resize((im.width * 2, im.height * 2), Image.NEAREST)


def down(m, size):
    return m.resize(size, Image.LANCZOS)


def pen(im):
    d = ImageDraw.Draw(im)
    d.fontmode = "1"                                                   # no smoothing: pixel print
    return d


def ptext(d, x, y, s, fill, bold=False, size=8, anchor="m", shadow=None):
    """Pixel print in half pixels: x is the middle (or the left edge), y the top of the capitals."""
    font = f(PIXB if bold else PIX, size)
    x = int(round(x - d.textlength(s, font=font) / 2)) if anchor == "m" else int(x)
    y = int(y) - size // 2
    if shadow:
        d.text((x + 1, y + 1), s, font=font, fill=shadow + (255,))
    d.text((x, y), s, font=font, fill=fill + (255,))


def bevel(d, box, a, b):
    x0, y0, x1, y1 = box                                               # inclusive
    d.line([x0, y1, x1, y1], fill=b + (255,))
    d.line([x1, y0, x1, y1], fill=b + (255,))
    d.line([x0, y0, x1, y0], fill=a + (255,))
    d.line([x0, y0, x0, y1], fill=a + (255,))


def inset(d, box, fill=(0, 0, 0)):
    """A sunken window: x0, y0 inclusive, x1, y1 exclusive."""
    x0, y0, x1, y1 = box
    d.rectangle([x0, y0, x1 - 1, y1 - 1], fill=fill + (255,))
    bevel(d, (x0 - 1, y0 - 1, x1, y1), LO, HI)


def window(im, box, title):
    """One player window: metal body, title bar with gold lines, the three little corner keys."""
    d = pen(im)
    x0, y0, x1, y1 = box
    for y in range(y0, y1):
        d.line([x0, y, x1 - 1, y], fill=mix(BODY0, BODY1, (y - y0) / (y1 - y0 - 1)) + (255,))
    d.rectangle([x0, y0, x1 - 1, y1 - 1], outline=INK + (255,))
    bevel(d, (x0 + 1, y0 + 1, x1 - 2, y1 - 2), HI, LO)
    t0 = y0 + 3
    d.rectangle([x0 + 3, t0, x1 - 4, t0 + 10], fill=BAR + (255,))
    tw = int(d.textlength(title, font=f(PIX, 8)))
    cx = (x0 + x1) // 2
    for a, b in ((x0 + 14, cx - tw // 2 - 6), (cx + tw // 2 + 5, x1 - 25)):
        for r in (1, 4, 7):
            d.line([a, t0 + r, b, t0 + r], fill=GOLD + (255,))
            d.line([a, t0 + r + 1, b, t0 + r + 1], fill=GOLD_D + (255,))
    ptext(d, cx, t0 + 3, title, (224, 228, 246))
    for x in (x0 + 5, x1 - 21, x1 - 12):
        d.rectangle([x, t0 + 2, x + 6, t0 + 8], fill=(150, 154, 176, 255), outline=INK + (255,))
        bevel(d, (x + 1, t0 + 3, x + 5, t0 + 7), (236, 238, 246), (96, 100, 124))
    d.line([x1 - 19, t0 + 6, x1 - 17, t0 + 6], fill=KEYINK + (255,))               # minimise
    d.line([x1 - 10, t0 + 4, x1 - 8, t0 + 6], fill=KEYINK + (255,))                # close
    d.line([x1 - 8, t0 + 4, x1 - 10, t0 + 6], fill=KEYINK + (255,))


# ------------------------------------------------------------------------------------------------------------------
def background():
    im = Image.new("RGBA", (HW, HH), DESK + (255,))
    window(im, WIN_L, "MILKCRATEZ")
    window(im, WIN_R, "MILKCRATEZ VISUALS")
    d = pen(im)
    # --- left window: name, the still and the list, then a short bar strip
    def well(box):
        x, y, w, h = [v // 2 for v in box]
        inset(d, (x, y, x + w, y + h))
    well(NAMEBOX)
    well((32, 78, 516, GRID[3] + 28))
    ptext(d, 20, 44, "MONITOR", (143, 185, 174), anchor="l")
    ptext(d, STYLE_X // 2 + 3, 44, "STYLE", GOLD, anchor="l")
    ptext(d, SCENE_X // 2 + 3, 44, "SCENE", GREEN, anchor="l")
    well((32, BY - 6, 516, SEG * 16 + 12))
    d.line([(STYLE_X - 4) // 2, GRID[1] // 2, (STYLE_X - 4) // 2, (GRID[1] + GRID[3]) // 2], fill=(0, 48, 0, 255))
    for y in range(BY // 2 + 1, (BY + SEG * 16) // 2, max(2, SEG // 2)):
        for x in range(BX // 2, (BX + BARS * BP) // 2, 6):
            d.point((x, y), fill=(24, 33, 41, 255))
    # the foot: the maker's line and the signature plate
    ptext(d, 80, 271, "CRATE-DUG FILTH", PRINT, shadow=LO)
    d.rectangle([77, 281, 82, 282], fill=GOLD + (255,))
    ptext(d, 80, 287, "MADE FOR MPC", PRINT, shadow=LO)
    # --- right window: four columns, read top to bottom
    for (title, names), cx in zip(COLS, CX):
        inset(d, (cx // 2 - 38, 20, cx // 2 + 38, 270), PANEL)
        ptext(d, cx // 2, 23, title, GOLD, True, shadow=INK)
        for n, cy in zip(names, CY):
            ptext(d, cx // 2, (cy + 42) // 2, n.upper(), PRINT, shadow=INK)
            inset(d, (cx // 2 - 33, (cy + 54) // 2, cx // 2 + 33, (cy + 76) // 2))
    for title, _, opts, x, w in SWITCHES:
        ptext(d, (x + len(opts) * w / 2) / 2, 273, title, PRINT, shadow=LO)
        bevel(d, (x // 2 - 1, SWY // 2 - 1, (x + len(opts) * w) // 2, (SWY + SWH) // 2), LO, HI)
    im = up(im)
    # Print the supplied lettering as white ink on the actual panel. Trim the scan's paper margins.
    with Image.open(LOGO) as source:
        ink = source.convert("L").point(lambda l: max(0, min(255, (245 - l) * 255 // 230)))
    ink = ink.crop(ink.getbbox())
    ink.thumbnail((232, 84), Image.Resampling.LANCZOS)
    im.paste((255, 255, 255, 255), (424 - ink.width // 2, 557 - ink.height // 2), ink)
    return im


def knob(frames):
    """A turned metal cap inside a ring of 27 lamps that fill green, yellow, red like the bars."""
    strip = Image.new("RGBA", (KN, KN * frames), (0, 0, 0, 0))
    s = KN * SS
    c = s / 2
    r = 25 * SS
    base = Image.new("RGBA", (s, s), (0, 0, 0, 0))
    sh = Image.new("L", (s, s), 0)
    ImageDraw.Draw(sh).ellipse([c - r, c - r + 4 * SS, c + r, c + r + 6 * SS], fill=200)
    base.paste((4, 4, 8, 255), (0, 0), sh.filter(ImageFilter.GaussianBlur(3 * SS)))
    ImageDraw.Draw(base).ellipse([c - r - SS, c - r - SS, c + r + SS, c + r + SS], fill=INK + (255,))
    yy, xx = np.mgrid[0:s, 0:s].astype(np.float32)
    rad = np.hypot(xx - c, yy - c) / r
    g = np.clip(0.5 - (yy - c) / r * 0.40 - (xx - c) / r * 0.16, 0, 1)
    v = np.where(rad > 0.80, 96 + 150 * g, 208 - 62 * g)               # a lit rim around a dished top
    cap = Image.fromarray(np.stack([v * 0.96, v * 0.97, v * 1.04], -1).clip(0, 255).astype(np.uint8)).convert("RGBA")
    cm = Image.new("L", (s, s), 0)
    ImageDraw.Draw(cm).ellipse([c - r, c - r, c + r, c + r], fill=255)
    base.paste(cap, (0, 0), cm)
    lamps = 27
    box = [c - 34 * SS, c - 34 * SS, c + 34 * SS, c + 34 * SS]
    for i in range(frames):
        im = base.copy()
        d = ImageDraw.Draw(im)
        t = i / (frames - 1)
        n = 0 if i == 0 else max(1, int(round(t * lamps)))
        for k in range(lamps):
            a0 = 135 + 270 * k / lamps
            col = VIS[min(15, int(k * 16 / lamps))] if k < n else (14, 14, 26)
            d.arc(box, a0 + 1.6, a0 + 270 / lamps - 1.6, fill=col + (255,), width=4 * SS)
        a = math.radians(135 + 270 * t)
        d.line([c + math.cos(a) * 8 * SS, c + math.sin(a) * 8 * SS, c + math.cos(a) * 21 * SS, c + math.sin(a) * 21 * SS], fill=KEYINK + (255,), width=4 * SS)
        strip.paste(down(im, (KN, KN)), (0, KN * i))
    return strip


def bar_strip(w, seg, cap):
    """17 frames of one bar: solid rows, each row its own colour (or the grey peak line riding above it)."""
    h = seg * 16
    im = Image.new("RGBA", (w, h * 17), (0, 0, 0, 0))
    d = ImageDraw.Draw(im)
    line = max(2, seg // 4)
    for fr in range(17):
        for i in range(16):
            y = fr * h + h - (i + 1) * seg
            if cap:
                if fr > 0 and i == min(15, fr):
                    d.rectangle([0, y + seg - line, w - 1, y + seg - 1], fill=PEAK + (255,))
            elif i < fr:
                d.rectangle([0, y, w - 1, y + seg - 1], fill=VIS[i] + (255,))
    return im


def key_face(w, h, on):
    """A silver key at half size; pressed, it sinks and darkens. Returns the image, its pen and the 1 px sink."""
    hw, hh = w // 2, h // 2
    im = Image.new("RGBA", (hw, hh), (0, 0, 0, 0))
    d = pen(im)
    for y in range(hh):
        c = mix(SILV0, SILV1, y / (hh - 1))
        d.line([0, y, hw - 1, y], fill=(mix(c, (60, 64, 92), 0.30) if on else c) + (255,))
    d.rectangle([0, 0, hw - 1, hh - 1], outline=INK + (255,))
    if on:
        bevel(d, (1, 1, hw - 2, hh - 2), (84, 88, 112), (206, 210, 224))
    else:
        bevel(d, (1, 1, hw - 2, hh - 2), (255, 255, 255), (92, 96, 120))
    return im, d, (1 if on else 0)


def lamp(d, box, on):
    d.rectangle(box, fill=(GREEN if on else (34, 58, 38)) + (255,), outline=(16, 28, 18, 255))


def key(w, h, label, on, sub=None, icon=None):
    im, d, o = key_face(w, h, on)
    hw, hh = w // 2, h // 2
    if icon:                                                           # previous / next: two arrows and a stop
        x = hw // 2 + o - (8 if icon > 0 else -8)
        for k in (0, 1):
            a = x + k * 7 * icon
            d.polygon([(a, hh // 2 - 5 + o), (a, hh // 2 + 5 + o), (a + 5 * icon, hh // 2 + o)], fill=KEYINK + (255,))
        e = x + 14 * icon
        d.rectangle([min(e, e + icon), hh // 2 - 5 + o, max(e, e + icon), hh // 2 + 5 + o], fill=KEYINK + (255,))
    elif sub:                                                          # the big one
        for sx, sy in ((-1, -1), (1, -1), (-1, 1), (1, 1)):            # four corners: "fill the screen"
            x, y = 26 + sx * 9 + o, hh // 2 + sy * 8 + o
            d.rectangle([min(x, x - sx * 5), y, max(x, x - sx * 5), y + (1 if sy < 0 else -1) * 0], fill=KEYINK + (255,))
            d.rectangle([min(x, x - sx * 5), min(y, y - sy), max(x, x - sx * 5), max(y, y - sy)], fill=KEYINK + (255,))
            d.rectangle([min(x, x - sx), min(y, y - sy * 5), max(x, x - sx), max(y, y - sy * 5)], fill=KEYINK + (255,))
        ptext(d, hw // 2 + 14 + o, 11 + o, label, KEYINK, True, 16)
        ptext(d, hw // 2 + 14 + o, 27 + o, sub, (62, 66, 92))
        lamp(d, [hw - 14 + o, 6 + o, hw - 8 + o, 9 + o], on)
    else:                                                              # a toggle with its lamp
        lamp(d, [5 + o, hh // 2 - 2 + o, 9 + o, hh // 2 + 2 + o], on)
        ptext(d, 13 + o, hh // 2 - 2 + o, label, KEYINK, anchor="l")
    return up(im)


def seg_button(w, label, on):
    im, d, o = key_face(w, SWH, on)
    hw = w // 2
    ptext(d, hw / 2 + o, 4 + o, label, KEYINK)
    lamp(d, [hw // 2 - 5 + o, 12 + o, hw // 2 + 4 + o, 14 + o], on)
    return up(im)


def row_key(label, on, folder=False, width=LIST_W):
    im = Image.new("RGBA", (width, ROW_H), (0, 0, 0, 255))
    d = ImageDraw.Draw(im)
    accent = GOLD if folder else (116, 241, 191)
    back = (53, 45, 37) if folder else (20, 51, 43)
    d.rectangle((0, 1, width-1, ROW_H-2), fill=back if on else (16, 23, 27))
    if on:
        d.rectangle((0, 3, 2, ROW_H-4), fill=accent)
    if folder:
        d.line([(8, 13), (8, 11), (14, 11), (16, 14), (24, 14), (24, 24), (8, 24), (8, 13)],
               fill=accent if on else (155, 151, 127), width=2)
    d.text((31 if folder else 10, ROW_H // 2), label, font=f(SEMI, 20), anchor="lm",
           fill=accent if on else (192, 204, 207))
    return im


def cell_strip():
    """64 lamps: 8 hues by 8 brightnesses. Frame 0 of each hue is empty, so a dark cell stays dark."""
    hues = [(214, 36, 28), (226, 112, 24), (228, 196, 40), (36, 206, 48), (36, 206, 214), (48, 84, 226), (206, 48, 196), (226, 226, 230)]
    im = Image.new("RGBA", (CW, CH * 64), (0, 0, 0, 0))
    d = ImageDraw.Draw(im)
    for hue, rgb in enumerate(hues):
        for lv in range(8):
            if lv == 0:
                continue
            k = (lv / 7.0) ** 0.8
            col = tuple(int(c * k) for c in rgb) + (255,)
            y = (hue * 8 + lv) * CH
            d.rectangle([1, y + 1, CW - 2, y + CH - 2], fill=col)
    return im


# ------------------------------------------------------------------------------------------------------------------
def label(kind, colour, height, just="horizontallyCentred verticallyCentred"):
    return obj(("version", 1), ("textStyle", obj(("version", 1),
               ("font", obj(("version", 1), ("name", "Titillium Web"), ("style", "SemiBold"), ("height", float(height)))),
               ("colour", argb(colour)), ("justification", just), ("case", "Original"))), ("type", kind), ("handleName", "Data"))


def film(image, frames):
    return obj(("version", 2), ("imageType", "FilmStrip"), ("colour", "0"), ("image", image), ("numFrames", frames), ("handleName", "Data"))


def main():
    params = json.load(open(sys.argv[1], encoding="utf-8"))
    params = params.get("parameters", params.get("params")) if isinstance(params, dict) else params
    names = [p["name"] for p in params]
    P = {n: i for i, n in enumerate(names)}
    counts = {p["name"]: len(p.get("choices") or []) for p in params}
    choices = {p["name"]: p["choices"] for p in params if p.get("choices")}
    out = sys.argv[2]
    shutil.rmtree(out, ignore_errors=True)
    os.makedirs(out)
    assets = {"bg.png": background().convert("RGB").convert("RGBA")}

    def hd(n):
        return "Parameter %d" % P[n]

    ch, prev = [], []                                                  # skin children; what the preview draws

    def add(name, typ, data, box, par, focus="No", when=None, remap=None):
        ch.append(entry(name, typ, data, "%d %d %d %d" % box, focus, "Hide" if par else "Show", "Always",
                        remap=[("Data", remap or hd(par))] if par else (), invalidating=when))

    defs = [("knob overlay", overlay_component("KnobOverlay", knob_overlay_data(False), "ff10101c"))]
    frames_of = {}
    for (_, group), cx in zip(COLS, CX):
        for n, cy in zip(group, CY):
            fr = counts.get(n) or 51
            frames_of[n] = fr
            add(n, "dial_%d" % fr, obj(("version", 1), ("handleName", "Data")),
                (cx - 72, cy - KN // 2, 144, 114), n, "Yes")
            # Bind the readout at page scope; touching the knob and turning its Q-Link share one parameter.
            add(n + " readout", "Label", label("Value", (133, 255, 192), 22),
                (cx - 65, cy + 54, 130, 22), n)
            prev.append(("knob", n, cx, cy))
    for fr in sorted(set(frames_of.values())):
        assets["knob_%d.png" % fr] = knob(fr)
        acts = [action("Mouse Down", "Q-Link", "Data"), action("Double Click", "Show Overlay", "Data", "knob overlay"),
                action("Enter Pressed", "Show Overlay", "Data", "knob overlay")]
        focus = obj(("version", 1), ("backgroundColour", "0affffff"), ("outlineColour", argb(GREEN, 150)),
                    ("backgroundInset", 1.0), ("outlineThickness", 1.0))
        # The dial inherits the outer parameter binding, as in the SDK's filmstrip knob.
        kids = [entry("focus", "Focus", focus, "0 0 144 114", "No", "Show", "WhenFocussed"),
                entry("dial", "Knob", knob_filmstrip_data("knob_%d.png" % fr, fr),
                      "%d 0 %d %d" % (72 - KN // 2, KN, KN), "No", "Show", "Always")]
        defs.append(("dial_%d" % fr, component_definition(acts, kids, "00000000")))

    assets["bar.png"] = bar_strip(BW, SEG, False)
    assets["cap.png"] = bar_strip(BW, SEG, True)
    for i in range(BARS):
        for strip, n in (("bar.png", "Bar %02d"), ("cap.png", "Cap %02d")):
            add(n % (i + 1), "Image", film(strip, 17), (BX + i * BP, BY, BW, SEG * 16), n % (i + 1))
    add("now", "Label", label("Value", GREEN, 20, "left verticallyCentred"), (NAMEBOX[0] + 10, NAMEBOX[1], 340, NAMEBOX[3]), "Now Playing")
    add("status", "Label", label("Value", (0, 150, 0), 16, "right verticallyCentred"),
        (NAMEBOX[0] + NAMEBOX[2] - 160, NAMEBOX[1], 150, NAMEBOX[3]), "Status")

    def button(name, par, x, y, on, off, idx=1, group=1, when=None):
        w, h = assets[on].size
        add(name, "Button", button_data(on, off, idx, group), (x, y, w, h), par, "No", when)
        prev.append(("button", par, x, y, on, off, idx, group, when))

    catalog_path = os.path.join(HERE, "..", "src", "mc_visuals.inc")
    with open(catalog_path, encoding="utf-8") as source:
        catalog = re.findall(r"^MC_VISUAL\(\w+, (\w+), (\w+)\)", source.read(), re.M)
    styles = choices["Style"]
    if [name for name, _ in catalog] != choices["Visual"] or set(styles) != {style for _, style in catalog}:
        raise ValueError("Rebuild the native plugin before generating the style browser.")
    trip_page = ["IndexedEnabling/0/%d/%s" % (len(styles), hd("Style"))]
    assets["cell.png"] = cell_strip()
    for i in range(GW * GH):
        name = "Cell %03d" % i
        add(name, "Image", film("cell.png", 64), (GRID[0] + (i % GW) * CW, GRID[1] + (i // GW) * CH, CW, CH), name)
    for group_id, style in enumerate(styles):
        when = ["IndexedEnabling/%d/%d/%s" % (group_id, len(styles), hd("Style"))]
        def row(name, par, index, count, x, y, folder=False):
            stem = "list_" + name.lower()
            for state in (0, 1):
                assets["%s_%d.png" % (stem, state)] = row_key(name, state, folder)
            button(name, par, x, y, stem + "_1.png", stem + "_0.png", index, count, None if folder else when)
        row(style, "Style", group_id, len(styles), STYLE_X, LIST_Y + ROW_H * group_id, True)
        members = [(i, name) for i, (name, group) in enumerate(catalog) if group == style]
        if len(members) > 5:
            raise ValueError("A style column holds five scenes")
        for slot, (index, name) in enumerate(members):
            row(name, "Visual", index, len(catalog), SCENE_X, LIST_Y + ROW_H * slot)

    folder_y = LIST_Y + ROW_H * 2
    for i, par in enumerate(("Previous Folder", "Next Folder")):
        stem = "folder_" + str(i)
        for state in (0, 1):
            assets["%s_%d.png" % (stem, state)] = key(64, 38, "", state, icon=2*i-1)
        button(par, par, SCENE_X + 71*i, folder_y + 45, stem+"_1.png", stem+"_0.png", when=trip_page)
    add("folder caption", "Label", label_data("Text", argb(GOLD), 14, "horizontallyCentred verticallyCentred", "TRIP FOLDER"),
        (SCENE_X, folder_y - 15, LIST_W, 22), None, when=trip_page)
    add("folder name", "Label", label("Value", (157, 243, 202), 18),
        (SCENE_X, folder_y + 7, LIST_W, 34), "Trip Folder", when=trip_page)

    for n, k, x in (("Previous", -1, 32), ("Next", 1, 164)):
        for s in (0, 1):
            assets["%s_%d.png" % (n.lower(), s)] = key(KEYW, 52, "", s, icon=k)
        button(n, n, x, KEYY, n.lower() + "_1.png", n.lower() + "_0.png")
    for i, t in enumerate(("IN ORDER", "SHUFFLE")):
        for s in (0, 1):
            assets["order%d_%d.png" % (i, s)] = key(KEYW, 52, t, s)
        button(t, "Order", 296 + 132 * i, KEYY, "order%d_1.png" % i, "order%d_0.png" % i, i, 2)
    for s in (0, 1):
        assets["full_%d.png" % s] = key(LCDBOX[2], FULLH, "FULL SCREEN", s, "TAP THE SCREEN 3 TIMES TO COME BACK")
    button("Full", "Full Screen", LCDBOX[0], FULLY, "full_1.png", "full_0.png")
    for title, par, opts, x, w in SWITCHES:
        for i, t in enumerate(opts):
            for s in (0, 1):
                assets["sw_%s%d_%d.png" % (title.lower(), i, s)] = seg_button(w, t, s)
            two = len(opts) == 2 and not counts.get(par)
            button(title + " " + t, par, x + i * w, SWY, "sw_%s%d_1.png" % (title.lower(), i), "sw_%s%d_0.png" % (title.lower(), i), i, 2 if two else len(opts))

    on = ["IndexedEnabling/1/2/" + hd("Full Screen")]                  # --- the sheet (see the top of this file)
    assets["black.png"] = Image.new("RGBA", (W, H), (0, 0, 0, 255))
    assets["clear.png"] = Image.new("RGBA", (W, H), (0, 0, 0, 0))
    assets["bigbar.png"] = bar_strip(60, BIGH, False)
    assets["bigcap.png"] = bar_strip(60, BIGH, True)
    # One conditional component owns the fallback screen, its bars and its tap surface together.
    fallback = []
    for i in range(BARS):
        for strip, n in (("bigbar.png", "Bar %02d"), ("bigcap.png", "Cap %02d")):
            name = n % (i + 1)
            fallback.append(entry("big " + name, "Image", film(strip, 17),
                                  "%d 74 60 %d" % (34 + i * 64, BIGH * 16), "No", "Hide", "Always",
                                  remap=[("Data", hd(name))]))
    fallback.append(entry("leave", "Button", button_data("clear.png", "clear.png", 1, 1),
                          "0 0 1280 628", "No", "Hide", "Always", remap=[("Data", hd("Tap"))]))
    defs.append(("fallback", component_definition([], fallback, "ff000000")))
    add("full screen view", "fallback", obj(("version", 1), ("handleName", "Data")),
        (0, 0, W, H), "Full Screen", when=on)

    rects = ["%d %d %d %d" % (cx - 74, CY[0] - KN // 2 - 5, 148, CY[3] - CY[0] + 114 + 10) for cx in CX]
    repl = [obj(("key", hd(n)), ("value", list(c))) for n, c in choices.items()]
    repl += [obj(("key", hd(n)), ("value", ["Off", "On"])) for n in ("Peaks", "Next", "Previous", "Full Screen", "Tap")]
    tui = obj(("pageData", obj(("version", 1),
              ("componentDefinitions", obj(("version", 2), ("importFiles", []), ("localComponentDefinitions", [obj(("key", k), ("value", v)) for k, v in defs]))),
              ("replacementStrings", repl), ("info", obj(("version", 1), ("type", "CompleteDescription"))),
              ("tabs", [obj(("version", 1), ("tabName", "VISUALS"), ("fnKeyIndex", 0), ("fnKeySubIndex", 0),
                            ("componentDefinition", component_definition([], ch, argb(DESK), bg_image="bg.png")), ("qlinkBoundsData", rects))]))))
    q = {13 + c - 4 * r: P[n] for c, (_, g) in enumerate(COLS) for r, n in enumerate(g)}
    qm = Obj(("Q-Link %d" % i, q[i]) for i in range(1, 17))
    ql = obj(("version", 4), ("info", obj(("version", 1), ("type", "CompleteDescription"))),
             ("Screen Mode Q-Links", obj(("version", 4), ("map", [obj(("Tab", 1), ("SubTab", 1), ("Bank Direction", "Column"), ("Q-Links", qm))]))),
             ("Program Mode Q-Links", qm))
    open(os.path.join(out, "TUI.json"), "w", encoding="utf-8").write(dump_json(tui) + "\n")
    open(os.path.join(out, "Q-Links.json"), "w", encoding="utf-8").write(dump_json(ql) + "\n")
    for n, im in assets.items():
        im.save(os.path.join(out, n))

    if "--preview" in sys.argv:
        d0 = sys.argv[sys.argv.index("--preview") + 1]
        os.makedirs(d0, exist_ok=True)
        im = assets["bg.png"].copy()
        d = ImageDraw.Draw(im)
        norm = {p["name"]: p.get("default", p.get("normalised", p.get("value", 0))) for p in params}
        txt = {p["name"]: p.get("display", "") for p in params}
        for it in prev:
            v = float(norm.get(it[1], 0) or 0)
            if it[0] == "knob":
                fr = frames_of[it[1]]
                s = assets["knob_%d.png" % fr]
                i = int(round(v * (fr - 1)))
                im.alpha_composite(s.crop((0, i * KN, KN, (i + 1) * KN)), (it[2] - KN // 2, it[3] - KN // 2))
                text(d, (it[2], it[3] + 64), txt[it[1]], f(SEMI, 17), GREEN + (255,))
            else:
                _, par, x, y, a, b, idx, group, when = it
                if when and when != trip_page:
                    continue
                step = int(round(v * (max(2, group) - 1)))
                im.alpha_composite(assets[a if step == idx else b], (x, y))
        rnd = random.Random(2)
        big = assets["black.png"].copy()
        for i in range(BARS):
            v = int(6 + 7 * abs(math.sin(i * 0.5 + 0.8)) + rnd.random() * 2)
            for a, b, t, x, y, w, h in (("bar.png", "cap.png", im, BX + i * BP, BY, BW, SEG * 16), ("bigbar.png", "bigcap.png", big, 34 + i * 64, 74, 60, BIGH * 16)):
                t.alpha_composite(assets[a].crop((0, v * h, w, (v + 1) * h)), (x, y))
                c = min(16, v + 2)
                t.alpha_composite(assets[b].crop((0, c * h, w, (c + 1) * h)), (x, y))
        text(d, (NAMEBOX[0] + 12, NAMEBOX[1] + 14), "Milk Run", f(SEMI, 18), GREEN + (255,), anchor="l")
        for i in range(GW * GH):
            hue, lv = (i + i // GW) % 8, 2 + (i * 3) % 6
            fr = hue * 8 + lv
            im.alpha_composite(assets["cell.png"].crop((0, fr * CH, CW, (fr + 1) * CH)), (GRID[0] + (i % GW) * CW, GRID[1] + (i // GW) * CH))
        text(d, (SCENE_X + LIST_W // 2, folder_y - 4), "TRIP FOLDER", f(SEMI, 14), GOLD + (255,))
        text(d, (SCENE_X + LIST_W // 2, folder_y + 23), "Factory", f(SEMI, 18), GREEN + (255,))
        im.convert("RGB").save(os.path.join(d0, "visuals.png"))
        for r in rects:
            x, y, w, h = map(int, r.split())
            d.rounded_rectangle([x, y, x + w, y + h], 10, outline=(255, 162, 26, 255), width=2)
        im.convert("RGB").save(os.path.join(d0, "visuals_qlinks.png"))
        big.convert("RGB").save(os.path.join(d0, "page_view.png"))
    print("skin: %d images, %d controls" % (len(assets), len(ch)))


if __name__ == "__main__":
    main()
