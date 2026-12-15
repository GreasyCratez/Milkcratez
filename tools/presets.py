#!/usr/bin/env python3
"""Our own trips. `python tools/presets.py` writes src/mc_presets.h (the presets inside the plugin) from this file.

Each one is ordinary .milk text, so a trip can be written and tried as a file in Content/Presets first and pasted here
when it is good. All of them were written for this plugin; none is taken from a preset collection.
Order is part of saved projects (the Preset knob stores a number): append new ones at the end.
"""
import os

P = []


def trip(name, settings, frame="", vertex="", init="", extra=""):
    lines = ["%s" % s.strip() for s in settings.replace("\n", " ").split()]
    for key, code in (("per_frame_init_", init), ("per_frame_", frame), ("per_pixel_", vertex)):
        for i, l in enumerate([x.strip() for x in code.strip().splitlines() if x.strip()], 1):
            lines.append("%s%d=%s" % (key, i, l))
    lines += [x.strip() for x in extra.strip().splitlines() if x.strip()]
    P.append((name, "\n".join(lines)))


def shape(n, settings, frame="", init=""):
    out = ["shapecode_%d_enabled=1" % n] + ["shapecode_%d_%s" % (n, s) for s in settings.split()]
    for key, code in (("init", init), ("per_frame", frame)):
        out += ["shape_%d_%s%d=%s" % (n, key, i, l.strip()) for i, l in enumerate([x for x in code.strip().splitlines() if x.strip()], 1)]
    return "\n".join(out) + "\n"


def wave(n, settings, point="", frame="", init=""):
    out = ["wavecode_%d_enabled=1" % n] + ["wavecode_%d_%s" % (n, s) for s in settings.split()]
    for key, code in (("init", init), ("per_frame", frame), ("per_point", point)):
        out += ["wave_%d_%s%d=%s" % (n, key, i, l.strip()) for i, l in enumerate([x for x in code.strip().splitlines() if x.strip()], 1)]
    return "\n".join(out) + "\n"


COLOURS = """
wave_r = 0.5 + 0.5*sin(time*0.71 + 1.0);
wave_g = 0.5 + 0.5*sin(time*0.53 + 3.1);
wave_b = 0.5 + 0.5*sin(time*0.61 + 5.2);
"""

# 1 --- a ring breathing out of the middle, the house opener
trip("Milk Run", "fDecay=0.965 fGammaAdj=1.5 nWaveMode=0 fWaveAlpha=0.9 fWaveScale=1.1 fWaveParam=-0.28 bAdditiveWaves=1 bWaveThick=1 zoom=1.02 warp=0.35 fWarpScale=1.6",
     COLOURS + """
zoom = 1.018 + 0.035*max(0, bass_att-0.9);
rot = 0.018*sin(time*0.31) + 0.01*sin(time*0.13);
""", "zoom = zoom + 0.03*sin(ang*3 + time*0.7)*rad;")

# 2 --- a record: turning grooves
trip("Spindle", "fDecay=0.975 fGammaAdj=1.6 nWaveMode=6 fWaveAlpha=0.8 fWaveScale=1.4 fWaveParam=0 bAdditiveWaves=1 bMaximizeWaveColor=1 zoom=1.0 warp=0",
     """
wave_mystery = time*0.5;
wave_r = 0.9 + 0.1*sin(time); wave_g = 0.35 + 0.3*sin(time*0.37); wave_b = 0.12 + 0.12*sin(time*0.51);
""", """
rot = 0.05 + 0.03*bass_att;
zoom = 1 + 0.012*sin(rad*34 - time*1.5);
""", extra=shape(0, "sides=40 rad=0.16 r=0.85 g=0.14 b=0.12 a=1 r2=0.5 g2=0.05 b2=0.05 a2=1 border_a=0.6 border_r=1 border_g=0.9 border_b=0.8", "rad = 0.15 + 0.03*bass_att;")
     + shape(1, "sides=24 rad=0.03 r=0 g=0 b=0 a=1 r2=0 g2=0 b2=0 a2=1 border_a=0"))

