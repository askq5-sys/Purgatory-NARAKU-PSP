# Purgatory -NARAKU- PSP

An unofficial PSP homebrew port of Purgatory -NARAKU-.

## Latest release - [1.7.16](https://github.com/askq5-sys/Purgatory-NARAKU-PSP/releases/tag/v1.7.16)

Download **NARAKU_PSP_1.7.16.zip** from the release assets. Copy the
`NARAKU` folder to `PSP/GAME/`. When updating, back up your saves first.
Keep `saveXX.bin` and `config.bin` and replace the game files, including
the entire `assets` subfolder.

The port implements Enri's and Will's stories, the ending routes,
secret-route events, and bonus areas. The developer has completed
the available routes during testing; broader hardware and regression
testing is still needed.

This is a test release. Implemented content should not be interpreted
as a guarantee that every branch is free of bugs.

## Features

- Enri and Will, with character-aware save-slot previews.
- Dialogue, choices, scripted movement, chases and puzzles.
- Inventory, key items, notes, save/load and settings menus.
- Normal, dimmed and transparent message windows.
- Original music and sound effects.
- English, Japanese, Simplified Chinese and Traditional Chinese.
- An additional unofficial Russian translation.
- Save-file deletion with confirmation in all five languages.
- Settings values aligned to a shared right edge.
- Compressed market build for smaller texture and audio assets.

## Changes in 1.7.16

- Updated the title screen, PSP menu artwork and save previews.
- Added confirmation for overwrites and individual slot deletion with Triangle.
- Added analog calibration, dead zone settings and optional screen effects.
- Adjusted the Map032 pursuit and updated Russian dialogue and artwork.

[Release notes and build details](docs/releases/1.7.16.md)

## Changes in 1.7.15

- Smooth on a real PSP-1000: maps run at 60 FPS, loading is several times
  faster (all assets in one archive), and the game keeps working after the
  PSP sleeps.
- Even loudness for music and sounds; no crackling sound effects and no
  stutter of menu sounds.
- Options > Controls: choose the buttons for every action, the analog
  stick, Always Dash; the controls sign opens it.
- New option: Debug mode (log, perf HUD, screenshots).
- Save and load lists drawn like the original; the opening cards and the
  worm's game-over picture fill the 16:9 screen.
- Russian: digits and punctuation on the line, item names in lower case
  inside sentences.

## Changes in 1.7.14

- Dialogue no longer stutters when a new line or portrait appears.
- Audio files are about four times smaller and sound the same.
- Gray-tinted scenes are faster again; the save menu no longer rereads the slots.

## Changes in 1.7.13

- Fixed outdated English text in a few scenes (green key, Cleaver/Axe
  choice, broken lines); the Map055 levers use their original sounds.
- Gray-tinted scenes take less time per frame.
- The `assets` folder is about 200 MB smaller; unused code was removed.

## Changes in 1.7.12

- Removed a debug log that wrote to the memory stick during Map012 scenes.
- The game runs the PSP CPU at 333 MHz.
- Maps draw only the tiles around the screen.

## Changes in 1.7.11

- Fixed the black screen on real PSP hardware: the EBOOT no longer links
  PSP kernel libraries, which only emulators accept.
- Fixed Enri's head looking transparent when walking past dark doorways.
- Fixed an out-of-bounds read in transfer handling.
- Restored the XMB icon, background and music.

Real PSP testing is still pending; reports are welcome.

## Changes in 1.7.9-1.7.10

- Fixed a startup crash under PPSSPP JIT/IR by making the laser-trail
  reset independent of `memset`'s return value. The updated build was
  tested under both OpenGL and Vulkan.
- Shortened and faded the repeated wet-floor and blood-puddle step sound
  to reduce overlapping audio work on slower devices.
- Batched Map013 tile rendering, reducing tile draw submissions from
  about 518 to about 36 for a full map pass while preserving order and
  filtering.
- Reduced the wait after the axe pickup from 60 frames to 12.

The Russian translation is ready for tester review.
Its wording and layout have not undergone a complete Russian playthrough.

## Controls

| Button | Action |
| --- | --- |
| D-pad, analog stick | Move |
| X | Confirm / interact / examine |
| O | Open menu / cancel |
| R | Dash |

