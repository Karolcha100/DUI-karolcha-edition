DUI with more for aircraft, units you keep an eye on, and measuring. Based on [fmdostoyevskiy's DUI](https://github.com/fmdostoyevskiy/dui), not an official release of it.

## New in v1.0-karolcha.14
A release of fixes and speed: the whole mod was gone through, line by line.

**Line of sight settings**
- Hidden ground is now **always drawn to at least 3500 m**, as far as anybody can spot, also with OLDER PC, which used to stop at 2500 m.
- **One processor thread** works the line of sight out, instead of two. It leaves more of the processor to the game, but while a unit moves the picture is renewed about half as often: some 40 times a second instead of 95 in the author's matches, and 10 to 17 on a laptop (below). To have two again, switch the Developer tab on and set them under SIGHT.
- A shorter range and up to four threads can still be set while the **Developer tab** is on (*START > "Developer tab"*). Such a row turns red, and switching the tab off puts both back. The same goes for `range_m` and `threads` in an older `dui.ini`.
- **SPOTS**, the picture that ends where the unit itself stops spotting, is now the last step of *"Drawing range"*, after 7000 m. It needs no Developer tab.

  <img width="822" alt="The SIGHT tab: drawing range at 3500 m, one processor thread, and the explanation at the bottom" src="https://raw.githubusercontent.com/Karolcha100/DUI-karolcha-edition/v1.0-karolcha.14/docs/screenshots/55-drawing-range.png" />

  *The SIGHT tab without the Developer tab.*

**Faster**
- The smooth line of sight takes less work to the same result: in matches, its sight lines took about 40% less time and its drawing in each frame about 20% less.
- On long maps the copy of the map now holds all of it. Before, moving the line of sight to the other end made the copy again, and for some seconds you saw the coarse grid instead. This takes some 17 MB more memory, and the one copy at the start takes longer: 4 seconds on the author's computer, 48 on the laptop below. Until it is done you see the grid.

**Fixed**
- The selection panel never showed that a unit was laying smoke.
- The icon for handing out supply flickered.
- The binoculars of a unit could go out at once when the unit was out of the game's list for a moment.
- With the right-side rail off, order lines did not get wider from a high camera, arrows of bought units were blue for both sides, and allied artillery had ALLY in place of the player's name.
- Opening the line of sight again could show the old picture for a moment, even the last match's.
- After an error in the line of sight, its threads could hang or keep a processor busy for nothing.
- A bell or binoculars switched off by you and by the game at the same moment could stop the others from working.
- Words in `dui.ini` such as `mode=GRID` count in any case.

`dui.log` with the detail NORMAL also says how long the right-side rail, the selection panel and the work on the game's own thread take.

**How it runs on a Windows laptop** (Core i5-10300H, its built-in Intel graphics, 8 GB of memory, a 60 Hz screen). A friend tried this version there: a short battle against the computer with the benchmark run twice, then an online match. Every feature was installed, and there are no errors in the log.
- With the line of sight closed the game kept its 60 frames a second. With it open in the mode **SMOOTH** there were 42 to 47, with BEST, BALANCED and OLDER PC alike. In the mode **GRID** it was 60 again.
- So if your frame rate drops while the line of sight is open, switch *SIGHT > "Mode"* to GRID. OLDER PC renews the smooth picture more often there, but does not raise the frame rate.
- With one thread the smooth picture was renewed 10 to 17 times a second, so it moves in visible steps. With two threads and version `.10`, a similar computer had 43 to 50.
- **Online, Windows and Linux together:** the friend and the author played a match of almost 12 minutes on one side against two computer players, both with this version. Both had the sync check on, and their simulations were the same at all 70 moments compared.
- In that match the laptop averaged 48 frames a second, down to 32 in the busiest minutes, with the line of sight hardly used. The mod's drawing on the ground was 0.5 to 2.7 ms of each frame, mostly order lines.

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

**Testing so far:** a handful of matches on Linux (Proton), and two matches and one short battle on Windows. Four were online: one on Linux and Windows together with `.14`, with the same simulation on both computers at all 70 moments compared; one with a player without the mod, one with a player using the original DUI (`.6`), and one of 27 minutes with a test build of `.10`. None of them went out of sync, and the replay of the one with the original DUI gave the same simulation at all 144 moments compared. The released `.10` has been played against bots on Windows, with every feature installed and no errors in the log. `.14` ran on Windows too, also without errors. What is new in `.11`, `.12` and `.13` had been played against bots on Linux only: "Test everything" went through its 249 steps without a problem in `.12`. A match against other people with the mod on Windows, and seeing the sync code agree in a replay on the screen, are untested.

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