# 3 --- dust in a corner wind
trip("Dust Devil", "fDecay=0.985 fGammaAdj=1.7 nWaveMode=2 fWaveAlpha=2 fWaveScale=1.6 bWaveDots=1 bAdditiveWaves=1 warp=0.6 fWarpScale=2.3",
     """
wave_r = 0.95; wave_g = 0.62 + 0.2*sin(time*0.4); wave_b = 0.3 + 0.2*sin(time*0.6);
wave_x = 0.5 + 0.2*sin(time*0.9); wave_y = 0.5 + 0.16*sin(time*1.17);
cx = wave_x; cy = 1 - wave_y;
""", """
rot = 0.09*(1-rad)*(1-rad) * (0.6+bass_att);
zoom = 0.985 + 0.03*rad;
""")

# 4 --- two lines running apart like a run-out groove
trip("Run-Out", "fDecay=0.93 fGammaAdj=1.3 nWaveMode=7 fWaveAlpha=0.6 fWaveScale=1.7 bAdditiveWaves=1 wave_y=0.16 warp=0",
     COLOURS + "wave_mystery = 0.15*sin(time*0.23);",
     """
dy = 0.012*sign(y-0.5)*(0.6+bass);
dx = 0.006*sin(y*18 + time*1.4);
""")

# 5 --- slow warm blobs
trip("Lava Lamp", "fDecay=0.985 fGammaAdj=1.25 nWaveMode=0 fWaveAlpha=0.0 warp=1.6 fWarpScale=3.2 fWarpAnimSpeed=0.6 zoom=0.997 bTexWrap=0",
     "dy = -0.004;", extra=
     shape(0, "sides=32 r=1 g=0.35 b=0.05 a=0.32 r2=0.9 g2=0.05 b2=0.2 a2=0 border_a=0", "x = 0.5 + 0.22*sin(time*0.37); y = 0.62 + 0.22*sin(time*0.29+1); rad = 0.32 + 0.2*bass_att;")
     + shape(1, "sides=32 r=1 g=0.75 b=0.1 a=0.25 r2=1 g2=0.2 b2=0 a2=0 border_a=0", "x = 0.5 + 0.27*sin(time*0.23+2); y = 0.5 + 0.28*sin(time*0.31+4); rad = 0.2 + 0.2*mid_att;")
     + shape(2, "sides=32 r=0.5 g=0.02 b=0.35 a=0.3 r2=0.2 g2=0 b2=0.3 a2=0 border_a=0", "x = 0.5 + 0.33*sin(time*0.19+5); y = 0.4 + 0.3*sin(time*0.27+3); rad = 0.42 + 0.15*treb_att;"))

# 6 --- flying through stars pressed in wax
trip("Star Wax", "fDecay=0.97 fGammaAdj=1.9 nWaveMode=0 fWaveAlpha=0 warp=0 zoom=1.045",
     "zoom = 1.03 + 0.04*bass_att; rot = 0.012*sin(time*0.2);", "zoom = zoom + 0.05*rad;", extra=
     wave(0, "samples=90 bUseDots=1 bDrawThick=1 bAdditive=1 scaling=1 smoothing=0 a=0.9", """
k = sample*937.1 + floor(time*2 + sample*7)*61.7;
an = k - floor(k/6.2832)*6.2832;
ds = 0.06 + 0.22*(0.5+0.5*sin(k*3.7));
x = 0.5 + ds*cos(an)*0.625; y = 0.5 + ds*sin(an);
r = 0.7 + 0.3*sin(k); g = 0.75 + 0.2*sin(k*1.7); b = 1;
a = 0.25 + 0.5*treb_att*above(sin(k*9), 0);
"""))

