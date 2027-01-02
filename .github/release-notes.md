DUI with more for aircraft, units you keep an eye on, and measuring. Based on [fmdostoyevskiy's DUI](https://github.com/fmdostoyevskiy/dui), not an official release of it.

## New in v1.0-karolcha.11
- **Ready-made settings for stronger and older computers.** START > "Ready-made settings": BEST is what the mod comes with, BALANCED works the line of sight out with less detail, and OLDER PC also draws it less often and less far, and shows orders of selected units only. Each setting can still be changed by itself.

  <img width="760" alt="The START tab: BEST, BALANCED and OLDER PC under Performance, the cost bar above" src="https://raw.githubusercontent.com/Karolcha100/DUI-karolcha-edition/v1.0-karolcha.11/docs/screenshots/23-ready-made-settings.png" />

  *The START tab. The bar at the top estimates what your settings cost.*
- **Two new settings for the smooth line of sight**, both under SIGHT: "Fine detail" (`[los] fine`), which takes some 40% off the work when off, and "Pictures a second" (`[los] pictures`, 15 to 100). In one battle, OLDER PC left the smooth line of sight with about a fifth of the processor work that BEST needed.
- **Drawing on the map.** DRAW on the rail opens a toolbox: a pen, a highlighter, five colours, width and opacity for each tool, UNDO, REDO and CLEAR. **Ctrl+Z** and **Ctrl+Shift+Z** undo and redo while the tool is on. Hold the left button and draw. The drawing stays on the ground when you put the tool away, and is gone after the match. Only you see it; nothing is sent to other players. While the tool is on, the left button does not select units; right clicks still give orders. Width and opacity are under PANELS too, the five colours under COLORS (`[rail] draw`, `[draw]`, `[colors] draw_1` to `draw_5`).

  <img width="713" alt="A drawing on the battlefield: a yellow circle and red lines around a bombing marker, a green arrow from a helicopter and a blue line from a tank" src="https://raw.githubusercontent.com/Karolcha100/DUI-karolcha-edition/v1.0-karolcha.11/docs/screenshots/22-drawing.png" />

  *A plan drawn with the highlighter (yellow) and the pen: where the bombs fall, and where the helicopter goes next.*
- **Five new sounds** to pick from on the SOUNDS tab: `aaaaaa-2sec`, `afafafaf`, `alarm-low`, `alarm-medium` and `going-up`. The default sounds stay the same.

Earlier versions are in the [changelog](https://github.com/Karolcha100/DUI-karolcha-edition/blob/main/CHANGELOG.md).

## New compared with the original
- Red X with a countdown where your side's planes will bomb, flight paths of your planes and helicopters, and a warning for enemy planes
- Bell and binoculars beside the unit panel: alerts when that unit is attacked or sees an enemy, with banners that stack up
- A red square around the enemies your selected units are firing at
- Order lines that stay readable from a high camera, whole with many units, and on the road on long drives; landing helicopters show a circle instead of a stray line
- Arrows for bought units that have not arrived yet
- Distance ruler (DIST) and line of sight layers that stay on without Alt
- Drawing on the map with a pen and a highlighter, for your eyes only
- Ready-made settings for stronger and older computers
- Smooth line of sight that glides along with a moving unit, drawn as far as you like up to 7000 m
- An options page in ten tabs, where every switch works at once, with a self-test
- Your choice of arrow styles, colours and sounds, on tabs of their own
- Names and size of status tiles, violet reverse orders, choice of the tabs open at the start

The full list is in [CHANGES.md](https://github.com/Karolcha100/DUI-karolcha-edition/blob/main/CHANGES.md).

**Testing so far:** a handful of matches on Linux (Proton) and one on Windows. Three of those on Linux were online: one with a player without the mod, one with a player using the original DUI (`.6`), and one of 27 minutes with a test build of `.10`. None of them went out of sync, and the replay of the second gave the same simulation at all 144 moments compared. The released `.10` has been played against bots on Windows, with every feature installed and no errors in the log. What is new in `.11` has been played against bots on Linux only. Online play on Windows is still untested.

[How to use it](https://github.com/Karolcha100/DUI-karolcha-edition/blob/main/GUIDE.md)

## Installation and configuration
1. Download the latest version of `dui.zip`.
2. Copy all the files in the archive (`version.dll`, `dui.dll`, `dui.ini` and the folder `sounds`) into your game's installation folder. To update, repeat the process overwriting the existing files. To uninstall, delete the files.
3. Due to legal restrictions, I am not allowed to redistribute the game's font with this mod. A placeholder (Noto) is used by default. If you want the mod's fonts to match the game's, also download the Bombardier font from [this link](https://www.dafont.com/bombardier.font) and place BOMBARD_.ttf alongside the other files.
4. All the features are configurable and can be enabled/disabled at will on the mod's settings page: open the game's options menu (from the main menu, or with Escape in battle) and click the **DOSTOYEVSKY UI** tab in the top right corner. Changes apply at once. Nearly everything is on by default. The exceptions are the minimap compass and the match start and end rows in the event log. Edit to your liking.
5. **Only for Linux (Steam + Proton):** after copying the files, open Wargame: Red Dragon > Properties > Launch Options in Steam and enter the line below. The mod does not load without it.

```
WINEDLLOVERRIDES="version=n,b" %command%
```

`dui.map` is only for reading crash reports. You don't need to download it.
