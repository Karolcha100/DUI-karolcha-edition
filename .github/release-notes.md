DUI with more for aircraft, units you keep an eye on, and measuring. Based on [fmdostoyevskiy's DUI](https://github.com/fmdostoyevskiy/dui), not an official release of it.

## New in v1.0-karolcha.12
- **A DEV tab for testing**, off until you switch it on under START > "Developer tab" (`[dev] tab`). The package's `DEV-README.txt` says exactly what each option does and which files it writes. Nothing is sent anywhere. In it:
  - how detailed and how large `dui.log` may get
  - a **sync code** on the screen: two players who both have it on should see the same one at the same time. In a replay watched right after the battle, it says whether both ran the same
  - frame times on the screen, and a **graphics benchmark** of 45 seconds: the mod's drawing off and on, and the line of sight settings one after the other
  - the **self-test**, which used to be in the page's title bar, and **"Test everything"**: every setting, all line of sight modes and drawing. What you have to do comes first, as a list on the screen: launch the battle, have one unit of each kind your deck has, give four orders. After that it runs alone
  - the code of an **example deck** with all of those units, to paste into the game's deck import
  - **`dui-system.txt`**: processor, memory, graphics card, driver, screen and system, for reports. Only after a second click, with a list of what it collects

  <img width="760" alt="The DEV tab: the log's detail and size, sync, frame times and the benchmark, all off" src="https://raw.githubusercontent.com/Karolcha100/DUI-karolcha-edition/v1.0-karolcha.12/docs/screenshots/25-dev-tab.png" />

  *The DEV tab as it comes: everything but the small log is off.*

  <img width="760" alt="The DEV tab further down: the two tests, and the kinds of units the full one asks for" src="https://raw.githubusercontent.com/Karolcha100/DUI-karolcha-edition/v1.0-karolcha.12/docs/screenshots/26-dev-tests.png" />

  *The tests. During a battle, each line says what your deck has and what is on the map.*

  <img width="760" alt="The START tab scrolled down to the switch Developer tab" src="https://raw.githubusercontent.com/Karolcha100/DUI-karolcha-edition/v1.0-karolcha.12/docs/screenshots/24-developer-tab.png" />

  *Where to switch it on: at the end of START.*
- **Precision of the line of sight**: SIGHT > "Precision" (`[los] precision`) sets how many points are worked out: HIGH, MEDIUM or LOW. HIGH is every 14 m, as fine as the game's own ground. In a test on the developer's computer MEDIUM took about a third less work than HIGH, and LOW less than half of it; 0.4%, 0.5% and 0.8% of points differed from the exact answer. It replaces "Fine detail" (`fine`); an older `dui.ini` keeps what it had. In the modes GRID and EXACT, "Terrain detail" is now called Precision as well.
- **`dui.log` is smaller.** As shipped it has the start, changes, faults and problems. The regular measurements are now off; DEV > "Detail of dui.log" brings them back, and NORMAL also writes frame rates every minute.
- Fixed: Ctrl+Z with nothing left to undo, as when you hold it, lost the strokes that Ctrl+Shift+Z could have brought back.
- Fixed: a new font or other objective names picked on the options page only counted after a restart.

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
- Names and size of status tiles, violet reverse orders, choice of the tabs open at the start

The full list is in [CHANGES.md](https://github.com/Karolcha100/DUI-karolcha-edition/blob/main/CHANGES.md).

**Testing so far:** a handful of matches on Linux (Proton) and one on Windows. Three of those on Linux were online: one with a player without the mod, one with a player using the original DUI (`.6`), and one of 27 minutes with a test build of `.10`. None of them went out of sync, and the replay of the second gave the same simulation at all 144 moments compared. The released `.10` has been played against bots on Windows, with every feature installed and no errors in the log. What is new in `.11` and `.12` has been played against bots on Linux only: "Test everything" went through its 249 steps without a problem. Comparing the sync code of two computers, and seeing it agree in a replay on the screen, is untested. Online play on Windows is still untested.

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