# 7 --- the deep one: a spectrum flower that folds in
trip("Deep Cut", "fDecay=0.95 fGammaAdj=1.3 nWaveMode=0 fWaveAlpha=0 warp=0.2 fWarpScale=1.3",
     "zoom = 1.03 + 0.02*sin(time*0.21); rot = 0.03*sin(time*0.17);",
     "zoom = zoom - 0.05*cos(ang*6 + time*0.5)*rad; rot = rot + 0.02*sin(rad*9 - time);", extra=
     wave(0, "samples=256 bSpectrum=1 bAdditive=1 scaling=1.4 smoothing=0.6 a=0.5", """
an = sample*6.2832*2 + time*0.2;
ds = 0.1 + min(0.28, value1*0.9)*(1 - sample*0.5);
x = 0.5 + ds*cos(an)*0.625; y = 0.5 + ds*sin(an);
r = 0.1 + 0.6*sample; g = 0.25 + 0.25*sin(time*0.4 + sample*4); b = 0.85 - 0.5*sample;
a = 0.5*min(1, (1-sample)*8);
"""))

# 8 --- rings of smoke
trip("Smoke Ring", "fDecay=0.982 fGammaAdj=1.5 nWaveMode=0 fWaveAlpha=0.55 fWaveScale=0.6 fWaveParam=-0.42 bMaximizeWaveColor=0 warp=1.1 fWarpScale=1.1 fWarpAnimSpeed=1.4 zoom=1.012",
     """
s = 0.5 + 0.18*sin(time*0.33);
wave_r = s; wave_g = s*0.98; wave_b = s*1.12;
wave_y = 0.45 + 0.1*sin(time*0.21); wave_x = 0.5 + 0.12*sin(time*0.17);
zoom = 1.01 + 0.02*bass_att;
""")

# 9 --- petals
trip("B-Side Bloom", "fDecay=0.97 fGammaAdj=1.5 nWaveMode=0 fWaveAlpha=0 warp=0 zoom=1.02 fVideoEchoAlpha=0.5 fVideoEchoZoom=1 nVideoEchoOrientation=3",
     "rot = 0.02*sin(time*0.3); zoom = 1.015 + 0.015*bass_att;", "zoom = zoom + 0.04*sin(ang*5 - time*0.6)*(1-rad);", extra=
     wave(0, "samples=400 bAdditive=1 scaling=0.5 smoothing=0.7 a=0.75", """
an = sample*6.2832;
ds = 0.2 + 0.12*sin(an*5 + time) + value1*0.35;
x = 0.5 + ds*cos(an + time*0.15)*0.625; y = 0.5 + ds*sin(an + time*0.15);
r = 0.95; g = 0.25 + 0.25*sin(an*5 + time*1.3); b = 0.55 + 0.4*sin(time*0.37);
"""))

# 10 --- rain in a lit street
trip("Neon Rain", "fDecay=0.972 fGammaAdj=2.4 nWaveMode=0 fWaveAlpha=0 warp=0 bTexWrap=0",
     "dy = 0.018 + 0.012*bass_att; dx = 0.002*sin(time*0.4);", "sx = 1; dx = dx + 0.0015*sin(y*40 + time*3);", extra=
     wave(0, "samples=240 bUseDots=1 bDrawThick=1 bAdditive=1 scaling=1 smoothing=0.2 a=1", """
k = sin(sample*911.7 + floor(time*1.5 + sample*3)*0.37)*0.5 + 0.5;
x = k; y = 0.02 + 0.5*abs(sin(sample*77.7 + floor(time*8)*1.9));
c = sin(k*9 + time*0.2);
r = 0.5 + 0.5*c; g = 0.25 + 0.2*sin(k*23); b = 0.95;
a = min(1, 0.3 + abs(value1)*2.2);
"""))

