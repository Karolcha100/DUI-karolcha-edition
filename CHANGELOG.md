# Changelog

What changed in each release of the Karolcha edition. [CHANGES.md](CHANGES.md) compares it with the original DUI.

## v1.0-karolcha.14
A release of fixes and speed: the whole mod was gone through, line by line.

**Line of sight settings**
- Hidden ground is now **always drawn to at least 3500 m**, as far as anybody can spot, also with OLDER PC, which used to stop at 2500 m.
- **One processor thread** works the line of sight out, instead of two. It leaves more of the processor to the game, but while a unit moves the picture is renewed about half as often: some 40 times a second instead of 95 in the author's matches, and 10 to 17 on a laptop (below). To have two again, switch the Developer tab on and set them under SIGHT.
- A shorter range and up to four threads can still be set while the **Developer tab** is on (*START > "Developer tab"*). Such a row turns red, and switching the tab off puts both back. The same goes for `range_m` and `threads` in an older `dui.ini`.
- **SPOTS**, the picture that ends where the unit itself stops spotting, is now the last step of *"Drawing range"*, after 7000 m. It needs no Developer tab.

  <img width="822" alt="The SIGHT tab: drawing range at 3500 m, one processor thread, and the explanation at the bottom" src="docs/screenshots/55-drawing-range.png" />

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

## v1.0-karolcha.13
- **A RANGES tab** for the rings around a unit:
  - the **width and colour** of weapon ranges, optics, stealth, front armor and the spotting range. The first, second and third weapon have a colour each. Optics and stealth have a colour for each name: bad and poor, medium, good, exceptional
  - the **size of the names** on the rings, and how much they grow when you zoom out (`[los] name_size`, `name_scaling`)
  - the **yellow double ring** around the unit whose line of sight is shown: a width for its lines (`[los] mark_width`), with its colour, size and growth beside it
  - the width and colour of the **square around targets** (`[orders] target_width`)
  - the lines are **wider than before** as it comes: weapon ranges, optics and stealth at 200%, front armor at 150%. 100% is the old width. The colours are the ones from before. An older `dui.ini` keeps its own values, and gets these widths where it has none. The ring "Spotting range", the front armor cone, the resupply radius, the yellow ring and the square moved here from SIGHT and COLORS

  <img width="802" alt="The RANGES tab: widths of the lines, and a colour for the first, second and third weapon" src="docs/screenshots/52-ranges-tab.png" />

  *The RANGES tab.*

  <img width="1000" alt="Weapon ranges of an AH-1W Supercobra: one ring each for its TOW 2, its gun and its Sidearm missiles" src="docs/screenshots/53-weapon-ranges.jpg" />

  *Three weapons of a helicopter, as it comes.*
- **The square around targets moves smoothly** with its target. It used to jump five times a second.
- Fixed: the rings around a **plane** jumped instead of moving with it.

  <img width="660" alt="Weapon ranges of an F-15D in flight, moving along with the plane" src="docs/screenshots/54-plane-ranges.gif" />

  *Weapon ranges of a plane on the move.*
- Fixed: with many helicopters on the move, their lines in the air flickered and broke into pieces while the camera moved.

## v1.0-karolcha.12
- **A DEV tab for testing**, off until you switch it on under START > "Developer tab" (`[dev] tab`). The package's `DEV-README.txt` says exactly what each option does and which files it writes. Nothing is sent anywhere. In it:
  - how detailed and how large `dui.log` may get
  - a **sync code** on the screen: two players who both have it on should see the same one at the same time. In a replay watched right after the battle, it says whether both ran the same
  - frame times on the screen, and a **graphics benchmark** of 45 seconds: the mod's drawing off and on, and the line of sight settings one after the other
  - the **self-test**, which used to be in the page's title bar, and **"Test everything"**: every setting, all line of sight modes and drawing. What you have to do comes first, as a list on the screen: launch the battle, have one unit of each kind your deck has, give four orders. After that it runs alone
  - the code of an **example deck** with all of those units, to paste into the game's deck import
  - **`dui-system.txt`**: processor, memory, graphics card, driver, screen and system, for reports. Only after a second click, with a list of what it collects

  <img width="760" alt="The DEV tab: the log's detail and size, sync, frame times and the benchmark, all off" src="docs/screenshots/25-dev-tab.png" />

  *The DEV tab as it comes: everything but the small log is off.*

  <img width="760" alt="The DEV tab further down: the two tests, and the kinds of units the full one asks for" src="docs/screenshots/26-dev-tests.png" />

  *The tests. During a battle, each line says what your deck has and what is on the map.*

  <img width="760" alt="The START tab scrolled down to the switch Developer tab" src="docs/screenshots/24-developer-tab.png" />

  *Where to switch it on: at the end of START.*
