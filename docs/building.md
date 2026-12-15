# Building Purgatory -NARAKU- PSP

For a ready-to-play copy, follow the [installation guide](../README.md#installation).
All commands below run from the repository root in a Bash shell.

## Rebuild 1.7.17

Use the [PSPDEV SDK](https://github.com/pspdev/pspdev), CMake and Python 3.
The following settings match the [PSP job](../.github/workflows/host.yml).
Use a separate checkout for the tag if you have local edits.

```bash
git switch --detach v1.7.17
psp-cmake -S . -B build -DNARAKU_COMPRESSED_ASSETS=ON \
  -DNARAKU_PERF_HUD=ON -DNARAKU_DIAG_LOG=ON -DNARAKU_DEBUG_DEFAULT_ON=OFF \
  -DNARAKU_SWIZZLE_TEXTURES=ON -DNARAKU_HALF_TILES=ON -DNARAKU_PALETTE_FOG=ON
cmake --build build -j2
python3 tools/check_eboot_imports.py build/EBOOT.PBP
```

The build produces `EBOOT.PBP` and `naraku_led.prx`. For a complete ZIP,
place a local copy of `NARAKU_PSP_1.7.16.zip` in the working directory.
This is the media source used for 1.7.17. The complete 1.7.17 ZIP also
works as input because it contains the same media and asset pack.

```bash
python3 tools/package_release.py build NARAKU_PSP_1.7.16.zip rebuilt.zip
```

Choose an unused output filename. The tool keeps the newly built program,
metadata and LED module, copies the XMB media and `assets/assets.pak`,
and excludes saves and settings. SDK versions and timestamps can change
the resulting checksum. The [release notes](releases/1.7.17.md) identify
the original build.

## How paths work

`runtime/game_path.h` reads the directory from the launch argument.
If the launcher supplies only a filename or no path, the game checks the
working directory for local assets, then falls back to
`ms0:/PSP/GAME/NARAKU/`. The CMake option `NARAKU_GAME_DIR` changes only
that fallback. An explicit launch directory always wins, even if its pack
is damaged, so a second installation cannot supply unrelated saves.

## Working with converted assets

Use the scripts below for a development installation with loose assets.
Keep a backup before deploying. The release ZIP contains a packed archive
and cannot supply the loose input files by itself.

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
bash tools/build_deploy.sh "/path/to/game"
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
bash tools/build_market.sh "/path/to/game" "/path/to/game_MARKET"
```

## Diagnostics

The build scripts include the performance HUD and diagnostic log by default.
The release starts with debug mode off. To test on hardware, run
`bash tools/build_psp_test.sh` and copy the resulting EBOOT
into an existing game folder after backing up its executable. The test build
defaults to debug mode on. Existing settings take precedence.
Use **Options > Debug mode** to enable the HUD and log. A 60 FPS frame has
a budget of about 16.7 ms. The log next to the EBOOT includes startup
steps, CPU and GE times, memory usage, open files and audio events.

## Rendering, sound and asset storage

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
each 2x2 block, which is what the smoothing showed at half size. The release workflow and all three build scripts enable this by default.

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

Older development folders may contain unused files such as pre-rendered
dialog pages. List them first, then optionally move them to a separate folder.

```bash
python3 tools/runtime_assets.py GAME_DIR/assets
```

## Repository layout

| Path | Contents |
| --- | --- |
| `main.c` | Settings, shared state and the main loop |
| `runtime/*.inc` | Runtime modules included by `main.c` (see below) |
| `runtime/*.h` | Self-contained helpers (routes, animation, puzzles) |
| `tools/` | Build, install and conversion scripts, see [tools](../tools/README.md) |
| `tests/` | Quick checks (`run_host_checks.sh`) and full checks with game data (`run_all_checks.sh`), see [tests](../tests/README.md) |
| `docs/releases/` | Release notes |

### Runtime modules

The runtime is one translation unit. The included modules share static state.
See [main.c](../main.c) for the exact include order.
Tests read the combined source through `tests/source_util.py`.

| Module | Contents |
| --- | --- |
| `types.inc` | Basic data types |
| `helpers.inc` | Small helpers, HOME exit callback |
| `game_path.h`, `asset_pack.h` | Launch paths and packed asset lookup |
| `files.inc` | Asset loading (plain and `.z`) |
| `graphics.inc` | GU setup and drawing primitives |
| `leds.inc`, `screen_fx.inc` | Heartbeat light and optional screen effects |
| `font_text.inc` | UTF-8 font, text layout, message surface |
| `input.inc` | Controller input, language |
| `diag_shot.inc` | Debug screenshots |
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