# 11 --- through the hole in the middle
trip("Tunnel 45", "fDecay=0.985 fGammaAdj=1.9 nWaveMode=0 fWaveAlpha=0.9 fWaveScale=0.8 fWaveParam=0.75 bAdditiveWaves=1 bWaveThick=1 warp=0.3 zoom=0.96 bDarkenCenter=1",
     COLOURS + """
zoom = 0.965 - 0.02*bass_att;
cx = 0.5 + 0.09*sin(time*0.43); cy = 0.5 + 0.09*sin(time*0.37);
""", "rot = 0.06*(1 - rad) + 0.02*sin(time*0.3);")

# 12 --- a grid that grows
trip("Static Garden", "fDecay=0.97 fGammaAdj=1.6 nWaveMode=4 fWaveAlpha=0.7 fWaveScale=1.2 bAdditiveWaves=1 nMotionVectorsX=28 nMotionVectorsY=18 mv_l=2.2 mv_r=0.2 mv_g=0.85 mv_b=0.45 mv_a=0.16 warp=0.9 fWarpScale=0.8",
     """
wave_r = 0.2; wave_g = 0.9; wave_b = 0.5 + 0.4*sin(time*0.5);
wave_y = 0.5 + 0.2*sin(time*0.27);
""", "zoom = 1 + 0.02*sin(x*12 + time)*sin(y*9 - time*0.8)*bass_att; rot = 0.01*sin(x*7)*cos(y*7);")

# 13 --- coil
trip("Copper Coil", "fDecay=0.972 fGammaAdj=1.6 nWaveMode=0 fWaveAlpha=0 warp=0 zoom=1.01",
     "rot = 0.035; zoom = 1.008 + 0.02*bass_att;", extra=
     wave(0, "samples=512 bAdditive=1 scaling=0.35 smoothing=0.8 a=0.85", """
an = sample*6.2832*5 + time;
ds = 0.05 + sample*0.42 + value1*0.35;
x = 0.5 + ds*cos(an)*0.625; y = 0.5 + ds*sin(an);
r = 0.95; g = 0.42 + 0.3*sin(sample*9 + time*0.6); b = 0.14 + 0.12*sin(time*0.7);
"""))

# 14 --- lights going by a window
trip("Night Bus", "fDecay=0.955 fGammaAdj=1.5 nWaveMode=0 fWaveAlpha=0 warp=0.15 bTexWrap=0",
     "dx = -0.03 - 0.02*bass_att;", "dy = 0.004*sin(x*9 + time*2);", extra=
     shape(0, "sides=20 r=1 g=0.8 b=0.35 a=0.35 r2=1 g2=0.4 b2=0.1 a2=0 border_a=0 additive=1", "x = 0.98; y = 0.3 + 0.1*sin(floor(time*1.5)*2.4); rad = 0.1*above(sin(time*9.4),0.1)*bass_att;")
     + shape(1, "sides=20 r=1 g=0.1 b=0.1 a=0.35 r2=0.8 g2=0 b2=0.1 a2=0 border_a=0 additive=1", "x = 0.97; y = 0.64 + 0.08*sin(floor(time*2.1)*1.7); rad = 0.07*above(sin(time*13.2),0)*mid_att;")
     + shape(2, "sides=20 r=0.2 g=0.6 b=1 a=0.25 r2=0.1 g2=0.2 b2=0.9 a2=0 border_a=0 additive=1", "x = 0.98; y = 0.47 + 0.16*sin(floor(time*0.9)*3.1); rad = 0.14*above(sin(time*5.6),0.3)*treb_att;"))

# 15 --- an eye of glass
trip("Glass Eye", "fDecay=0.98 fGammaAdj=1.5 nWaveMode=1 fWaveAlpha=0.65 fWaveScale=0.9 fWaveParam=-0.35 bAdditiveWaves=1 warp=0 fVideoEchoAlpha=0.4 fVideoEchoZoom=1.6 nVideoEchoOrientation=1",
     COLOURS, """
zoom = 1 + 0.06*(0.35 - rad)*bass_att;
rot = 0.05*sin(time*0.4)*(0.5-rad);
sx = 1 + 0.01*sin(time*0.7); sy = 1 - 0.01*sin(time*0.7);
""")

