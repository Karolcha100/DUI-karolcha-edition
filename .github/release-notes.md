DUI with more for aircraft, units you keep an eye on, and measuring. Based on [fmdostoyevskiy's DUI](https://github.com/fmdostoyevskiy/dui), not an official release of it.

## New in v1.0-karolcha.9
- **An ARROWS tab on the options page.** It lists every kind of arrow with a sample, flight paths of planes and helicopters included. Click one, or "All arrows", and pick from samples: a line, dashes, dots, or dashes and dots, and none to three arrowheads. Below are its width and strength, the size of the arrowheads, and a border in a colour of your choice. Arrows now come with a thin border by default, and a reverse with three arrowheads.

  <img width="800" alt="The ARROWS tab: a list of arrows, each with a sample of its style" src="https://raw.githubusercontent.com/Karolcha100/DUI-karolcha-edition/v1.0-karolcha.9/docs/screenshots/18-arrows-tab.png" />

  *The ARROWS tab. A click on a sample opens the choices for that arrow.*

  <img width="977" alt="Arrows on the battlefield: a violet reverse with three arrowheads, a dashed amber attack-move, a dark blue fast move along the road" src="https://raw.githubusercontent.com/Karolcha100/DUI-karolcha-edition/v1.0-karolcha.9/docs/screenshots/19-arrows.png" />

  *The default arrows in a battle: three tanks reversing (violet), an attack-move (amber dashes), moves (light blue), a fast move by road (dark blue) and a helicopter's path (white dashes).*
- **Line of sight with several units selected says whose it is.** A yellow double ring marks that unit, as the game's own white circles are under all of them. With one stack selected, **Tab** goes to its next unit while line of sight is kept open with a double tap of Alt. Switch: SIGHT, "Ring around that unit"; its colour is on the COLORS tab.

  <img width="773" alt="Three tanks of one stack with white circles; a yellow double ring around the one whose line of sight is shown" src="https://raw.githubusercontent.com/Karolcha100/DUI-karolcha-edition/v1.0-karolcha.9/docs/screenshots/20-los-unit.png" />

  *Three tanks of one stack. The hidden ground is what the one in the yellow ring cannot see.*
- **Arrows follow the camera smoothly.** Arrowheads, circles and line widths used to change size in steps while you zoomed. Drawing many of them is cheap: in a battle with a few hundred pieces on screen it took 0.02 ms a frame.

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
- Your choice of arrow styles, colours and sounds, on tabs of their own
- Names and size of status tiles, violet reverse orders, choice of the tabs open at the start

The full list is in [CHANGES.md](https://github.com/Karolcha100/DUI-karolcha-edition/blob/main/CHANGES.md).

**Testing so far:** a handful of matches on Linux (Proton), two of them online, one with a player without the mod and one with a player using the original DUI. Those two were played with earlier versions of this edition (the second with `.6`). Version `.8` passed its self-test in a battle against bots, 113 steps without a problem; `.9` has been played against bots. Both stayed in sync, and the replay of the second gave the same simulation at all 144 moments compared. Never run on native Windows.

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