- **Precision of the line of sight**: SIGHT > "Precision" (`[los] precision`) sets how many points are worked out: HIGH, MEDIUM or LOW. HIGH is every 14 m, as fine as the game's own ground. In a test on the developer's computer MEDIUM took about a third less work than HIGH, and LOW less than half of it; 0.4%, 0.5% and 0.8% of points differed from the exact answer. It replaces "Fine detail" (`fine`); an older `dui.ini` keeps what it had. In the modes GRID and EXACT, "Terrain detail" is now called Precision as well.
- **`dui.log` is smaller.** As shipped it has the start, changes, faults and problems. The regular measurements are now off; DEV > "Detail of dui.log" brings them back, and NORMAL also writes frame rates every minute.
- Fixed: Ctrl+Z with nothing left to undo, as when you hold it, lost the strokes that Ctrl+Shift+Z could have brought back.
- Fixed: a new font or other objective names picked on the options page only counted after a restart.

## v1.0-karolcha.11
- **Ready-made settings for stronger and older computers.** START > "Ready-made settings": BEST is what the mod comes with, BALANCED works the line of sight out with less detail, and OLDER PC also draws it less often and less far, and shows orders of selected units only. Each setting can still be changed by itself.

  <img width="760" alt="The START tab: BEST, BALANCED and OLDER PC under Performance, the cost bar above" src="docs/screenshots/23-ready-made-settings.png" />

  *The START tab. The bar at the top estimates what your settings cost.*
- **Two new settings for the smooth line of sight**, both under SIGHT: "Fine detail" (`[los] fine`), which takes some 40% off the work when off, and "Pictures a second" (`[los] pictures`, 15 to 100). In one battle, OLDER PC left the smooth line of sight with about a fifth of the processor work that BEST needed.
- **Drawing on the map.** DRAW on the rail opens a toolbox: a pen, a highlighter, five colours, width and opacity for each tool, UNDO, REDO and CLEAR. **Ctrl+Z** and **Ctrl+Shift+Z** undo and redo while the tool is on. Hold the left button and draw. The drawing stays on the ground when you put the tool away, and is gone after the match. Only you see it; nothing is sent to other players. While the tool is on, the left button does not select units; right clicks still give orders. Width and opacity are under PANELS too, the five colours under COLORS (`[rail] draw`, `[draw]`, `[colors] draw_1` to `draw_5`).

  <img width="713" alt="A drawing on the battlefield: a yellow circle and red lines around a bombing marker, a green arrow from a helicopter and a blue line from a tank" src="docs/screenshots/22-drawing.png" />

  *A plan drawn with the highlighter (yellow) and the pen: where the bombs fall, and where the helicopter goes next.*
- **Five new sounds** to pick from on the SOUNDS tab: `aaaaaa-2sec`, `afafafaf`, `alarm-low`, `alarm-medium` and `going-up`. The default sounds stay the same.

## v1.0-karolcha.10
- **Smooth line of sight.** Hidden ground is now one surface with a rounded edge instead of squares. It is worked out from where you see the vehicle, not from the five places a second the game moves it to, so the edge glides along with it. One to four processor threads do the work from a copy of the map, which is made at the start of a match: in two seconds on one computer, in about half a minute on a slower one. Until then you see the grid. Smoke counts as before. There are no grid lines on it by default; SIGHT > "Grid spacing" (`[los] grid_m`) brings them back. Squads in buildings have it too: what any firing position of their block sees. It needs about 100 MB of memory.

  <img width="760" alt="The smooth line of sight follows the mouse over fields and a river" src="docs/screenshots/21-smooth-los.gif" />

  *The line of sight from the mouse pointer, with two threads.*
- **A choice of modes**: EXACT, GRID or SMOOTH, under SIGHT > "Mode" (`[los] mode`). The page shows only the settings that work with the one you picked, and all of them change during a match. It replaces `fast`; a `dui.ini` from before keeps what it had.
- **Drawing range** (`[los] range_m`), up to 7000 m. Nobody spots ground units past 3500 m; from there on, the smooth mode shows what a clear line would reach, for weapons and for units you move up. A white circle marks where the picture ends (`end_ring`). It replaces `full_range`.
- **The ring "Spotting range"** has a width and a colour of its own, both under SIGHT (`[los] spots_width`, `[colors] los_spotting`).
- **Every ring around a unit follows the vehicle you see** instead of moving in steps ahead of it: spotting and stealth rings, weapon ranges, resupply radius, the front armor cone with its turning, and the names on them.
- **The double ring around the unit whose sight is shown** does so too. Its size and how much it grows with distance can be set under SIGHT (`[los] mark_size`, `mark_scaling`).
- **The options page shows what settings cost.** Settings that matter for the frame rate say NONE, LOW, MEDIUM or HIGH as they are set now. A bar at the top adds them up and names the largest. After a battle it also shows how long the mod's drawing on the ground took per frame. The bar is an estimate; that time is measured.
- **First match on Windows.** A friend played `.10` against bots on Windows. Their `dui.log` shows every feature installed and no errors. All testing before that was on Linux with Proton.

