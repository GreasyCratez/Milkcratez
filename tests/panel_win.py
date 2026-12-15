"""Exercise the real offscreen Windows VST2 editor (requires Pillow and pywin32).
Run after desktop_all.py Milkcratez --snap. An optional 0.2.1 DLL checks legacy projects.
"""
import ctypes as C
import json
import math
import os
from pathlib import Path
import shutil
import sys
import tempfile
import time

from PIL import Image, ImageChops
import win32con as wc
import win32gui as gui
import win32ui

ROOT = Path(__file__).resolve().parents[1]
DESKTOP = ROOT / "build/desktop/Milkcratez"
CAPTURES = ROOT / "build/desktop-snap"
P = C.c_void_p
Dispatch = C.CFUNCTYPE(C.c_ssize_t, P, C.c_int, C.c_int, C.c_ssize_t, P, C.c_float)
Set = C.CFUNCTYPE(None, P, C.c_int, C.c_float)
Get = C.CFUNCTYPE(C.c_float, P, C.c_int)


Samples = C.POINTER(C.c_float)
Process = C.CFUNCTYPE(None, P, C.POINTER(Samples), C.POINTER(Samples), C.c_int)


class Effect(C.Structure):
    _fields_ = [("magic", C.c_int), ("dispatch", Dispatch), ("old", P), ("set", Set), ("get", Get),
                ("programs", C.c_int), ("params", C.c_int), ("inputs", C.c_int), ("outputs", C.c_int),
                ("flags", C.c_int), ("reserved1", P), ("reserved2", P), ("delay", C.c_int),
                ("quality1", C.c_int), ("quality2", C.c_int), ("ratio", C.c_float),
                ("object", P), ("user", P), ("uid", C.c_int), ("version", C.c_int), ("process", Process)]


host = Dispatch(lambda _, op, i, v, p, f: 2400 if op == 1 else 0)


def pump(seconds):
    until = time.monotonic() + seconds
    while time.monotonic() < until:
        gui.PumpWaitingMessages()
        time.sleep(.005)


class Instance:
    def __init__(self, dll):
        self.lib = C.CDLL(str(dll))
        self.lib.VSTPluginMain.restype = C.POINTER(Effect)
        self.e = self.lib.VSTPluginMain(host)
        self.fx = self.e.contents
        assert self.fx.magic == 0x56737450
        self.call(0)
        self.call(10, opt=44100)
        self.call(11, value=256)
        self.call(12, value=1)

    def call(self, opcode, index=0, value=0, ptr=None, opt=0):
        return self.fx.dispatch(self.e, opcode, index, value, ptr, opt)

    def set(self, index, value):
        self.fx.set(self.e, index, value)

    def display(self, index):
        buf = C.create_string_buffer(128)
        self.call(7, index, ptr=buf)
        return buf.value.decode()

    def chunk(self):
        data = P()
        length = self.call(23, ptr=C.byref(data))
        return C.string_at(data, length)

    def restore(self, chunk):
        buf = C.create_string_buffer(chunk)
        self.call(24, value=len(chunk), ptr=buf)

    def play(self, blocks):
        size = 256
        src = [(C.c_float * size)() for _ in range(2)]
        dst = [(C.c_float * size)() for _ in range(2)]
        inputs = (Samples * 2)(*(C.cast(ch, Samples) for ch in src))
        outputs = (Samples * 2)(*(C.cast(ch, Samples) for ch in dst))
        for block in range(blocks):
            for i in range(size):
                t = (block * size + i) / 44100
                src[0][i] = .38*math.sin(2*math.pi*94*t) + .23*math.sin(2*math.pi*450*t)
                src[1][i] = .29*math.sin(2*math.pi*161*t) + .16*math.sin(2*math.pi*3150*t)
            self.fx.process(self.e, inputs, outputs, size)
            assert all(bytes(a) == bytes(b) for a, b in zip(src, dst)), "audio changed"
            pump(size / 44100)

    def close(self):
        self.call(1)


def capture(child):
    w, h = gui.GetClientRect(child)[2:]
    handle = gui.GetDC(child)
    dc = win32ui.CreateDCFromHandle(handle)
    mem = dc.CreateCompatibleDC()
    bmp = win32ui.CreateBitmap()
    bmp.CreateCompatibleBitmap(dc, w, h)
    old = mem.SelectObject(bmp)
    gui.SendMessage(child, wc.WM_PRINTCLIENT, mem.GetSafeHdc(), wc.PRF_CLIENT)
    image = Image.frombytes("RGB", (w, h), bmp.GetBitmapBits(True), "raw", "BGRX")
    mem.SelectObject(old)
    mem.DeleteDC()
    gui.ReleaseDC(child, handle)
    gui.DeleteObject(bmp.GetHandle())
    return image


