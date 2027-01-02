DUI with more for aircraft, units you keep an eye on, and measuring. Based on [fmdostoyevskiy's DUI](https://github.com/fmdostoyevskiy/dui), not an official release of it.

## New in v1.0-karolcha.13
- **A RANGES tab** for the rings around a unit:
  - the **width and colour** of weapon ranges, optics, stealth, front armor and the spotting range. The first, second and third weapon have a colour each. Optics and stealth have a colour for each name: bad and poor, medium, good, exceptional
  - the **size of the names** on the rings, and how much they grow when you zoom out (`[los] name_size`, `name_scaling`)
  - the **yellow double ring** around the unit whose line of sight is shown: a width for its lines (`[los] mark_width`), with its colour, size and growth beside it
  - the width and colour of the **square around targets** (`[orders] target_width`)
  - the lines are **wider than before** as it comes: weapon ranges, optics and stealth at 200%, front armor at 150%. 100% is the old width. The colours are the ones from before. An older `dui.ini` keeps its own values, and gets these widths where it has none. The ring "Spotting range", the front armor cone, the resupply radius, the yellow ring and the square moved here from SIGHT and COLORS

  <img width="802" alt="The RANGES tab: widths of the lines, and a colour for the first, second and third weapon" src="https://raw.githubusercontent.com/Karolcha100/DUI-karolcha-edition/v1.0-karolcha.13/docs/screenshots/52-ranges-tab.png" />

  *The RANGES tab.*

  <img width="1000" alt="Weapon ranges of an AH-1W Supercobra: one ring each for its TOW 2, its gun and its Sidearm missiles" src="https://raw.githubusercontent.com/Karolcha100/DUI-karolcha-edition/v1.0-karolcha.13/docs/screenshots/53-weapon-ranges.jpg" />

  *Three weapons of a helicopter, as it comes.*
- **The square around targets moves smoothly** with its target. It used to jump five times a second.
- Fixed: the rings around a **plane** jumped instead of moving with it.

  <img width="660" alt="Weapon ranges of an F-15D in flight, moving along with the plane" src="https://raw.githubusercontent.com/Karolcha100/DUI-karolcha-edition/v1.0-karolcha.13/docs/screenshots/54-plane-ranges.gif" />

  *Weapon ranges of a plane on the move.*
- Fixed: with many helicopters on the move, their lines in the air flickered and broke into pieces while the camera moved.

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
- A DEV tab for testing and measuring, off until you want it
- Smooth line of sight that glides along with a moving unit, drawn as far as you like up to 7000 m
- An options page with tabs, where every switch works at once, and a self-test
- Your choice of arrow styles, colours and sounds, on tabs of their own
- Width and colour of every ring around a unit, with a colour for each weapon
- Names and size of status tiles, violet reverse orders, choice of the tabs open at the start

The full list is in [CHANGES.md](https://github.com/Karolcha100/DUI-karolcha-edition/blob/main/CHANGES.md).

**Testing so far:** a handful of matches on Linux (Proton) and one on Windows. Three of those on Linux were online: one with a player without the mod, one with a player using the original DUI (`.6`), and one of 27 minutes with a test build of `.10`. None of them went out of sync, and the replay of the second gave the same simulation at all 144 moments compared. The released `.10` has been played against bots on Windows, with every feature installed and no errors in the log. What is new in `.11`, `.12` and `.13` has been played against bots on Linux only: "Test everything" went through its 249 steps without a problem in `.12`. Comparing the sync code of two computers, and seeing it agree in a replay on the screen, is untested. Online play on Windows is still untested.

[How to use it](https://github.com/Karolcha100/DUI-karolcha-edition/blob/main/GUIDE.md)

## Installation and configuration
1. Download the latest version of `dui.zip`.
2. Copy all the files in the archive (`version.dll`, `dui.dll`, `dui.ini`, `DEV-README.txt` and the folder `sounds`) into your game's installation folder. To update, repeat the process overwriting the existing files. To uninstall, delete the files.
3. Due to legal restrictions, I am not allowed to redistribute the game's font with this mod. A placeholder (Noto) is used by default. If you want the mod's fonts to match the game's, also download the Bombardier font from [this link](https://www.dafont.com/bombardier.font) and place BOMBARD_.ttf alongside the other files.
4. All the features are configurable and can be enabled/disabled at will on the mod's settings page: open the game's options menu (from the main menu, or with Escape in battle) and click the **DOSTOYEVSKY UI** tab in the top right corner. Changes apply at once. Nearly everything is on by default. The exceptions are the minimap compass and the match start and end rows in the event log. Edit to your liking.
5. **Only for Linux (Steam + Proton):** after copying the files, open Wargame: Red Dragon > Properties > Launch Options in Steam and enter the line below. The mod does not load without it.

```
WINEDLLOVERRIDES="version=n,b" %command%
```

`dui.map` is only for reading crash reports. You don't need to download it.
