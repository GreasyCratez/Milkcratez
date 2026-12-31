# Milkcratez

Music visuals for the MPC's screen, and nothing else. Put it on a track or on the master, press **FULL SCREEN**, and the
picture takes over the whole display. **Tap the screen three times in a row to come back.** The sound passes through
untouched, bit for bit.

Five style folders hold 19 visualizers. Browse the folders while the current scene plays. Trip adds 32 factory
presets and up to 68 of your own files. The Studio scenes use the incoming bass, midrange and treble to move
different parts of the picture.

![Milkcratez Studio scenes](docs/pictures/studio.png)

- GreasyCratez stereo effect, uid `Mlkz`, version 0.3.0.
- Requires MPC OS 3.10.1 or later with External Plugin Support enabled.
- **Status (2026-12-13)** 0.3.0 verified on Windows. The last hardware observation was full-screen motion on
  the Key 61 in 0.2.0. The current build still needs a Key 61 check.

## Install

Copy the folder `GreasyCratez - VST - Milkcratez` into a folder named `VST2 Plugins` on your MPC's drive. Turn on
Preferences > Enhancements (Beta) > Enable Enhancements and External Plugin Support, and restart the MPC. Load it as an
insert effect.

## The page

The left window shows a live 16 × 10 lamp preview. Tap a **Style**, then a **Scene**. Browsing styles lets
the current visual keep playing until you tap a scene. Changing **Visual**, directly or through a program, brings its style into view. The title above the lamps names the scene or playing trip. **FULL SCREEN** opens the sharp
render. Three taps return to the page.

| Style | Scenes |
|---|---|
| Trips | Trip, with the factory library and your own preset folders |
| Signal | Bars, Scope, Print, Figure, Dots |
| Shapes | Ring, Halo, Plasma, Coil, Bloom |
| Motion | Stars, City, Flame, Rain, Warp |
| Studio | Aurora, Strata, Iris |

**Aurora** hangs a luminous green curtain in front of a distant ribbon of blue. Bass lifts the hem and treble brings the
distant curtain forward. **Strata** draws eight layers of terrain. Frequency bands shape the ridges and
treble picks out the contour lines. **Iris** opens a bladed aperture with the bass and lights its beveled
edges on high notes. **Classic** gives each Studio scene its signature palette. Try **Dusk** or **Tide**
on Ring, City or another older scene for a new color treatment.

| Q-Link column | Top to bottom |
|---|---|
| SHOW | **Visual** (all 19 scenes), **Preset** (which trip), **Auto** (the next trip by itself: 8 to 60 s, every 4 / 8 / 16 bars, or on drops), **Blend** (how long one melts into the next) |
| MOVE | **Speed**, **Motion** (how far the picture flows), **Trails** (how long light stays), **Wave** (how big the drawn wave, the ring, the towers or the lamps are) |
| COLOR | **Hue** (Trips and Studio), **Color**, **Light**, **Mirror** (2 way, 4 way, Kaleido: repeats Stars and Figure) |
| LOOK | **Look** (Classic, Ice, Fire, Crate, Mono, Rainbow, Dusk, Tide), **Fall**, **Width** (thick or thin), **Sens** (how hard it reacts; not the volume) |

The bottom controls set order, falling peaks, drawing detail, frame rate and screen orientation. The four Q-Link
columns work in full screen. On the settings page each dial shows its current value, including units or choice name.

### Add your own trip folder

1. Inside the installed plugin folder, create a directory such as `Content/Presets/Deep House` and put your
   `.milk` files in it. Nested folders also work, for example `Content/Presets/Dub/Afterhours`.
2. Reload the plugin. Tap **Trips → Trip**. The small arrows under **TRIP FOLDER** jump to the first preset in the
   previous or next folder. Files directly in `Presets` appear under **Loose files**.
3. Use the large transport arrows or **Auto** to play within that folder. **In order** follows filenames,
   **Shuffle** uses a shuffled sequence. The **Preset** Q-Link reaches across the entire library.

