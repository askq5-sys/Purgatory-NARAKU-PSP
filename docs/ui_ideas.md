# UI ideas (planned)

Ideas agreed on with the tester on 2026-12-10, to be done one by one. None
of them is in the original game; each gets a switch in Options so the
original look stays available. All must keep 60 FPS on a PSP-1000.

## In the spirit of the game

1. **Heart monitor in the pause menu.** A thin ECG line runs along the
   bottom; calm on ordinary maps, faster after a chase or near danger.
   Optionally a quiet beep (the game has an "Electrocardiogram" SE).
2. **Blood creeping in at the screen edges during a chase.** A dark-red
   vignette spreads from the corners while being chased and fades after
   escaping. One translucent texture, nearly free.
3. **CRT interference on map transitions.** A couple of lines of snow and a
   1-2 frame picture shift, as if the signal slipped (the save-deletion
   message already switches off like a CRT).
4. **Saving as a diary entry.** On saving, the slot briefly shows a
   handwritten line ("Map036, 2:14:07") whose ink then runs.

## Convenience

5. **"Writing to the Memory Stick" icon** in a corner while a save is being
   written, so the console is not switched off then (usual on the PSP).
6. **Clock and battery in the pause menu.** Battery percent and play time,
   from the system (scePower), any firmware.
7. **Button hints at the bottom of menus** ("X choose  O back") with the
   button icons of Options > Controls, following the player's own mapping.

## Small touches

8. **Message window unfolding** from the bottom in about 0.15 s instead of
   appearing at once.
9. **Message window shaking** on screams and sharp lines (where the
   original shakes the screen), so the text flinches too.
10. **Pause screen dimming and blurring the game** behind the menu (40 %
    brightness and a light blur; cheap on the GE).

First choice: 1, 2, 5 and 8.

## Done

- 1: in the item menu, a faint red trace behind the list (runtime/screen_fx.inc).
- 2: during the "Enemy" music (bgm_exact_1000, the chases).
- 5: the save list shows the icon while writing and the new save for a
  moment before it closes (also most of 4).
- 8: the message window already opens over 8 frames (vm_text.inc).
- 3: lines of interference for 8 frames as a new map fades in.
- 6: clock and battery at the top of Options, Controls and the save list.
- 7: Confirm / Cancel hints at the bottom of Options and Controls.
- 9: the message window moves with a screen shake (60 % of it).
- 10: the game behind the item menu at about 40 % instead of 75 %.
- 1, 2, 3, 9 and 10 follow Options > Screen effects; the highlight of the
  Options and Controls rows is blood red.

## Where to look for references

- Game UI Database, https://www.gameuidatabase.com/ : screenshots and
  videos of menus, pause and game-over screens, filterable by screen type,
  genre and style.
- Interface In Game, https://interfaceingame.com/ : screenshots and clips of
  game interfaces by genre and theme.
