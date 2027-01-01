DUI with more for aircraft, units you keep an eye on, and measuring. Based on [fmdostoyevskiy's DUI](https://github.com/fmdostoyevskiy/dui), not an official release of it.

## New in v1.0-karolcha.10
- **Smooth line of sight.** Hidden ground is now one surface with a rounded edge instead of squares. It is worked out from where you see the vehicle, not from the five places a second the game moves it to, so the edge glides along with it. One to four processor threads do the work from a copy of the map, which is made at the start of a match: in two seconds on one computer, in about half a minute on a slower one. Until then you see the grid. Smoke counts as before. There are no grid lines on it by default; SIGHT > "Grid spacing" (`[los] grid_m`) brings them back. Squads in buildings have it too: what any firing position of their block sees. It needs about 100 MB of memory.

  <img width="760" alt="The smooth line of sight follows the mouse over fields and a river" src="https://raw.githubusercontent.com/Karolcha100/DUI-karolcha-edition/v1.0-karolcha.10/docs/screenshots/21-smooth-los.gif" />

  *The line of sight from the mouse pointer, with two threads.*
- **A choice of modes**: EXACT, GRID or SMOOTH, under SIGHT > "Mode" (`[los] mode`). The page shows only the settings that work with the one you picked, and all of them change during a match. It replaces `fast`; a `dui.ini` from before keeps what it had.
- **Drawing range** (`[los] range_m`), up to 7000 m. Nobody spots ground units past 3500 m; from there on, the smooth mode shows what a clear line would reach, for weapons and for units you move up. A white circle marks where the picture ends (`end_ring`). It replaces `full_range`.
- **The ring "Spotting range"** has a width and a colour of its own, both under SIGHT (`[los] spots_width`, `[colors] los_spotting`).
- **Every ring around a unit follows the vehicle you see** instead of moving in steps ahead of it: spotting and stealth rings, weapon ranges, resupply radius, the front armor cone with its turning, and the names on them.
- **The double ring around the unit whose sight is shown** does so too. Its size and how much it grows with distance can be set under SIGHT (`[los] mark_size`, `mark_scaling`).
- **The options page shows what settings cost.** Settings that matter for the frame rate say NONE, LOW, MEDIUM or HIGH as they are set now. A bar at the top adds them up and names the largest. After a battle it also shows how long the mod's drawing on the ground took per frame. The bar is an estimate; that time is measured.

Earlier versions are in the [changelog](https://github.com/Karolcha100/DUI-karolcha-edition/blob/main/CHANGELOG.md).

## New compared with the original
- Red X with a countdown where your side's planes will bomb, flight paths of your planes and helicopters, and a warning for enemy planes
- Bell and binoculars beside the unit panel: alerts when that unit is attacked or sees an enemy, with banners that stack up
- A red square around the enemies your selected units are firing at
- Order lines that stay readable from a high camera, whole with many units, and on the road on long drives; landing helicopters show a circle instead of a stray line
- Arrows for bought units that have not arrived yet
- Distance ruler (DIST) and line of sight layers that stay on without Alt
- Smooth line of sight that glides along with a moving unit, drawn as far as you like up to 7000 m
- An options page in ten tabs, where every switch works at once, with a self-test
- Your choice of arrow styles, colours and sounds, on tabs of their own
- Names and size of status tiles, violet reverse orders, choice of the tabs open at the start

The full list is in [CHANGES.md](https://github.com/Karolcha100/DUI-karolcha-edition/blob/main/CHANGES.md).

**Testing so far:** a handful of matches on Linux (Proton) and one on Windows. Three of those on Linux were online: one with a player without the mod, one with a player using the original DUI (`.6`), and one of 27 minutes with a test build of `.10`. None of them went out of sync, and the replay of the second gave the same simulation at all 144 moments compared. The released `.10` has been played against bots on Windows, with every feature installed and no errors in the log. Online play on Windows is still untested.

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
