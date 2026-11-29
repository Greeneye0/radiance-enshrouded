# Radiance: fix before the next release

From the key audit of 2026-11-29 (the owner's rule: a mod key acts only where it belongs, and is kept from the game
only where it acts). The owner asked for these to be addressed before Radiance's next release. Nothing here is fixed
yet. Line numbers are from `src/menu.h` that day; check them again. Delete this file once every item is done or
decided against.

The background: a Nexus report that Ctrl (dodge) + D did not work while playing, because the map mod kept its Ctrl+D
from the game on the play screen too. Item 1 is the same kind of bug here.

## Confirmed in the code

1. **The controller's D-pad Left is kept from the game whenever LB is held, on every screen.** `PadFilter` (about line
   120) applies `PadHideMask(openPad...) | PadHideMask(togglePad...)` with no look at the screen, the menu, focus or
   whether the menu is even available; the filter is installed unconditionally (about 768). The menu can only open
   while playing (`Open()` needs `Playing()`, about 570). In the inventory, the map, crafting and the pause menu,
   LB + Left is dead for the game.
2. **F8 pressed while Shift (sprint) is held opens the menu and does not toggle the light.** Exact modifier matching
   (`input_binds.h` line 281) with the two chords `F8` and `Shift+F8` (about 621-629).
3. **Shift+F8 can toggle the light as well as opening the menu.** Let Shift go before F8 (or press it after) and the
   plain F8 chord sees a fresh press (`toggleDown && !toggleWas && (playing || open)`, about 623).

## Latent (not with the shipped defaults)

4. A controller chord set for ToggleLight would be kept from the game on every screen, by the same line 120.
5. A `Menu*` action rebound to a keyboard key is not kept from the game: `MenuUp=W` would walk too.

## Check in game

6. Do F8 and Shift+F8 fire while typing in the game's chat? `Playing()` (about 81-84) does not know the chat.
7. What LB + D-pad Left does in the game's own controller layout during play.
8. With the panel open, click and scroll: no attack, no hotbar change. (Both the raw input and the window messages
   are dropped in the code; the map mod learned the same day that the game listens to both.)

## Also in this folder, from the same day

`src/main.cpp` has uncommitted changes made by the map mod's session on 2026-11-29: room lights asked for by the map
can now be seen from any distance (`kLightFadeStart`, `Look.reach`, the asker's `FillShare.pad`), up to 128 of them
(`kMaxFill`, the shared block renamed `Local\GreeneyeFillLights.v2`, kept set `radiance.fill.2`). The map mod's live
view needs these. They sit in the same file as another session's unfinished work.

## Shared with every mod (common/input_binds.h, copied into src)

- `ChordHeld` (line 281) matches modifiers exactly.
- `KeyDown` (line 477) knows the mods' own text boxes only, not the game's chat.
- Line 455 writes `L"Local\GreeneyeTyping.%lu"` with one backslash. Every mod's copy has the same slip, so they agree
  with each other. Correct all copies together or none.
