Radiance - Player Light Source 1.3.2 for Enshrouded
===================================================

Too dark to see? Your character gives off light, so you don't have to hold a torch.
Client side only: install it on your own game. The server needs nothing.

How to use it
-------------
1. Load into a world. The light is on, with the color, brightness and reach of a Wax Torch,
   and Area light lights the ground all around you as well.
2. F8 turns the light off and on.
3. Alt+F8 opens the Radiance menu: Light, Dusk to dawn, Area light, Area light in
   flight, Brightness, Range, Height and nine colors. Use it with the mouse. Esc or Close
   when you are done.
   Controller: hold LB and press D-pad Left; D-pad Up and Down move through the menu, Left and
   Right change the setting, A flips a switch, B closes.

   Dusk to dawn: the light turns on by itself at dusk and off once it is light again, shortly
   after dawn, by the world's own clock. F8 still turns it on or off in between (for a dark
   dungeon in the daytime).
   Area light: 25 more lights in a grid about 50 m across around you, so a whole room or the
   ground around you is lit, not just the spot you stand on. It follows Brightness and Range.
   Other players see only your own light, not the area light.
   Area light in flight: off by default, so the area light rests while you glide or fly (or
   fall for more than 3 seconds) and comes back when you land. Your own light stays on, and
   flying in build mode keeps the area light. Turn it on to keep the area light in the air.
   Height: how high above you the light floats, up to 10 m. Higher lights a big room more
   evenly.

Install
-------
1. Close Enshrouded.
2. Open the game folder (Steam: right-click Enshrouded > Manage > Browse local files).
3. Copy everything from this zip into it, keeping the folders: dbgcore.dll next to
   enshrouded.exe, and the greeneye\radiance folder.
4. Start the game.

That's all, for single player, hosted games and dedicated servers alike. Nothing goes on the
server.

Vortex: "Mod Manager Download" works with Vortex's Enshrouded extension 0.4.1 or newer, which
puts the Greeneye Loader in place for you.

Linux (Steam Deck, Proton, Wine): after copying the files,
1. rename dbgcore.dll to dinput8.dll (Wine never loads the name dbgcore.dll), and
2. in Steam, right-click Enshrouded > Properties > Launch Options and enter
       WINEDLLOVERRIDES="dinput8=n,b" %command%
greeneye\linux\LINUX.txt has the full guide: Lutris, plain Wine, dedicated servers, and what
to do when another mod already uses dinput8.dll. This needs the Greeneye Loader 1.2.5 that
comes in this zip.

Multiplayer
-----------
Players who have Radiance see each other's lights, each in its owner's color, brightness and
range; the server needs nothing for that. The mods find each other with one hidden chat line when
you join a world, which players without Radiance see as one empty chat message; nothing more is
sent unless another Radiance player is there. This part has only been tested by one player so
far. ShareMyLight and ShowOtherLights in the settings file turn it off.

Settings
--------
greeneye\radiance\radiance.ini (made on the first start), each setting explained in the file. Changes apply within a
second of saving it, and the menu writes what you change into the same file.
  Enabled, Intensity, Radius   the menu's switch, Brightness and Range (1 and 45 are a Wax Torch)
  Color=255, 137, 88           any color, as red, green, blue or a web color such as #FF8958
  Height=1.3                   meters above your feet (the menu goes to 10)
  Area=true, DuskToDawn=false  the menu's Area light and Dusk to dawn switches
  AreaInFlight=false           the area light rests while you glide or fly and comes back when
                               you land; true keeps it on in the air
  Flicker, Shadows             how the light flickers, whether it casts shadows
  ToggleLight=F8               the keys; a controller button goes after a comma
  OpenMenu=Alt+F8, Pad:LB+Left
  Language=auto                the menu's language, if you want another than the game's

Uninstall
---------
Delete greeneye\radiance. If no other Greeneye mod is left, also delete dbgcore.dll and the
greeneye folder.