## v1.0-karolcha.9
- **An ARROWS tab on the options page.** It lists every kind of arrow with a sample, flight paths of planes and helicopters included. Click one, or "All arrows", and pick from samples: a line, dashes, dots, or dashes and dots, and none to three arrowheads. Below are its width and strength, the size of the arrowheads, and a border in a colour of your choice. Arrows now come with a thin border by default, and a reverse with three arrowheads.

  <img width="800" alt="The ARROWS tab: a list of arrows, each with a sample of its style" src="docs/screenshots/18-arrows-tab.png" />

  *The ARROWS tab. A click on a sample opens the choices for that arrow.*

  <img width="977" alt="Arrows on the battlefield: a violet reverse with three arrowheads, a dashed amber attack-move, a dark blue fast move along the road" src="docs/screenshots/19-arrows.png" />

  *The default arrows in a battle: three tanks reversing (violet), an attack-move (amber dashes), moves (light blue), a fast move by road (dark blue) and a helicopter's path (white dashes).*
- **Line of sight with several units selected says whose it is.** A yellow double ring marks that unit, as the game's own white circles are under all of them. With one stack selected, **Tab** goes to its next unit while line of sight is kept open with a double tap of Alt. Switch: SIGHT, "Ring around that unit"; its colour is on the COLORS tab.

  <img width="773" alt="Three tanks of one stack with white circles; a yellow double ring around the one whose line of sight is shown" src="docs/screenshots/20-los-unit.png" />

  *Three tanks of one stack. The hidden ground is what the one in the yellow ring cannot see.*
- **Arrows follow the camera smoothly.** Arrowheads, circles and line widths used to change size in steps while you zoomed. Drawing many of them is cheap: in a battle with a few hundred pieces on screen it took 0.02 ms a frame.

## v1.0-karolcha.8
- **The options page is sorted anew.** The tabs stand in a column on the left: START with the main switches, then PANELS, LABELS, SIGHT, ORDERS, STRIKES, ALERTS and LOG, each about one thing. COLORS and SOUNDS are as they were, and so are the names in `dui.ini`.

  <img width="800" alt="The START tab: eight main switches, and size and font" src="docs/screenshots/10-options.png" />

  *START. A click on a name opens the tab with the rest of its settings.*
- **RESET THIS TAB** on the options page puts a tab back to what the mod comes with, after a second click. A yellow dot marks each setting that differs. ALERTS also has the sound of each alert.

  <img width="800" alt="The ALERTS tab: switch, banner time and sound of each alert" src="docs/screenshots/16-alerts.png" />

  *ALERTS. Everything about an alert is in one place, its sound included.*
- **No more restarts for settings.** Every switch on the options page works at once, also the original features: unit panel, right-side rail, labels, tabs, event log, line of sight, orders, font. Only objective names wait for the next match.
- **Line of sight out to 3500 m for every unit.** The picture used to end where the unit itself can spot an enemy, which for a Supercobra is well short of that, and nothing said so. Now it goes on, and a ring, "Spotting range", marks that distance. Switch: SIGHT, "Past the unit's spotting range".
- **Fixed: while a unit moves, line of sight could be shown unfinished,** with parts of the hidden ground missing.
- **Switches for additions that had none:** the ruler (PANELS), the bell and the binoculars (ALERTS), and line of sight with several units selected (SIGHT; off, it follows the mouse as in the original).
- **A self-test.** SELF-TEST in the title bar of the options page tries every feature by itself during a battle against bots or a replay, in a minute and a half, and lists what did not work on the screen and in `dui.log`.
- **Fixed: line of sight slow and coarse until the game was restarted.** One bad comparison with the game's own answers switched the fast way off for the whole session. Now it rests a few seconds and comes back.
- **The log of the game's last run is kept** as `dui-previous.log`.