# 16 --- wobbling jelly, inverted light
trip("Jelly Press", "fDecay=0.97 fGammaAdj=1.2 nWaveMode=0 fWaveAlpha=0 warp=2.4 fWarpScale=2.6 fWarpAnimSpeed=1.2 zoom=1.005", "", extra=
     shape(0, "sides=5 additive=0 r=0.1 g=0.9 b=0.8 a=0.35 r2=0.6 g2=0.1 b2=0.9 a2=0.5 border_a=0.7 border_r=1 border_g=1 border_b=1 thickOutline=1",
           "ang = time*0.4; rad = 0.4 + 0.3*bass_att; r = 0.5+0.5*sin(time*0.6); g2 = 0.4+0.4*sin(time*0.47); sides = 5;")
     + shape(1, "sides=3 additive=1 r=1 g=0.5 b=0.1 a=0.3 r2=0.2 g2=0 b2=0.6 a2=0 border_a=0.4", "ang = -time*0.7; rad = 0.25 + 0.35*treb_att;"))

# 17 --- petrol on water
trip("Oil Slick", "fDecay=0.992 fGammaAdj=1.0 nWaveMode=5 fWaveAlpha=2.2 fWaveScale=1.5 bAdditiveWaves=1 warp=1.9 fWarpScale=1.9 bSolarize=1 zoom=1.002",
     """
wave_r = 0.5 + 0.5*sin(time*1.1); wave_g = 0.5 + 0.5*sin(time*1.3+2); wave_b = 0.5 + 0.5*sin(time*0.9+4);
rot = 0.006*sin(time*0.2);
""", "dx = 0.003*sin(y*11 + time*0.6); dy = 0.003*cos(x*9 - time*0.5);")

# 18 --- lanterns
trip("Paper Lantern", "fDecay=0.975 fGammaAdj=1.35 nWaveMode=0 fWaveAlpha=0 warp=0.5 zoom=1.004", "dy = -0.006;", extra=
     shape(0, "sides=6 num_inst=7 r=1 g=0.62 b=0.2 a=0.28 r2=0.9 g2=0.2 b2=0.05 a2=0.05 border_a=0.25 border_r=1 border_g=0.8 border_b=0.5", """
k = instance*1.37;
x = 0.5 + 0.42*sin(time*0.16 + k*2.1); y = 0.5 + 0.36*sin(time*0.21 + k*3.3);
rad = 0.08 + 0.09*bass_att*(0.6 + 0.4*sin(k*5)); ang = 0.3*sin(time*0.5 + k);
g = 0.45 + 0.25*sin(k*2 + time*0.3);
"""))

# 19 --- mirrored sunburst
trip("Solar Flip", "fDecay=0.9 fGammaAdj=1.3 nWaveMode=0 fWaveAlpha=0 warp=0 fVideoEchoAlpha=0.5 fVideoEchoZoom=1 nVideoEchoOrientation=1",
     "zoom = 1.04 + 0.03*bass_att;", "zoom = zoom + 0.06*sin(ang*8 + time); rot = 0.02*sin(time*0.6);", extra=
     shape(0, "sides=3 num_inst=12 additive=1 r=1 g=0.5 b=0.12 a=0.13 r2=0.9 g2=0.1 b2=0.05 a2=0 border_a=0", """
k = instance*0.5236;
ang = k + time*0.3; rad = 0.1 + 0.16*bass_att; x = 0.5 + 0.06*cos(k); y = 0.5 + 0.1*sin(k);
"""))