These are the defaults. In Options > Controls, Confirm on an action makes
its button blink until the new button is pressed (a face button, L, R,
SELECT or START; L and R stop turning pages in the inventory and the save
list when Confirm or Cancel / Menu uses them); left and right step through the
buttons as well. Always Dash is set there too: while it is on, Dash has no
button and its button is free for the others. Movement chooses the d-pad
and the analog stick, the d-pad only or the stick only; the four
directions that do not move can then be given to an action. The controls
sign in the second room asks whether to open these settings instead of
showing a picture of the default buttons (the same picture is left out
of Map114's series of cards).

Options > Debug mode turns on the perf HUD, the diagnostic log
(`naraku_log.txt` in the game folder, the run before kept as
`naraku_log_prev.txt`) and screenshots with L + R (`shot_NNN.bmp`). It is
off in release builds and on in test builds (`tools/build_psp_test.sh`)
until the option is changed.

## Rebuilding the 1.7.16 package

Check out tag `v1.7.16` for the release source. The PSP job in
`.github/workflows/host.yml` builds the executable and LED module.
For the original game data and XMB media, use your local 1.7.16 archive.
From a current checkout containing the packaging tool, run

```bash
python3 tools/package_release.py build NARAKU_PSP_1.7.16.zip rebuilt.zip
```

The build directory must contain `EBOOT.PBP` and `naraku_led.prx`.
This command preserves the newly built program and its metadata. It reuses
the release media and asset pack without importing saves or configuration.
A different SDK, build date or Git revision can change the executable bytes.

## Installation and builds

The repository holds the runtime source and build tools, not the game data.
`assets/` (converted game data), `original/` (files from the PC game) and
`xmb/` (`ICON0.PNG`, `PIC1.PNG`, `SND0.AT3` for the PSP menu) are kept
locally and are not committed. Install Python dependencies with
`python3 -m pip install -r requirements.txt`. Russian art conversion also
uses `opencv-python-headless`. Building requires the
[pspdev](https://github.com/pspdev/pspdev) SDK.

Place a 480×272 menu image in `xmb/TITLE.PNG` to override all languages
during deployment and market packaging. Without it, existing title textures
are preserved. Use a 144×80 icon and a 480×272 background for the PSP menu.
The market folder includes the LED module alongside the EBOOT.

Build and install into an existing game folder. Pass its path explicitly on
WSL or set `NARAKU_GAME`. The default is `$HOME/Documents/PPSSPP/PSP/GAME/NARAKU`.
The market folder defaults to the source path with `_MARKET` appended.

```bash
./tools/build_deploy.sh [GAME_DIR]
```

Assets from `tools/assets_patch.txt` are copied from the local `assets/`
folder when present; otherwise the copies already installed in the game
folder are kept. To apply the doorway shading fix to the installed maps and
refresh outdated script text (`tools/refresh_vm_text.py`), point the script
at the PC game's `data` folder:

```bash
NARAKU_ORIGINAL_DATA=/path/to/pc-game/data ./tools/build_deploy.sh
```

Build the compressed market folder after that:

```bash
./tools/build_market.sh [SOURCE_GAME_DIR] [DEST_GAME_DIR]
```

For measurements on a PSP, build with `NARAKU_PERF_HUD=ON tools/build_deploy.sh`
(or `-DNARAKU_PERF_HUD=ON`): the top line shows FPS, the work time per frame
(average/worst over one second; above 16.7 ms the game drops below 60 FPS) and
the heap in use / the most the heap has grown to. Without the option the
EBOOT is unchanged. The build scripts pass every option explicitly, so a value
left in the CMake cache never reaches a normal or release build.

For testing on a PSP, `tools/build_psp_test.sh [OUTPUT_DIR]` builds the release
configuration with the HUD and `NARAKU_DIAG_LOG`: it reads the release assets,
so only `EBOOT.PBP` in the installed `NARAKU` folder is replaced. The game
then writes `naraku_log.txt` next to the EBOOT (the previous run's log is kept
as `naraku_log_prev.txt`): firmware, clocks and memory at startup, every
startup step, the HUD values once a second, each slow frame split into CPU,
GE and memory stick time, files the game opens and how long that takes, map
loads, pictures read, and lost sound effects. With `NARAKU_HUD=OFF` the counter
is measured and logged but not drawn, so frames cost what they cost in the
release.

`NARAKU_SWIZZLE_TEXTURES=ON` (environment or `-D`) stores the map tile atlases, event sprite
atlases, character atlases, A1 veil, fog and parallax in the GE block
("swizzled") layout, which the PSP samples faster. The pictures on screen are
identical; a wrong layout would show as scrambled textures, also in PPSSPP.
On a PSP-1000 this made map frames about three times faster (the diagnostic
log measured 40-60 ms of GE time per frame without it, 10-17 ms with it), so
the build scripts turn it on; `NARAKU_SWIZZLE_TEXTURES=OFF` builds the plain
layout.

`NARAKU_HALF_TILES=ON` keeps the map tile atlases at the 24-pixel size the
tiles are drawn at. Tiles are 48 pixels in the atlases and drawn at half size
with nearest filtering, so the GE shows one texel of each 2x2 block and reads
four times the data it shows. At startup the game draws a small test pattern
to find which texel of the block the GE takes, and builds each map's atlas
from exactly those texels (`runtime/tile_half.h`), so a still picture is
unchanged. Tiles drawn smoothed (LINEAR, on maps 32-45) keep the average of
each 2x2 block, which is what the smoothing showed at half size. Only
`tools/build_psp_test.sh` turns it on so far.

`NARAKU_PALETTE_FOG=ON` keeps the fog overlay as one byte per texel and a
CLUT: it has only 237 colours, so nothing is lost, and the GE reads a
quarter of the data on every fogged frame (it looks colours up before
filtering). A fog with more than 256 colours stays RGBA.

Audio is stored as NAUD files (`runtime/naraku_audio.h`), compressed without
loss: each block is predicted from the previous samples and the prediction
errors are Rice coded (as in FLAC), mono where both channels are equal, and
quieter copies as a gain on the louder one. `build_deploy.sh` converts a game
folder's `.pcm` audio (330 MB to 72 MB); the EBOOT still plays `.pcm` files
that have no `.nau`.

The original tracks were mastered at very different levels (the quietest
music about 25 dB below the loudest; the title theme seemed silent on a PSP
speaker). `tools/level_audio.py`, which `build_deploy.sh` runs after the
conversion, measures each file's loudness (EBU R128 style) and sets the gain
in its header: music to -20 LUFS (8 dB more for music that is all bass,
which the ear hears much quieter), sound effects half way to -16 LUFS so
quiet ones such as footsteps stay quieter, never above -1 dBFS. Only the header
changes; volume copies keep their step relative to their file. For an
installed game folder:

```bash
python3 tools/level_audio.py GAME_DIR/assets
```

The content warning and author cards that open a new game were drawn for
the PC's 4:3 screen and left black bars on the PSP. `tools/widen_pictures.py`
(also run by `build_deploy.sh`) fills 36 pixels on each side from the
pictures' own texture, patch by patch, leaving the original untouched in
the middle; the EBOOT places a picture widened to 480 pixels so its middle
stays where it was. The game-over cards, squeezed from 4:3 into the whole
screen, get their shape back and are widened the same way, as are the
ending pictures (the demonic ending and ending 5's portraits).
`tools/bleed_picture_alpha.py` gives the see-through texels of the
pictures the colour of their edge (portraits had a white outline once
scaled), and `tools/bold_marker_sprites.py` thickens the "Save"/"Event"
markers, which looked faint at half size.

Music streams from the memory stick in 32 KB pieces and plays in 186 ms
buffers, so a moment when the stick is busy no longer leaves a gap, and a
track whose file stops reading (open files fail after the PSP sleeps) is
opened again and continues where it was.

Assets are read from one archive, `assets/assets.pak`, when the folder has
one. Opening a file in the assets folder of a memory stick costs 10-50 ms
(about 80 ms for a name that is not there), and a playthrough opened about
870 files: map changes, pictures and the first play of every sound waited
for it. The EBOOT opens the pack once and reads each file from it with a
seek (`runtime/asset_pack.h`); files the pack does not hold still come from
the folder. `build_deploy.sh` rebuilds it every time and `build_market.sh`
ships only the pack. After changing an asset by hand, rebuild it:

```bash
python3 tools/build_asset_pack.py GAME_DIR/assets
```

The market folder only gets the files the EBOOT loads. Game folders updated
from older releases still hold about 200 MB of such leftovers (pre-rendered
dialog pages, the old opening); list them, or move them out, with

```bash
python3 tools/runtime_assets.py GAME_DIR/assets [--move-to DIR]
```

Both scripts stop if the EBOOT imports PSP kernel libraries
(`tools/check_eboot_imports.py`): such an EBOOT runs in PPSSPP but shows a
black screen on a real PSP.

In 1.7.17 the game finds its files next to the launched EBOOT. On PSP put
the game folder under `PSP/GAME/`. In PPSSPP extract the complete ZIP to
a writable folder and launch its EBOOT. Update in place to keep saves,
or copy saveXX.bin, progress.bin and config.bin to the new folder.
Keep the EBOOT, naraku_led.prx and compressed
`assets` folder together. Restart the game after updating and load an
in-game save. Avoid emulator savestates created with an older executable.

Select Russian through Settings → Language → Русский.

## Repository layout

| Path | Contents |
| --- | --- |
| `main.c` | Settings, shared state and the main loop |
| `runtime/*.inc` | Runtime modules included by `main.c` (see below) |
| `runtime/*.h` | Self-contained helpers (routes, animation, puzzles) |
| `tools/` | Build, install and conversion scripts, see `tools/README.md` |
| `tests/` | Quick checks (`run_host_checks.sh`) and full checks with game data (`run_all_checks.sh`), see `tests/README.md` |
| `docs/releases/` | Release notes |

### Runtime modules

The game is compiled as one C file: `main.c` includes the modules below in
this order, so they share its `static` state and must stay in that order.
Tests read the combined source through `tests/source_util.py`.

| Module | Contents |
| --- | --- |
| `types.inc` | Basic data types |
| `helpers.inc` | Small helpers, HOME exit callback |
| `files.inc` | Asset loading (plain and `.z`) |
| `graphics.inc` | GU setup and drawing primitives |
| `font_text.inc` | UTF-8 font, text layout, message surface |
| `input.inc` | Controller input, language |
| `audio.inc` | Music streaming, sound effects |
| `progress.inc` | Switches, variables, items, save files |
| `ui_menus.inc` | Title, item, options, save/load menus |
| `map_load.inc` | Map, event and atlas loading |
| `vm_pages.inc` | Event page selection |
| `world_draw.inc` | Camera, tiles, event sprites, pictures |
| `event_routes.inc` | Move routes, scripted actors |
| `perf_hud.inc` | Frame-time counter (`NARAKU_PERF_HUD` builds) |
| `perf_probe.h`, `diag_log.h` | HUD probes; diagnostic log (`NARAKU_DIAG_LOG` builds) |
| `world_frame.inc` | Picture animation, special rooms, frame rendering |
| `vm_text.inc` | Script VM: flashes, tints, messages, choices |
| `vm_interpreter.inc` | Script VM: commands, move routes, transfers |
| `messages.inc` | Runtime messages, screen fades |

Per-version deploy scripts and asset lists up to 1.7.8 were removed from the
tree; they remain in the git history (commit `b564dfe`).

## Bug reports

[Submit a bug report with screenshots or video](https://docs.google.com/forms/d/e/1FAIpQLSeCmy7igU36vjf8h_UQxBvWXnwr3AmQDEiRwXMiN3tbJ9G-bg/viewform)

Include the port version, language, location, steps to reproduce, expected
and actual behaviour, and whether you loaded an in-game save or savestate.
For emulator reports, include PPSSPP version, device and graphics backend.

## Validation

Host checks cover translation lookup, Cyrillic coverage, preservation of
existing dialogue/script resources, selected runtime regressions, and
compressed-asset handling. OpenGL and Vulkan startup were confirmed in
PPSSPP. Real PSP startup (fixed in 1.7.11), visual layout and complete route coverage
still require tester verification.

## Credits

Original game: Nama.
This is an unofficial fan port and is not affiliated with the original
creator. Original game assets remain the property of their respective owners.
