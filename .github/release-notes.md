DUI with more for aircraft, units you keep an eye on, and measuring. Based on [fmdostoyevskiy's DUI](https://github.com/fmdostoyevskiy/dui), not an official release of it.

## New in v1.0-karolcha.7
- **A SOUNDS tab on the options page.** Pick what each of 39 events plays: the enemy aircraft alarm, the bell, the binoculars, losses, zones, the match. A click on a sound opens a grid of all of them: the game's are green, yours blue. For your own sounds, put .wav files into the folder `sounds` beside `dui.dll` and open the tab; no restart needed.

  <img width="812" alt="The SOUNDS tab: a row for each event with its sound and a PLAY button" src="https://raw.githubusercontent.com/Karolcha100/DUI-karolcha-edition/v1.0-karolcha.7/docs/screenshots/15-sounds.png" />

  *The SOUNDS tab. Blue: sounds from the folder `sounds`. Green: the game's. PLAY lets you hear the chosen one.*
- **New default sounds** for the enemy aircraft alarm, the bell and the binoculars, so you can tell them apart by ear. They were made for this edition and come in the folder `sounds`; copy it beside `dui.dll` too. If a file is missing, the game's alarm plays instead. If you keep your old `dui.ini`, your sounds stay as they were; the new ones can be picked in the SOUNDS tab.
- **Artillery and bombing markers can be read from afar.** Their text is larger and shrinks less as you zoom out, smoothly (BATTLEFIELD has the size of each and how much it grows with distance), stands on a dark plate instead of a gray one, and the red X and the ring's band keep a least size too.

  <img width="1000" alt="Before: pale rings and text on light gray plates" src="https://raw.githubusercontent.com/Karolcha100/DUI-karolcha-edition/v1.0-karolcha.7/docs/screenshots/12-markers-before.png" />

  *Before: two mortar salvos and a Tornado's bombing run. The text stands on light gray plates, and the rings are pale.*

  <img width="1000" alt="Now: deep blue rings and white text on dark plates" src="https://raw.githubusercontent.com/Karolcha100/DUI-karolcha-edition/v1.0-karolcha.7/docs/screenshots/13-markers-after.png" />

  *Now, the same place: dark plates, larger text, and rings and a red X in their true colours.*
- **A COLORS tab on the options page.** Pick the colour of each kind of order, target squares, bought units, flight paths, bombing markers, artillery rings, the line of sight grid and the ruler. It shows at once, and RESET brings the default back. Any other colour can be written in `dui.ini`, under `[colors]`.

  <img width="796" alt="The COLORS tab: a field of colours and a RESET button for each kind of order" src="https://raw.githubusercontent.com/Karolcha100/DUI-karolcha-edition/v1.0-karolcha.7/docs/screenshots/14-colors.png" />

  *The COLORS tab. The box on the left is the colour in use, the white frame marks it in the palette. RESET lights up where the colour is not the default; the three lit here have become the defaults since.*
- **New default colours** for three orders: fast move is dark blue, reverse a brighter violet, attack-move amber. They also show if you keep your old `dui.ini`.
- **Helicopters' Shift orders in the air.** The white dashes go on past the current move, through each queued order, fainter and with their own arrowheads.
- **Colours on the ground are close to what they should be.** Violet is violet and blue is blue; before, both came out nearly white. Lines also cover the ground better. Switch: COLORS, "True colours on the ground".

Earlier versions are in the [changelog](https://github.com/Karolcha100/DUI-karolcha-edition/blob/main/CHANGELOG.md).

## New compared with the original
- Red X with a countdown where your side's planes will bomb, flight paths of your planes and helicopters, and a warning for enemy planes
- Bell and binoculars beside the unit panel: alerts when that unit is attacked or sees an enemy, with banners that stack up
- A red square around the enemies your selected units are firing at
- Order lines that stay readable from a high camera, whole with many units, and on the road on long drives; landing helicopters show a circle instead of a stray line
- Arrows for bought units that have not arrived yet
- Distance ruler (DIST) and line of sight layers that stay on without Alt
- An options page with larger text, scrolling and sliders
- Your choice of colours and sounds, on tabs of their own
- Names and size of status tiles, violet reverse orders, choice of the tabs open at the start

The full list is in [CHANGES.md](https://github.com/Karolcha100/DUI-karolcha-edition/blob/main/CHANGES.md).

**Testing so far:** a handful of matches on Linux (Proton), two of them online, one with a player without the mod and one with a player using the original DUI. Those two were played with earlier versions of this edition (the second with `.6`). Both stayed in sync, and the replay of the second gave the same simulation at all 144 moments compared. Never run on native Windows.

[How to use it](https://github.com/Karolcha100/DUI-karolcha-edition/blob/main/GUIDE.md)

## Installation and configuration
1. Download the latest version of `dui.zip`.
2. Copy all the files in the archive (`version.dll`, `dui.dll`, `dui.ini` and the folder `sounds`) into your game's installation folder. To update, repeat the process overwriting the existing files. To uninstall, delete the files.
3. Due to legal restrictions, I am not allowed to redistribute the game's font with this mod. A placeholder (Noto) is used by default. If you want the mod's fonts to match the game's, also download the Bombardier font from [this link](https://www.dafont.com/bombardier.font) and place BOMBARD_.ttf alongside the other files.
4. All the features are configurable and can be enabled/disabled at will on the mod's settings page: open the game's options menu (from the main menu, or with Escape in battle) and click the **DOSTOYEVSKY UI** tab in the top right corner. Some changes only apply after restarting the game; the page marks those. Nearly everything is on by default. The exceptions are the minimap compass and the match start and end rows in the event log. Edit to your liking.
5. **Only for Linux (Steam + Proton):** after copying the files, open Wargame: Red Dragon > Properties > Launch Options in Steam and enter the line below. The mod does not load without it.

```
WINEDLLOVERRIDES="version=n,b" %command%
```

`dui.map` is only for reading crash reports. You don't need to download it.