## v1.0-karolcha.7
- **A SOUNDS tab on the options page.** Pick what each of 39 events plays: the enemy aircraft alarm, the bell, the binoculars, losses, zones, the match. A click on a sound opens a grid of all of them: the game's are green, yours blue. For your own sounds, put .wav files into the folder `sounds` beside `dui.dll` and open the tab; no restart needed.

  <img width="812" alt="The SOUNDS tab: a row for each event with its sound and a PLAY button" src="docs/screenshots/15-sounds.png" />

  *The SOUNDS tab. Blue: sounds from the folder `sounds`. Green: the game's. PLAY lets you hear the chosen one.*
- **New default sounds** for the enemy aircraft alarm, the bell and the binoculars, so you can tell them apart by ear. They were made for this edition and come in the folder `sounds`; copy it beside `dui.dll` too. If a file is missing, the game's alarm plays instead. If you keep your old `dui.ini`, your sounds stay as they were; the new ones can be picked in the SOUNDS tab.
- **Artillery and bombing markers can be read from afar.** Their text is larger and shrinks less as you zoom out, smoothly (BATTLEFIELD has the size of each and how much it grows with distance), stands on a dark plate instead of a gray one, and the red X and the ring's band keep a least size too.

  <img width="1000" alt="Before: pale rings and text on light gray plates" src="docs/screenshots/12-markers-before.png" />

  *Before: two mortar salvos and a Tornado's bombing run. The text stands on light gray plates, and the rings are pale.*

  <img width="1000" alt="Now: deep blue rings and white text on dark plates" src="docs/screenshots/13-markers-after.png" />

  *Now, the same place: dark plates, larger text, and rings and a red X in their true colours.*
- **A COLORS tab on the options page.** Pick the colour of each kind of order, target squares, bought units, flight paths, bombing markers, artillery rings, the line of sight grid and the ruler. It shows at once, and RESET brings the default back. Any other colour can be written in `dui.ini`, under `[colors]`.

  <img width="796" alt="The COLORS tab: a field of colours and a RESET button for each kind of order" src="docs/screenshots/14-colors.png" />

  *The COLORS tab. The box on the left is the colour in use, the white frame marks it in the palette. RESET lights up where the colour is not the default; the three lit here have become the defaults since.*
- **New default colours** for three orders: fast move is dark blue, reverse a brighter violet, attack-move amber. They also show if you keep your old `dui.ini`.
- **Helicopters' Shift orders in the air.** The white dashes go on past the current move, through each queued order, fainter and with their own arrowheads.
- **Colours on the ground are close to what they should be.** Violet is violet and blue is blue; before, both came out nearly white. Lines also cover the ground better. Switch: COLORS, "True colours on the ground".

## v1.0-karolcha.6
- **Shift orders follow the way the unit will take,** by road for a fast move, before the unit gets to them. Switch: BATTLEFIELD, "Shift orders along their route".
- **Line of sight works with several units selected.** It shows one of them; Tab or picking a stack in the unit panel moves it to another. Before, it followed the mouse.
- **Line of sight for infantry in buildings is taken from the building.** It counts every firing position, starts almost at once and is whole in about a second in tests outside the game. Before, the building was never recognised and the grid showed the view from the middle of the squad.

## v1.0-karolcha.5
- **The line of sight grid keeps up with a moving unit.** It has its finest detail in every update, up to 20 times a second. Before, it was a coarse one up to 10 times a second. A unit you select shows its whole picture almost at once.
- **Smoke shows on the grid** about a tenth of a second after it lands or clears, in tests outside the game.
- **Smoother frames with the grid on:** almost always 180 fps on the author's PC, where the version before these fixes had 120 to 150. The grid is prepared on a thread of its own, and the grid and order lines are drawn once a frame instead of twice.
- "Time per frame" is 3 ms by default again. If you update and keep your `dui.ini`, set it under BATTLEFIELD.
- New switch: BATTLEFIELD, "Fast line of sight". Off brings back the old, slower way.

## v1.0-karolcha.4
- Landing, climbing and descending helicopters show a circle instead of a line to a stray point.
- New defaults: orders of all units always on, the bell and binoculars go out after one alert, larger status tiles, a denser and fainter line of sight grid, no minimap compass.
- [GUIDE.md](GUIDE.md) explains every feature. Screenshots in the README.

## v1.0-karolcha.3
- A red square around the enemies your selected units are firing at.
- Order lines stay readable from a high camera, have no gaps with many units, and follow the road on long drives.
- Banners stand one under the other, each kind for its own time.
- Options page with larger text, scrolling and sliders.

## v1.0-karolcha.2
- First published release. [CHANGES.md](CHANGES.md) lists what the edition adds to the original.
