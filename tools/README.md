# Tools

Python tools need Pillow and numpy (`pip install -r requirements.txt`).
Scripts that read the PC game take its folder (the one with `data/`, or
`www/data/` for some releases).

## Build and install

Follow the [build guide](../docs/building.md) for the release configuration.
Use the packaging tool with a complete release ZIP. The deployment and
market scripts need a development folder with loose game files.


| Script | Purpose |
| --- | --- |
| `build_deploy.sh` | Build the EBOOT and install it into a game folder (PPSSPP by default) |
| `build_market.sh` | Build a compressed folder, defaulting to the source name plus `_MARKET` |
| `build_psp_test.sh` | Build a release-compatible test EBOOT with the HUD and the diagnostic log |
| `package_release.py` | Combine a fresh EBOOT and LED module with XMB media and the asset pack from a local release ZIP |
| `pack_market_assets.py` | Compress assets for the release; leaves out files the EBOOT never loads |
| `check_eboot_imports.py` | Refuse EBOOTs that import PSP kernel libraries (black screen on hardware) |
| `assets_patch.txt` | Assets `build_deploy.sh` copies from the local `assets/` |

## Maintaining an installed game folder

| Script | Purpose |
| --- | --- |
| `refresh_vm_text.py` | Update outdated message text and sounds in installed map scripts |
| `update_window_styles_v174.py` | Give messages and choices their original background and position |
| `fix_doorway_gradient_priority.py` | Doorway shading fix for converted maps |
| `pack_audio.py` | Compress the folder's audio losslessly (NAUD: prediction + Rice coding, mono, volume aliases), about 4.6x smaller |
| `restore_sprite_refs.py` | Give installed event scripts compiled without sprite references (Map055) one sprite per page again, from the PC data |
| `build_asset_pack.py` | Write `assets/assets.pak`, every asset the EBOOT loads in one file (one open instead of one per file) |
| `level_audio.py` | Even out the loudness of music and sound effects through each NAUD file's gain (the samples are not touched) |
| `widen_pictures.py` | Widen the opening warning and author cards from 408 to 480 pixels, and the worm's game-over card back from stretched to its shape plus sides (filled from their own texture), so they cover the PSP screen |
| `runtime_assets.py` | List or move asset files the EBOOT never loads |
| `prepare_test_data.py` | Write the converter manifests the full test run reads |

`build_deploy.sh` runs the first three when it finds the PC game data, and
`pack_audio.py` and `level_audio.py` every time (converted sounds are
skipped, and levels already set are left as they are).

## Converting the PC game

The assets were built up release by release; the version in a script's name
is the port version that introduced it, and running them in that order
reproduces `assets/`. Later scripts reuse `prepare_world_v060.py`.

| Script | Produces |
| --- | --- |
| `prepare_intro_v006.py`, `prepare_intro_v007.py` | Title-era music, A1 veil and a few sounds (their opening images are no longer used) |
| `prepare_audio_v051.py`, `prepare_parity_v056.py` | Water, splash and bone sounds, A1 and fog overlays |
| `prepare_world_v060.py` | Maps, tile and event atlases, script bytecode, pictures, player atlas, font |
| `prepare_ui_v060.py` | Menus, icons, title music and menu sounds |
| `prepare_vm_v060.py` | Script bytecode and picture table only (fast rebuild) |
| `prepare_font_v083.py` | Font pages with the original Latin font |
| `prepare_exact_audio_v*.py` | Sounds at the exact volume/pitch of each event, for the maps of that version |
| `prepare_portraits_v132.py` | Dialogue portraits |
| `prepare_stage_v*.py` | Maps added in that version (each imports its exact-audio script) |
| `prepare_arena_door_v147.py` | Map069 door passage data |
| `prepare_russian_v177.py`, `pack_russian_v177.py` | Russian dictionary and Cyrillic glyphs (`ru_*.json`, `ru_translation.tsv`); `NARAKU_RU_FONT` draws the letters with another font (the Russian fan translation's Palatino Linotype) |
| `half_char_atlases.py` | Player atlases at the size they are drawn (`*_half.rgba8888`) |
| `walk_sheets_2d.py` | Walking frames for the nun and the church knights on Map128/138 |
| `event_marker_ru.py` | Map092's Russian "Event" marker redrawn at 1:1 screen pixels (drawn full size in Russian) |
| `prepare_title.py` | Apply the local title card to plain and compressed language textures |
| `russian_art.py` | Russian lettering in pictures, tiles and sprites from the Russian fan translation of the PC game |
| `decrypt_mz.py`, `png_to_psp.py` | Decrypt an RPG Maker MZ image; convert a PNG to a raw PSP texture |

`verify_parity_v056.py`, `verify_parity_v060.py` and `verify_v079.py` print
the original game's values that the port reproduces, as a manual check.

Superseded converters (`prepare_world_v010`-`v051`, the 0.0.x Map001 and
event scripts, older parity checks) were removed; they remain in the git
history.