def test(folder):
    params = json.loads((ROOT / "build/params.json").read_text(encoding="utf-8"))["params"]
    by_name = {p["name"]: p["index"] for p in params}
    visuals = params[by_name["Visual"]]["choices"]
    os.environ["MPC_PLUGIN_FOLDER"] = str(folder)
    dll = DESKTOP / "milkcratez.dll"
    app = Instance(dll)
    top = gui.CreateWindowEx(wc.WS_EX_TOOLWINDOW, "STATIC", "Milkcratez editor test", wc.WS_POPUP,
                             -6000, -6000, 1280, 692, 0, 0, 0, None)
    gui.ShowWindow(top, wc.SW_SHOWNOACTIVATE)
    try:
        app.call(14, ptr=top)
        child = gui.GetWindow(top, wc.GW_CHILD)
        assert child
        pump(.5)

        def click(x, y):
            point = x | (y << 16)
            gui.SendMessage(child, wc.WM_LBUTTONDOWN, wc.MK_LBUTTON, point)
            gui.SendMessage(child, wc.WM_LBUTTONUP, 0, point)
            pump(.18)

        # Test the same 16 parameters the physical Q-Links address. Both the actual filmstrip
        # and the label pixels must move. The black well must also contain text at each end.
        cols = (("Visual", "Preset", "Auto", "Blend"), ("Speed", "Motion", "Trails", "Wave"),
                ("Hue", "Color", "Light", "Mirror"), ("Look", "Fall", "Width", "Sens"))
        qmap = json.loads((folder/"Plugin Skins/Q-Links.json").read_text())["Program Mode Q-Links"]
        for c, col in enumerate(cols):
            x = [672, 838, 1004, 1170][c]
            for r, name in enumerate(col):
                y = [100, 216, 332, 448][r]
                index = by_name[name]
                assert qmap["Q-Link " + str(13 + c - 4*r)] == index
                states = []
                for value in (0, 1):
                    app.set(index, value)
                    pump(.10)
                    im = capture(child)
                    dial = im.crop((x-35, y-35, x+35, y+35))
                    label = im.crop((x-62, y+55, x+62, y+75))
                    assert label.getchannel("G").getextrema()[1] > 160, name + " blank"
                    states.append((dial, label, app.display(index)))
                assert states[0][2] != states[1][2], name
                for part in (0, 1):
                    assert ImageChops.difference(states[0][part], states[1][part]).getbbox(), name
        print("PASS  all 16 Q-Link bindings, moving dial images, and readable changing values")
        app.call(2, value=0)
        pump(.25)
        click(330, 263)  # Studio
        assert app.display(by_name["Style"]) == "Studio" and app.display(1) == "Trip"
        for slot, name in enumerate(("Aurora", "Strata", "Iris")):
            click(472, 119 + 36*slot)
            assert app.display(1) == name
            app.play(18)
        click(472, 119)
        app.set(by_name["Speed"], .85)
        app.play(75)
        CAPTURES.mkdir(exist_ok=True)
        capture(child).save(CAPTURES / "studio.png")
        # Drag a real dial and check the plugin value.
        index = by_name["Speed"]
        start = app.fx.get(app.e, index)
        for msg, flags, y in [(wc.WM_LBUTTONDOWN, 1, 100), (wc.WM_MOUSEMOVE, 1, 144), (wc.WM_LBUTTONUP, 0, 144)]:
            gui.SendMessage(child, msg, flags, 838 | (y << 16))
        assert abs(app.fx.get(app.e, index) - start) > .01
        print("PASS  style browsing, three scene taps, bit-exact stereo audio, and touch drag")

        click(330, 119)  # Trips
        click(472, 119)  # Trip
        app.set(by_name["Order"], 0)
        app.set(by_name["Auto"], 0)
        for expected in ("Loose files", "Dub", "Dub/Deep"):
            click(515, 240)  # next folder
            assert app.display(by_name["Trip Folder"]) == expected, expected
        assert app.display(2) == "A"
        click(220, 399)
        assert app.display(2) == "Z"
        click(220, 399)
        assert app.display(2) == "A"
        click(90, 399)
        assert app.display(2) == "Z"
        saved = app.chunk()
        click(440, 240)
        assert app.display(by_name["Trip Folder"]) == "Dub"
        print("PASS  folder navigation, mixed-case imports, and in-folder wrap")
    finally:
        app.call(15)
        gui.DestroyWindow(top)
        app.close()

    # Reindex the user's library and verify restoration by relative file name.
    (folder / "Content/Presets/Added.milk").write_text("[preset00]\nfDecay=0.97\n")
    app = Instance(dll)
    try:
        app.restore(saved)
        pump(.5)
        assert app.display(2) == "Z" and app.display(by_name["Trip Folder"]) == "Dub/Deep"
        app.set(by_name["Auto"], 1/8)  # eight seconds
        pump(8.5)
        assert app.display(2) == "A" and app.display(by_name["Now Playing"]) == "A"
        print("PASS  project recall after reindex and Auto updates the actual Preset control")
        if len(sys.argv) > 1:
            old = Instance(Path(sys.argv[1]).resolve())
            try:
                for v in range(16):
                    old.set(1, v/15)
                    old.set(by_name["Look"], (v % 6)/5)
                    app.restore(old.chunk())
                    assert app.display(1) == visuals[v]
                    assert app.display(by_name["Look"]) == old.display(by_name["Look"])
                print("PASS  all 16 legacy Visual slots and six Look slots restored from 0.2.1")
            finally:
                old.close()
    finally:
        app.close()


if __name__ == "__main__":
    with tempfile.TemporaryDirectory() as tmp:
        root = Path(tmp)
        shutil.copytree(DESKTOP / "Plugin Skins", root / "Plugin Skins")
        for name in ("Root.milk", "Dub/Only.MiLk", "Dub/Deep/A.milk", "Dub/Deep/Z.MILK"):
            file = root / "Content/Presets" / name
            file.parent.mkdir(parents=True, exist_ok=True)
            file.write_text("[preset00]\nfDecay=0.97\n")
        test(root)