The library takes up to 100 trips in total. It loads the 32 factory trips first, then loose files, then named
folders in filename order, up to eight subfolder levels. Empty folders are skipped. Projects saved with 0.3.0
remember an imported trip's relative path when files are added. Keep a separate copy of your files before replacing
the plugin folder. The 1.x base format works best. GPU shader passes in 2.x files, image textures and sprites are
unsupported.

The original 20 factory programs are followed by **Polar Lights**, **Paper Mountains**, **Aperture**, **Tidal Halo**
and **Dusk Skyline**. Old SDK project chunks recall their original Visual and Look choices. Hosts that store
automation as normalized values scale those two lanes over their expanded choice lists.

## How full screen works, and what can go wrong

Plugin skins on the MPC cannot draw free pictures. So the plugin asks the MPC's display chip for a spare layer on top of
the MPC's own screen and draws there; the chip stretches it. While it is up, touches go to Milkcratez only. When it
closes, the layer is removed and the MPC's screen is there again. It changes no system file and nothing stays behind.

- It is **not an official route**. A later MPC OS may refuse it. If there is no spare layer, FULL SCREEN shows 19 big bars
  inside the plugin page instead, and three taps still end it.
- It never opens by itself: a saved project always loads on the settings page.
- One Milkcratez can be in full screen at a time.
- Hardware buttons still work while it is up, but you cannot see what they do.

## What is not there

- `.milk` files of the 2.x kind show only their base layer: their shader programs are ignored. Text, sprites and
  picture-file textures are ignored too.
- **MPC Sample**: it loads, but its small screen is not supported: there is nothing to see. Do not bother.
- On a Mac there is no full-screen window yet, only the big bars in the page.
- Instruments cannot feed it directly: it is an effect, it shows what runs through its track.

## Load on the MPC

Sound first: the audio side only copies samples. The picture has its own low-priority thread and draws fewer pixels by
itself when frames take too long. On a PC a trip frame costs about 3 to 5 ms at the Medium size; the other pictures
cost less. The MPC is several times slower. **Not measured on an MPC yet.** If other plugins struggle, set DETAIL to LOW and FRAMES to 20.

## Build

`python tools/build_all.py` (pictures, skin, native + arm32 + arm64, host_sim, zip), `bash tools/check_linux.sh` (Linux or
WSL: the full-screen code on a pretend display, sanitizers, the ARM drawing path), `python tests/fullscreen_win.py <dll>
<folder>` (Windows: the real full-screen window). See `docs/DESIGN.md`.

## Contact

Found a bug? Open an issue here with the plugin version, your MPC model and MPC OS version.
Anything else: [support@greasy.wtf](mailto:support@greasy.wtf). New releases and announcements:
[Discord](https://greasy.wtf/discord). Made something with it? We love being tagged:
[X @GreasyCratez](https://x.com/GreasyCratez) · [Instagram @greasy.wtf](https://instagram.com/greasy.wtf),
or post it in #show-and-tell on [Discord](https://greasy.wtf/discord).
All GreasyCratez plugins: [greasy.wtf/cratez](https://greasy.wtf/cratez) and [mpcplug.com](https://mpcplug.com).
The plugins are free. [Leave a tip](https://ko-fi.com/greazy).

## Licence

MIT licence. Copyright (c) 2026 GreasyCratez. No third-party code and no third-party presets. Barlow Semi Condensed and Silkscreen (OFL) are used for the skin art (licences in tools/fonts). The white Greasy.wtf mark uses the supplied artwork. Not connected with the makers of any other
visualizer.

## Changes

* **0.3.0** (2026-12-13): 19 visuals in five styles (Trips, Signal, Shapes, Motion, Studio); new Aurora, Strata and Iris; your own .milk files in named or nested folders; five new programs after the old twenty.
* **0.2.1** (2026-12-12): the page moves (a lamp grid fed by the same drawing as full screen); six more pictures (Halo, Plasma, Rain, Coil, Bloom, Warp).
* **0.2.0** (2026-12-12): the left window of the page is the visualizer.
* **0.1.1** (2026-12-12): Skin: a late-90s desktop music player look.
* **0.1.0** (2026-12-12): First build.