# 20 --- the last picture inside the last picture
trip("Infinity Crate", "fDecay=0.94 fGammaAdj=1.5 nWaveMode=0 fWaveAlpha=0.0 warp=0", "", extra=
     shape(0, "sides=4 textured=1 r=0.9 g=0.86 b=0.9 a=1 r2=0.93 g2=0.9 b2=0.93 a2=1 border_a=0", "rad = 1.18; ang = 0.06*sin(time*0.5) + 0.02*bass; tex_zoom = 0.94 + 0.03*sin(time*0.3);")
     + shape(1, "sides=4 r=0 g=0 b=0 a=0 r2=0 g2=0 b2=0 a2=0 border_a=1 thickOutline=1", """
rad = 0.5 + 0.28*bass_att; ang = time*0.3;
border_r = 0.6+0.4*sin(time*0.7); border_g = 0.35+0.3*sin(time*0.9+2); border_b = 0.6+0.4*sin(time*0.5+4);
""") + wave(0, "samples=200 bAdditive=1 scaling=0.4 smoothing=0.5 a=0.35", "x = 0.28 + sample*0.44; y = 0.5 + value1*0.5; r = 1; g = 0.95; b = 0.85;"))

# 21 --- ribbons
trip("Ribbon Candy", "fDecay=0.965 fGammaAdj=1.5 nWaveMode=0 fWaveAlpha=0 warp=0.3 zoom=1", "dx = 0.004*sin(time*0.6);",
     "dy = 0.012*sin(x*6.2832 + time*0.9); zoom = 1 + 0.015*cos(y*9 - time);", extra=
     wave(0, "samples=300 bAdditive=1 bDrawThick=1 scaling=0.4 smoothing=0.8 a=0.7", "x = sample; y = 0.35 + 0.16*sin(sample*7 + time*1.1) + value1*0.5; r = 1; g = 0.2; b = 0.45 + 0.3*sin(time*0.5 + sample*3);")
     + wave(1, "samples=300 bAdditive=1 bDrawThick=1 scaling=0.4 smoothing=0.8 a=0.7", "x = sample; y = 0.65 + 0.16*sin(sample*6 - time*0.9) + value2*0.5; r = 0.15; g = 0.75; b = 0.95;"))

# 22 --- moths
trip("Moth Light", "fDecay=0.978 fGammaAdj=1.7 nWaveMode=0 fWaveAlpha=0 warp=0.8 fWarpScale=0.7 zoom=0.995", "", extra=
     shape(0, "sides=30 r=1 g=0.93 b=0.7 a=0.35 r2=1 g2=0.7 b2=0.3 a2=0 border_a=0 additive=1", "rad = 0.08 + 0.1*bass_att;")
     + shape(1, "sides=3 num_inst=16 r=0.95 g=0.9 b=0.8 a=0.8 r2=0.6 g2=0.45 b2=0.3 a2=0.3 border_a=0", """
k = instance*2.4;
ds = 0.12 + 0.25*abs(sin(time*0.37 + k*1.7)) + 0.05*treb_att;
an = time*(0.5 + 0.12*sin(k)) + k;
x = 0.5 + ds*cos(an)*0.75; y = 0.5 + ds*sin(an*1.1);
rad = 0.012 + 0.02*abs(sin(time*11 + k)); ang = an + 1.57;
"""))

# 23 --- pulled down
trip("Undertow", "fDecay=0.98 fGammaAdj=1.45 nWaveMode=4 fWaveAlpha=0.85 fWaveScale=1.5 fWaveParam=0.4 bAdditiveWaves=1 wave_y=0.8 warp=0.7 fWarpScale=1.4",
     "wave_r = 0.1 + 0.1*sin(time*0.4); wave_g = 0.55 + 0.25*sin(time*0.3); wave_b = 0.95;",
     "dy = 0.008 + 0.006*sin(x*10 + time*0.7)*bass_att; dx = 0.006*sin(y*8 + time*0.9); zoom = 1 - 0.01*y;")

