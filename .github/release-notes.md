DUI with more for aircraft, units you keep an eye on, and measuring. Based on [fmdostoyevskiy's DUI](https://github.com/fmdostoyevskiy/dui), not an official release of it.

## New in v1.0-karolcha.5
- **The line of sight grid keeps up with a moving unit.** It has its finest detail in every update, about 28 times a second in the last match. Before, it was a coarse one 10 times a second. A unit you select shows its whole picture almost at once.
- **Smoke shows on the grid** about a tenth of a second after it lands or clears, in tests outside the game.
- **Smoother frames with the grid on:** almost always 180 fps on the author's PC, where the version before these fixes had 120 to 150. The grid is prepared on a thread of its own, and the grid and order lines are drawn once a frame instead of twice.
- "Time per frame" is 3 ms by default again. If you update and keep your `dui.ini`, set it under BATTLEFIELD.
- New switch: BATTLEFIELD, "Fast line of sight". Off brings back the old, slower way.

Earlier versions are in the [changelog](https://github.com/Karolcha100/DUI-karolcha-edition/blob/main/CHANGELOG.md).

## New compared with the original
- Red X with a countdown where your side's planes will bomb, flight paths of your planes and helicopters, and a warning for enemy planes
- Bell and binoculars beside the unit panel: alerts when that unit is attacked or sees an enemy, with banners that stack up
- A red square around the enemies your selected units are firing at
- Order lines that stay readable from a high camera, whole with many units, and on the road on long drives; landing helicopters show a circle instead of a stray line
- Arrows for bought units that have not arrived yet
- Distance ruler (DIST) and line of sight layers that stay on without Alt
- An options page with larger text, scrolling and sliders
- Names and size of status tiles, violet reverse orders, choice of the tabs open at the start

The full list is in [CHANGES.md](https://github.com/Karolcha100/DUI-karolcha-edition/blob/main/CHANGES.md).

**Testing so far:** a handful of matches on Linux (Proton), one of them online against a player without the mod, which stayed in sync. A solo match and its replay gave the same simulation at every checked moment. Never run on native Windows, and the online match was played before the routes of bought units, the squares, the order line changes and the new line of sight grid were added.

[How to use it](https://github.com/Karolcha100/DUI-karolcha-edition/blob/main/GUIDE.md)

## Installation and configuration
1. Download the latest version of `dui.zip`.
2. Copy all the files in the archive (`version.dll`, `dui.dll`, `dui.ini`) into your game's installation folder. To update, repeat the process overwriting the existing files. To uninstall, delete the files.
3. Due to legal restrictions, I am not allowed to redistribute the game's font with this mod. A placeholder (Noto) is used by default. If you want the mod's fonts to match the game's, also download the Bombardier font from [this link](https://www.dafont.com/bombardier.font) and place BOMBARD_.ttf alongside the other files.
4. All the features are configurable and can be enabled/disabled at will on the mod's settings page: open the game's options menu (from the main menu, or with Escape in battle) and click the **DOSTOYEVSKY UI** tab in the top right corner. Some changes only apply after restarting the game; the page marks those. Nearly everything is on by default. The exceptions are the minimap compass and the match start and end rows in the event log. Edit to your liking.
5. **Only for Linux (Steam + Proton):** after copying the files, open Wargame: Red Dragon > Properties > Launch Options in Steam and enter the line below. The mod does not load without it.

```
WINEDLLOVERRIDES="version=n,b" %command%
```

`dui.map` is only for reading crash reports. You don't need to download it.
