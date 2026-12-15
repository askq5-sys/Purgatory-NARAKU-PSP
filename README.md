# Purgatory -NARAKU- PSP

An unofficial PSP homebrew port of Nama's horror adventure. Play Enri's and
Will's stories, solve puzzles, escape chases and explore alternate endings,
secret events and bonus areas.

**[Download v1.7.17](https://github.com/askq5-sys/Purgatory-NARAKU-PSP/releases/tag/v1.7.17)** - Choose `NARAKU_PSP_1.7.17.zip` under **Assets**.
The automatic source archives and CI builds lack the game data.

[Release notes](docs/releases/1.7.17.md) / [Previous versions](docs/releases/) / [Build guide](docs/building.md) / [Report a bug](#bug-reports)

## What's new in 1.7.17

The game now looks for its data, settings and saves beside the EBOOT you
launch. You can rename the game folder or keep separate installations.
If the game cannot load Enri, the error screen shows the expected asset path.

## Installation

Extract the complete ZIP. Keep these three files together in the game folder.

| File | Purpose |
| --- | --- |
| `EBOOT.PBP` | Launches the game |
| `naraku_led.prx` | Optional heartbeat light on supported PSP hardware |
| `assets/assets.pak` | Graphics, audio, maps and other game data |

**PSP** - Copy the extracted `NARAKU` folder into `PSP/GAME/` on the memory
stick. Launch the game from the Game menu on a homebrew-enabled PSP.

**PPSSPP** - Extract the folder to a writable location that PPSSPP can
access. Open its `EBOOT.PBP`. The folder can have a different name and
does not have to be under `PSP/GAME/`.

### Updating and saves

1. Close the game and back up `saveXX.bin` (each numbered slot), `progress.bin` and `config.bin` if present.
2. Replace the three game files listed above. If you use a new folder, copy your saves and settings into it beside `EBOOT.PBP`.
3. Start the new EBOOT and load an in-game save. Avoid restoring a PPSSPP save state from an older build.

### Startup troubleshooting

If you see `Could not load enri_atlas.rgba8888` on an older build, update
to 1.7.17. Enri's graphics are inside the asset pack. Check that
`assets/assets.pak` is directly under the folder containing the EBOOT
and that the pack is **97,060,800 bytes** for this release. If the file is
missing or incomplete, extract the full ZIP again. If saves disappear after
moving the game, check the previous folder for your numbered save files.

## Controls and options

| Default input | Action |
| --- | --- |
| D-pad or analog stick | Move |
| X | Confirm, interact or examine |
| O | Open the menu or cancel |
| R | Dash |
| Triangle in the save list | Delete a slot after confirmation |

Use **Options > Controls** to remap actions, calibrate the analog stick,
adjust the dead zone or enable Always Dash. Overwriting a save requires
confirmation. Slot previews show the current character.

**Options > Language** offers English, Japanese, Simplified Chinese,
Traditional Chinese and an unofficial Russian translation (Русский).
Screen effects and the heartbeat light have separate switches.

## Bug reports

[Submit a bug report with screenshots or video](https://docs.google.com/forms/d/e/1FAIpQLSeCmy7igU36vjf8h_UQxBvWXnwr3AmQDEiRwXMiN3tbJ9G-bg/viewform)

Include the game version, language, location, steps to reproduce and
what you expected. Mention the PSP model or the PPSSPP version, device
and graphics backend. For startup issues, include the folder layout.
For gameplay issues, say whether you used an in-game save or a save state.

**Options > Debug mode** lets you enable the performance display, logging
and screenshots. Logs are saved as `naraku_log.txt` and `naraku_log_prev.txt`.
With screenshots enabled, press L + R to save `shot_NNN.bmp` beside the EBOOT.

## Compatibility

Version 1.7.17 reached the title menu in PPSSPP from a renamed folder
outside `PSP/GAME/`. The test also checked a clean installation and access
to an existing save slot. Reports from physical PSP systems are welcome.

## Development

- [Build and package the game](docs/building.md)
- [Build and conversion tools](tools/README.md)
- [Tests and required data](tests/README.md)
- [PSP and host checks](https://github.com/askq5-sys/Purgatory-NARAKU-PSP/actions/workflows/host.yml)

## Credits

Original game by Nama. This unofficial fan port is independent of the
original creator. Game assets belong to their respective owners.