Troubleshooting
---------------
Please attach this file to a bug report:
  greeneye\loader.log in the game folder (the mod's lines start with "Radiance:").
No light at all? Check that dbgcore.dll sits next to enshrouded.exe, that Enabled=true is in
radiance.ini, and press F8 once.

Changes
-------
1.3.2
  - Kiln no longer warns about a clash when this mod and another Greeneye mod change the same game function: the Greeneye loader runs both. Needs Kiln 0.2.0-dev.33.15 or newer.

1.3.1
  - Optional Kiln settings are grouped into sections, with pictures for Enabled, Area light and Color.

1.3.0
  - The area light rests while you glide or fly and comes back on its own when you land. Your
    own light stays on. A fall of more than 3 seconds counts as flight; a jump does not. Flying
    in build mode keeps the area light.
  - New switch in the menu, Area light in flight (AreaInFlight in radiance.ini), off by default:
    turn it on to keep the area light on in the air.
1.2.3
  - Optional Kiln settings: Radiance's settings and keys in Kiln's own menus.
1.2.2
  - Sturdier against game updates: Radiance now looks up the game values it uses when the game
    starts, including the world's clock for Dusk to dawn, whether you are typing, and the chat
    it uses to share lights with other players.
  - If a game update changes one of them, only the part that needs it turns off (for example
    Dusk to dawn, the menu or other players' lights) and the rest keeps working.
    greeneye\loader.log says which part is off.
1.2.1
  - Works with the Enshrouded update of December 1, 2026: the menu's sliders showed a stray
    number beside their values, the color you picked had no frame, and seeing other players'
    lights had stopped. All fixed.
  - The menu key is now Alt+F8 (it was Shift+F8, which also fired when you pressed F8 while
    sprinting). An ini with the old default moves to Alt+F8 by itself; a key you picked stays.
  - F8 now works while you sprint or dodge.
  - The controller's LB + D-pad Left is only taken from the game while you play, so the game
    gets it in its own menus.
  - Radiance's keys don't act while you type in the chat or in another mod's text box.
  - A mouse button held down when the menu opens is let go properly, so your character doesn't
    keep attacking after it closes.
  - An update no longer resets your settings: radiance.ini is no longer in the download.
    Radiance writes it on its first start and keeps yours after that.
  - Comes with Greeneye Loader 1.2.5: installs with Vortex (Enshrouded extension 0.4.1 or newer)
    and runs on Linux (Steam Deck, Proton) as dinput8.dll: see greeneye\linux\LINUX.txt. Nothing
    changes on Windows.
1.2.0
  - Area light, on by default: 25 more lights in a grid around you light a whole room or the
    ground all around, the way the map's 3D view lights a room. It follows Brightness (from a
    glow at 10% to fully lit at 300%) and Range, up to 60 m.
  - Dusk to dawn: the light can turn on by itself at dusk and off once it is light again,
    shortly after dawn, by the world's own clock. Off by default. Requested by elliotzero.
  - Height slider in the menu: how high above you the light floats, up to 10 m.
  - The menu's switches show their arrow on the side you can switch to, as the game's do.
  - Comes with Greeneye Loader 1.2.4, which can also run on Linux (Steam Deck, Proton) as
    dinput8.dll: see greeneye\linux\LINUX.txt. Nothing changes on Windows.
1.1.0
  - The menu looks like the game's own dialogs: the framed window Find's search uses, the
    game's stone Close button, and slider rows laid out like the game's Settings screen.
  - Far fewer hidden chat lines: players without Radiance saw an empty chat message every 10
    seconds. Now one is sent when you join a world, and nothing more unless another Radiance
    player is there.
  - Safer on game updates: more of what the mod uses is read from the game at start; if a menu
    piece changes in an update, the menu draws its own instead.
  Reported bugs fixed:
  - Empty chat messages for players without the mod (Neocybermario).
1.0.0
  - First release.

Made by GreeneyeDS with the help of AI. MIT license (see LICENSE).
Source: https://github.com/Greeneye0/radiance-enshrouded