# 24 --- the lights come on
trip("Last Call", "fDecay=0.95 fGammaAdj=1.6 nWaveMode=0 fWaveAlpha=0.8 fWaveScale=1.2 fWaveParam=-0.1 bAdditiveWaves=1 warp=0 fVideoEchoAlpha=0.5 fVideoEchoZoom=2 nVideoEchoOrientation=3",
     """
hit = above(bass, 1.35);
beat = beat*0.9 + hit*0.1;
wave_r = 0.95; wave_g = 0.25 + 0.6*beat; wave_b = 0.2 + 0.7*sin(time*0.31)*sin(time*0.31);
rot = 0.05*sin(time*0.25); zoom = 1.02 + 0.06*beat;
""", "zoom = zoom + 0.05*sin(rad*14 - time*2.5); rot = rot + 0.03*sin(ang*4);")

# 25 --- a groove cut as a spiral
trip("Spiral Cut", "fDecay=0.96 fGammaAdj=1.5 nWaveMode=0 fWaveAlpha=0.85 fWaveScale=1.05 fWaveParam=-0.2 bAdditiveWaves=1 bWaveThick=1 warp=0.4 zoom=1.01",
     COLOURS + """
rot = 0.04 + 0.02*sin(time*0.2);
zoom = 1.012 + 0.02*bass_att;
""", "rot = rot + 0.045*rad; zoom = zoom + 0.02*sin(ang*2 - time*0.4);")

# 26 --- one ring of glass
trip("Glass Halo", "fDecay=0.975 fGammaAdj=1.7 nWaveMode=0 fWaveAlpha=0.4 fWaveScale=0.5 fWaveParam=-0.45 bAdditiveWaves=1 warp=0 zoom=1.008 bDarkenCenter=1",
     """
wave_r = 0.75 + 0.2*sin(time*0.4); wave_g = 0.85; wave_b = 1;
rot = 0.012*sin(time*0.33);
zoom = 1.006 + 0.012*bass_att;
""", extra=shape(0, "sides=48 rad=0.42 r=0.15 g=0.35 b=0.9 a=0.18 r2=0.55 g2=0.8 b2=1 a2=0.45 border_a=0.85 border_r=0.8 border_g=0.9 border_b=1 thickOutline=1",
                 "rad = 0.36 + 0.07*bass_att; a2 = 0.25 + 0.4*treb_att;"))

# 27 --- lamps going past overhead
trip("Streetlamp", "fDecay=0.968 fGammaAdj=1.55 nWaveMode=0 fWaveAlpha=0 warp=0 bTexWrap=0",
     "dy = 0.012 + 0.01*bass_att; dx = 0.002*sin(time*0.3);", extra=
     shape(0, "sides=16 num_inst=7 additive=1 r=1 g=0.86 b=0.4 a=0.45 r2=1 g2=0.45 b2=0.1 a2=0 border_a=0", """
k = instance*1.05;
x = 0.12 + instance*0.12;
y = 0.2 + 0.05*sin(time*0.7 + k);
rad = 0.05 + 0.06*bass_att*above(sin(time*2.2 + k), 0);
"""))

# 28 --- a ring that fires outward and dies
trip("Shock Ring", "fDecay=0.93 fGammaAdj=1.35 nWaveMode=0 fWaveAlpha=0.55 fWaveScale=0.75 bAdditiveWaves=1 bWaveThick=1 warp=0 zoom=1.012",
     COLOURS + """
boom = boom + 0.014 + 0.06*max(0, bass_att - 1);
boom = if(above(boom, 1.15), 0, boom);
q1 = boom;
zoom = 1.01 + 0.035*max(0, bass_att - 1);
""", extra=shape(0, "sides=42 additive=1 r=1 g=0.72 b=0.28 a=0.65 r2=1 g2=0.3 b2=0.08 a2=0 border_a=0.8 border_r=1 border_g=0.9 border_b=0.7 thickOutline=1",
                 "rad = 0.05 + q1*0.9; a = 0.12 + 0.7*(1 - min(1, q1)); border_a = a;"))

