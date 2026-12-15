"""Windows only: opens the desktop build's full-screen window for a few seconds, plays a beat through the plugin,
saves what is on the screen, then leaves with three clicks posted to that window only.  Usage: fullscreen_win.py <dll> <out dir>"""
import ctypes as C
import ctypes.wintypes as WT
import math
import os
import random
import sys
import time
from PIL import ImageGrab

u = C.windll.user32
u.SetProcessDPIAware()
P = C.c_void_p
DISP = C.CFUNCTYPE(C.c_ssize_t, P, C.c_int, C.c_int, C.c_ssize_t, P, C.c_float)
SETP = C.CFUNCTYPE(None, P, C.c_int, C.c_float)
GETP = C.CFUNCTYPE(C.c_float, P, C.c_int)
PROC = C.CFUNCTYPE(None, P, C.POINTER(C.POINTER(C.c_float)), C.POINTER(C.POINTER(C.c_float)), C.c_int)


class AEffect(C.Structure):
    _fields_ = [("magic", C.c_int), ("disp", DISP), ("old", P), ("setp", SETP), ("getp", GETP), ("nprog", C.c_int), ("npar", C.c_int),
                ("nin", C.c_int), ("nout", C.c_int), ("flags", C.c_int), ("r1", P), ("r2", P), ("delay", C.c_int), ("q1", C.c_int),
                ("q2", C.c_int), ("io", C.c_float), ("obj", P), ("user", P), ("uid", C.c_int), ("ver", C.c_int), ("run", PROC)]


host = DISP(lambda e, op, i, v, p, f: 2400 if op == 1 else 0)
lib = C.CDLL(os.path.abspath(sys.argv[1]))
lib.VSTPluginMain.restype = C.POINTER(AEffect)
e = lib.VSTPluginMain(host)
fx = e.contents
assert fx.magic == 0x56737450, hex(fx.magic)
fx.disp(e, 0, 0, 0, None, 0); fx.disp(e, 10, 0, 0, None, 48000); fx.disp(e, 11, 0, 480, None, 0); fx.disp(e, 12, 0, 1, None, 0)
N = 480
ins = [(C.c_float * N)() for _ in range(2)]
outs = [(C.c_float * N)() for _ in range(2)]
ip = (C.POINTER(C.c_float) * 2)(*[C.cast(b, C.POINTER(C.c_float)) for b in ins])
op = (C.POINTER(C.c_float) * 2)(*[C.cast(b, C.POINTER(C.c_float)) for b in outs])
noise = [random.uniform(-1, 1) for _ in range(4801)]
pos = 0
same = True


def play(sec):
    global pos, same
    end = time.perf_counter() + sec
    while time.perf_counter() < end:
        for i in range(N):
            t = ((pos + i) % 24000) / 48000
            k = math.sin(60 * t + 12 * (1 - math.exp(-t * 30))) * math.exp(-t * 7) * .7
            h = noise[(pos + i) % 4801] * math.exp(-((t * 4 % 1) / 4) * 60) * .2
            s = .18 * math.sin((pos + i) * 2 * math.pi * 220 / 48000) + .1 * math.sin((pos + i) * 2 * math.pi * 1330 / 48000)
            ins[0][i] = k + h + s; ins[1][i] = k - h * .6 + s * .7
        fx.run(e, ip, op, N)
        same = same and bytes(ins[0]) == bytes(outs[0]) and bytes(ins[1]) == bytes(outs[1])
        pos += N
        time.sleep(max(0, .004))


find = lambda: u.FindWindowA(b"GreasyCratezMilkcratez", None)
ok = True


def check(what, good):
    global ok
    ok = ok and good
    print(("PASS  " if good else "FAIL  ") + what)


play(1)
check("no window before Full Screen is pressed", not find())
fx.setp(e, 23, 1.0); play(3)
w = find()
check("window opened", bool(w))
if w:
    r = WT.RECT(); u.GetWindowRect(w, C.byref(r))
    print("      ", r.right - r.left, "x", r.bottom - r.top)
    for i, (v, p) in enumerate(((0, 0.0), (1 / 3, 0.0), (2 / 3, 0.0), (0, 8 / 99))):
        fx.setp(e, 1, v); fx.setp(e, 2, p); play(3)
        ImageGrab.grab((r.left, r.top, r.right, r.bottom), all_screens=True).resize((960, 540)).save(os.path.join(sys.argv[2], "full_%d.png" % i))
    for _ in range(2):
        u.PostMessageA(w, 0x201, 1, 0x200020); play(.15)
    play(1.2)
    check("two taps do not leave", bool(find()))
    for _ in range(3):
        u.PostMessageA(w, 0x201, 1, 0x200020); play(.15)
    play(.6)
    check("three taps leave", not find())
    check("the Full Screen key went back off", fx.getp(e, 23) < .5)
    fx.setp(e, 23, 1.0); play(.8)
    check("it opens again", bool(find()))
t = time.perf_counter(); fx.disp(e, 12, 0, 0, None, 0); fx.disp(e, 1, 0, 0, None, 0); t = time.perf_counter() - t
check("closing the plugin in full screen closes the window (%.0f ms)" % (t * 1000), not find())
check("the sound is untouched, bit for bit", same)
sys.exit(not ok)
