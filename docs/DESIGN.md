# Milkcratez: design notes

**The ask (2026-12-12):** purely visual; the classic player spectrum and the liquid feedback visualizer; watermarks only on
the first screen; settings panel first, then full screen; three taps in a row to leave.

- **Name and uid** (`Mlkz`) are a proposal; the user has not confirmed them.
- **No watermark in full screen**, nor in the page view: the wordmark and the signature are on VISUALS only.
- **Parameter 0 is Sens, not a volume**: the plugin has no say in the sound, and Sens is as harmless to the MPC's nudge.
- **No BENT page**: nothing to bend, the audio is bit-exact.
- **Clean room.** MilkDrop3 and its mirror state no licence for our use, Milkrack is LGPL: no code and no preset was
  copied. The engine is written from the published meaning of the preset variables; the 32 trips are ours
  (`tools/presets.py`). 16 community presets were used as a private compatibility test and are not in the project.
- **Skin (0.1.1, 2026-12-12, user's request):** a late-90s desktop music player instead of the blue milk crate; the knobs keep
  their order. Two windows drawn at half size and doubled (2 x 2 pixels). Our own pixels: no player's name, logo or
  skin files. Print is Silkscreen (OFL); live values stay Titillium Web. **0.2.0, user's choice:** the left window is
  the visualizer. That pass was a frozen still, so the knobs did nothing there. **0.2.1:** a 16×10 lamp grid fed by the
  same drawing as full screen, so the page moves. Six more pictures: Halo, Plasma, Rain, Coil, Bloom, Warp. Q-Link
  columns stay where they were.

## The pictures (2026-12-12)

Trip is the liquid one: last frame, bent a little, with the wave drawn on. The other six are separate pictures in
`mc_show.h`, sharing the bar colours. On a PC at 480×300 they cost well under 2 ms a frame (a trip is about 3 to 5).

- **Ring** — solid bars around a circle, peak dots, the wave drawn in the hole.
- **Stars** — points flying out of the middle. A loud bass moment throws a burst.
- **City** — the spectrum as towers along both sides of a street, nearer rows larger.
- **Flame** — the spectrum heats the bottom row; heat rises and cools.
- **Figure** — left channel against right, phosphor trail, a glass and a crosshair.
- **Dots** — a grid of lamps, columns following the bands.

`q1`..`q32` in a trip's equations keep their value from frame to frame (fixed 2026-12-12: they were being cleared).
A name you invent (`boom = boom + 0.01`) already did. Don't name a C++ variable `near` or `far`: old Windows
headers turn those words into macros, and the native build fails.

Community preset packs stay out. The text format is old and widely copied, but the pictures inside it belong to the
people who wrote them, and almost none of those files say we may ship them. A folder that says MIT is the folder's
licence, not each picture's. Dropping your own `.milk` files into `Content/Presets` is unchanged.

## Files

`mc_audio.h` tap + analysis; `mc_expr.h` equation compiler; `mc_preset.h` `.milk` reader; `mc_trip.h` 32x20 mesh warp, waves,
shapes, colour stage; `mc_show.h` ring, stars, city, flame, figure, dots; `mc_classic.h` bars, scope, print; `mc_screen.h` the display (Linux: DRM overlay + evdev; Windows
desktop: a window; else none); `Milkcratez.cpp` parameters, programs, the picture thread.

## Full screen on the MPC (mc_screen.h)

The MPC app owns the display (DRM master). We are in its process, so we duplicate its handle, create a small dumb buffer
and SETPLANE it on an unused RGB overlay layer above the app's, stretched to the panel (800x1280, mounted sideways: view
(x, y) is panel (y, 1279 - x)). After that only memory writes. Touch is read from evdev and grabbed only while no finger
is down, and released likewise, so the app never sees half a touch. Everything is closed by the kernel if we die.
Known unknowns until it has run on a device: whether a spare layer exists and may be scaled, the layer order, whether
the app's handle is found, tearing, CPU.


## 0.3.0 style browser and scene authoring (2026-12-13)

The folder column is a browser. A style tap only changes the visible scene buttons. A scene button writes the
same Visual parameter as the first Q-Link. A change to the playing visual brings that style into view. The
original parameter indices and program slots stay in their original order. The additional UI parameters are
appended after the live lamp grid.

The PC references informed two decisions. NestDrop pairs a curated preset library with a live preview, which
inspired keeping the monitor active while browsing. [NestDrop](https://nestimmersion.ca/nestdrop.php)
Synesthesia gives each scene its own audio response, while Magic allows different properties to respond to
the input. In Studio, bass drives large gestures, mids carry motion, and highs pick out edges or highlights.
[Synesthesia](https://synesthesia.live/) · [Magic Music Visuals](https://magicmusicvisuals.com/)

To add a compiled scene:

1. Append its row to `src/mc_visuals.inc` with a style name. C++ takes the choice order from this file, and
   the skin generator reads the same file for the touch buttons. Each style column fits five scene buttons.
2. Implement drawing on the picture thread and add its dispatch to `Milkcratez::paint`. The page and full
   screen call this entry point at different resolutions. Use normalized coordinates and bounded work.
   `src/mc_studio.h` demonstrates palette tables, frequency bands, and caching polar coordinates on resize.
3. Append a program in `addPrograms()`, add an offline frame check in `tests/render.cpp`, and run
   `python tools/build_all.py` plus the desktop and preset-report checks. On Windows,
   `python tests/panel_win.py` exercises all sixteen main-screen dials and labels, touch and imported folders.

For an additional feedback trip, add an original file to a named folder in `Content/Presets`. Built-in trip
definitions live in `tools/presets.py`. Reserve existing factory and loose-file slots when extending a shipped library.
The shipped renderer does not evaluate desktop GPU shaders.