# 29 --- warm wax sliding down
trip("Wax Melt", "fDecay=0.98 fGammaAdj=1.3 nWaveMode=4 fWaveAlpha=0.6 fWaveScale=1.15 bAdditiveWaves=1 wave_y=0.7 warp=1.35 fWarpScale=2.1 fWarpAnimSpeed=0.4 zoom=1.004",
     """
wave_r = 0.95; wave_g = 0.42 + 0.2*sin(time*0.3); wave_b = 0.12;
dy = 0.007;
""", "dx = 0.004*sin(y*8 + time*0.5); sy = 1 + 0.045*sin(x*6 + time*0.4);")

# 30 --- slow leaves
trip("Orchard", "fDecay=0.976 fGammaAdj=1.4 nWaveMode=0 fWaveAlpha=0 warp=0.3 zoom=1.006",
     "rot = 0.008*sin(time*0.25);", extra=
     shape(0, "sides=7 num_inst=9 r=0.15 g=0.72 b=0.28 a=0.3 r2=0.05 g2=0.28 b2=0.08 a2=0.05 border_a=0", """
k = instance*0.7;
x = 0.5 + 0.34*sin(time*0.17 + k*2.3);
y = 0.5 + 0.3*sin(time*0.21 + k*1.7);
rad = 0.11 + 0.05*sin(time*0.4 + k) + 0.04*mid_att;
ang = time*0.2 + k;
""") + shape(1, "sides=5 num_inst=5 r=0.95 g=0.35 b=0.45 a=0.24 r2=0.55 g2=0.1 b2=0.2 a2=0 border_a=0", """
k = instance*1.25;
x = 0.5 + 0.22*sin(time*0.13 + k);
y = 0.42 + 0.2*sin(time*0.19 + k*1.4);
rad = 0.07 + 0.05*treb_att;
"""))

# 31 --- one bright line travelling the glass
trip("Scan Line", "fDecay=0.945 fGammaAdj=1.5 nWaveMode=7 fWaveAlpha=0.75 fWaveScale=0.85 fWaveParam=0.02 bAdditiveWaves=1 bWaveThick=1 warp=0",
     COLOURS + """
wave_y = 0.5 + 0.4*sin(time*0.62);
dy = -0.005;
""", "dx = 0.003*sin(y*28);")

# 32 --- five tall lights
trip("Window Light", "fDecay=0.968 fGammaAdj=1.45 nWaveMode=0 fWaveAlpha=0 warp=0 zoom=0.996",
     "dy = -0.003; rot = 0.004*sin(time*0.15);", extra=
     shape(0, "sides=4 num_inst=5 r=0.95 g=0.78 b=0.4 a=0.28 r2=0.35 g2=0.15 b2=0.55 a2=0.08 border_a=0.4 border_r=0.95 border_g=0.82 border_b=0.5", """
x = 0.18 + instance*0.16;
y = 0.46 + 0.04*sin(time*0.3 + instance);
rad = 0.11 + 0.04*bass_att;
border_a = 0.25 + 0.4*bass_att;
"""))


def main():
    here = os.path.dirname(os.path.abspath(__file__))
    out = ["// mc_presets.h - generated by tools/presets.py; edit that file, not this one.", "// SPDX-License-Identifier: MIT",
           "#ifndef MC_PRESETS_H", "#define MC_PRESETS_H", "", "namespace mc {", "", "struct BuiltIn { const char* name; const char* text; };", "",
           "static const BuiltIn kBuiltIns[] = {"]
    for n, t in P:
        out.append('    { "%s", R"milk(%s\n)milk" },' % (n, t))
    out += ["};", "constexpr int kNumBuiltIns = %d;" % len(P), "", "} // namespace mc", "#endif", ""]
    with open(os.path.join(here, "..", "src", "mc_presets.h"), "w", encoding="utf-8", newline="\n") as f:
        f.write("\n".join(out))
    print("%d trips" % len(P))


if __name__ == "__main__":
    main()
