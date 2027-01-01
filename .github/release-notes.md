DUI with more for aircraft, units you keep an eye on, and measuring. Based on [fmdostoyevskiy's DUI](https://github.com/fmdostoyevskiy/dui), not an official release of it.

## New in v1.0-karolcha.8
- **The options page is sorted anew.** The tabs stand in a column on the left: START with the main switches, then PANELS, LABELS, SIGHT, ORDERS, STRIKES, ALERTS and LOG, each about one thing. COLORS and SOUNDS are as they were, and so are the names in `dui.ini`.

  <img width="800" alt="The START tab: eight main switches, and size and font" src="https://raw.githubusercontent.com/Karolcha100/DUI-karolcha-edition/v1.0-karolcha.8/docs/screenshots/10-options.png" />

  *START. A click on a name opens the tab with the rest of its settings.*
- **RESET THIS TAB** on the options page puts a tab back to what the mod comes with, after a second click. A yellow dot marks each setting that differs. ALERTS also has the sound of each alert.

  <img width="800" alt="The ALERTS tab: switch, banner time and sound of each alert" src="https://raw.githubusercontent.com/Karolcha100/DUI-karolcha-edition/v1.0-karolcha.8/docs/screenshots/16-alerts.png" />

  *ALERTS. Everything about an alert is in one place, its sound included.*
- **No more restarts for settings.** Every switch on the options page works at once, also the original features: unit panel, right-side rail, labels, tabs, event log, line of sight, orders, font. Only objective names wait for the next match.
- **Line of sight out to 3500 m for every unit.** The picture used to end where the unit itself can spot an enemy, which for a Supercobra is well short of that, and nothing said so. Now it goes on, and a ring, "Spotting range", marks that distance. Switch: SIGHT, "Past the unit's spotting range".
- **Fixed: while a unit moves, line of sight could be shown unfinished,** with parts of the hidden ground missing.
- **Switches for additions that had none:** the ruler (PANELS), the bell and the binoculars (ALERTS), and line of sight with several units selected (SIGHT; off, it follows the mouse as in the original).
- **A self-test.** SELF-TEST in the title bar of the options page tries every feature by itself during a battle against bots or a replay, in a minute and a half, and lists what did not work on the screen and in `dui.log`.
- **Fixed: line of sight slow and coarse until the game was restarted.** One bad comparison with the game's own answers switched the fast way off for the whole session. Now it rests a few seconds and comes back.
- **The log of the game's last run is kept** as `dui-previous.log`.

Earlier versions are in the [changelog](https://github.com/Karolcha100/DUI-karolcha-edition/blob/main/CHANGELOG.md).

## New compared with the original
- Red X with a countdown where your side's planes will bomb, flight paths of your planes and helicopters, and a warning for enemy planes
- Bell and binoculars beside the unit panel: alerts when that unit is attacked or sees an enemy, with banners that stack up
- A red square around the enemies your selected units are firing at
- Order lines that stay readable from a high camera, whole with many units, and on the road on long drives; landing helicopters show a circle instead of a stray line
- Arrows for bought units that have not arrived yet
- Distance ruler (DIST) and line of sight layers that stay on without Alt
- Line of sight that follows a moving unit in full detail, out to 3500 m for every unit
- An options page in ten tabs, where every switch works at once, with a self-test
- Your choice of colours and sounds, on tabs of their own
- Names and size of status tiles, violet reverse orders, choice of the tabs open at the start

The full list is in [CHANGES.md](https://github.com/Karolcha100/DUI-karolcha-edition/blob/main/CHANGES.md).

**Testing so far:** a handful of matches on Linux (Proton), two of them online, one with a player without the mod and one with a player using the original DUI. Those two were played with earlier versions of this edition (the second with `.6`). This version passed its self-test in a battle against bots, 113 steps without a problem. Both stayed in sync, and the replay of the second gave the same simulation at all 144 moments compared. Never run on native Windows.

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
