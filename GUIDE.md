# DUI guide

What everything on screen means and how to use it.

- **[Part 1: new in the Karolcha edition](#part-1-new-in-the-karolcha-edition)**: [targets](#squares-around-targets) · [order lines](#order-lines) · [bought units](#bought-units) · [aircraft](#aircraft) · [bell and binoculars](#bell-and-binoculars) · [banners](#banners) · [ruler](#ruler) · [drawing](#drawing-on-the-map) · [layers without Alt](#sight-and-range-layers-without-alt) · [older computers](#older-computers) · [status tiles](#status-tiles) · [start of a match](#start-of-a-match) · [arrows](#arrows) · [colours](#colours) · [sounds](#sounds) · [switching off](#switching-the-additions-off) · [options page](#options-page) · [DEV tab](#dev-tab)
- **[Part 2: everything from the original DUI](#part-2-everything-from-the-original-dui)**: [keys](#keys-and-clicks) · [line of sight](#line-of-sight) · [orders](#orders-on-the-ground) · [artillery ring](#artillery-ring) · [unit panel](#unit-panel) · [unit labels](#unit-labels) · [tabs](#unit-group-and-airport-tabs) · [right-side rail](#right-side-rail) · [event log](#event-log) · [small changes](#small-changes)
- **[If something is wrong](#if-something-is-wrong)**

Settings are in the options menu, from the main menu or with Escape in battle, under the **DOSTOYEVSKY UI** tab at the top right. This guide gives them as *TAB > "Row"*. Changes work and are saved at once. Grey rows depend on something that is off, and the bottom line says what. How to install the mod is in the [README](README.md#installation-and-configuration).

# Part 1: new in the Karolcha edition

## Squares around targets
Select a unit and a red square marks each enemy it is firing at or reloading for. Several units firing at one enemy share a square. It disappears when your side loses sight of the enemy.

Switch: *ORDERS > "Square around their targets"*.

## Order lines
The original shows where your selected units are going. This edition adds:

- **All units, always.** Keeps every route on screen, selected or not. Switch: *ORDERS > "Orders of all your units, always"*. "Strength when not selected" fades the ones you have not selected.
- **Readable from any height.** Lines, arrows and circles keep their size on screen when you zoom out.
- **Whole routes.** Long drives follow the road to the end, and lines have no gaps with many units on the move.
- **Shift orders along their route.** Queued orders follow the road or the way across country, before the unit gets to them. Helicopters and planes keep straight lines. Switch: *ORDERS > "Shift orders along their route"*.
- **Violet reverse orders,** so they do not look like an attack-move.
- **Landing, climbing and descending** show a circle around the helicopter instead of a line.

What each colour means is in [part 2](#orders-on-the-ground).

## Bought units
A dashed arrow from where a unit will enter the map to where you sent it, until it arrives. It is tinted blue if you are on the left of the score, red if on the right. It follows the road for a fast move. Helicopters get a straight line, planes none.

Switch: *ORDERS > "Bought units on their way"*.

## Aircraft
**Bomb marker.** A red X where your or an ally's bombs will land, as large as their blast radius.

- **DROP** is the time until release, **HIT** the time until impact. The last line is the number of bombs and their power.
- `~` is an estimate, as during take-off. `--` means the present course does not lead over the target.
- Bombs only, no missiles. Enemy bombing is never shown.
- The X and its text keep a readable size when you zoom out, as the artillery markers do. Settings: *STRIKES > "Text size"* and *"Text grows with distance"*, for artillery and bombing apart.

**Flight paths.** White dots for planes and white dashes for helicopters show where they are going, turns included. A helicopter's dashes go on through its Shift orders, fainter, above the arrows on the ground.

**Enemy aircraft.** When your side first sees an enemy plane, you get an alarm, a banner and a log row. The type is named once the plane is identified. After 30 seconds out of sight, the plane counts as new.

Switches: *STRIKES > "BOMBING"* and *"FLIGHT PATHS"*, *ALERTS > "Warn of enemy aircraft"*.

## Bell and binoculars
Two buttons at the left edge of the unit panel. Orange is on, for the whole stack.

| | Bell (lower) | Binoculars (upper) |
|---|---|---|
| Tells you | The unit was hit or suppressed | This very unit sees an enemy |
| Again, with "Off after the first" switched off | After 10 quiet seconds, or every 30 s under lasting fire | When it has not seen that enemy for 30 s; at most every 10 s |
| Space goes to | Your unit | The enemy |
| Not reported | | What it already saw when you switched it on, and planes another unit found |

"Contact: SCOUT sees T-72 +2" means a T-72 and two more.

Under *ALERTS*:

- **Pause between bells, binoculars:** after one bell, the others stay silent this long. The same goes for the binoculars. The log still gets every row.
- **Off after the first attack / enemy:** one alert, then the button goes out and you click it again for the next. On by default. Switch it off to be told every time.

Good for a scout at a forest edge or a lone unit guarding a road.

## Banners
Enemy planes, attacks and contacts each put up a banner beside the rail, one under the other, up to five. **Space** goes to the newest.

*ALERTS > "Banner shown for"* sets how long each kind stays. OFF keeps the sound and the row.

## Ruler
Click **DIST** on the rail, then two points on the map, or drag between them. You get metres, the same ones weapon ranges use. Click again for a new measurement, or DIST to stop. While it is on, left clicks do not select units; right clicks still give orders.

### Drawing on the map
<img width="713" alt="A drawing on the battlefield: a yellow circle and red lines around a bombing marker, a green arrow from a helicopter and a blue line from a tank" src="docs/screenshots/22-drawing.png" />

Click **DRAW** on the rail. A toolbox opens beside it:

- **PEN** draws a thin line, as wide on the screen from any distance. **MARK** is a highlighter: wide, and you see the ground through it.
- Five **colours**. Change them on the *COLORS* tab; what is already drawn changes with them.
- **WIDTH** and **OPACITY** of the tool you have picked. Each tool keeps its own, also for the next match; strokes you have drawn stay as they are. Both are under *PANELS* too.
- **UNDO** (Ctrl+Z) removes the last stroke, **REDO** (Ctrl+Shift+Z) brings it back. **CLEAR** removes all of them; UNDO right after it brings them back. The shortcuts work while DRAW is on.

Hold the left button on the battlefield and draw. Click DRAW again to put the tool away; the drawing stays until you clear it or the match ends. Only you see it, your teammates do not. While the tool is on, the left button does not select units; right clicks still give orders.

## Sight and range layers without Alt
SLT, OPT, WPN, FA and MESH have their own column on the rail. Click one to keep that layer on for the selected unit, or the first one of a stack. A bar marks it. WPN can be combined with OPT or SLT here. What each one shows is in [part 2](#line-of-sight).

Switch off *SIGHT > "Layers always on the rail"* to get the slim rail back.

How hidden ground is drawn is up to you, under *SIGHT > "Mode"*:
- **SMOOTH**: one surface with a rounded edge that glides along with the unit. A processor thread of its own works it out. For a squad in a building it shows what any firing position of its block sees, which takes a moment longer to appear.
- **GRID**: redrawn step by step, and checked with the game once the unit rests.
- **EXACT**: every point asked of the game, which takes seconds.

*"Drawing range"* goes from 3500 to 7000 m. Nobody spots ground units past 3500 m. Further out only SMOOTH goes on, and shows what a clear line would reach. A white circle marks the end. The last step, SPOTS, ends the picture where the unit itself stops spotting.

<img width="800" alt="The SIGHT tab: drawing range at 3500 m, one processor thread, and the explanation at the bottom" src="docs/screenshots/55-drawing-range.png" />

## Older computers
<img width="760" alt="The START tab: BEST, BALANCED and OLDER PC under Performance, the cost bar above" src="docs/screenshots/23-ready-made-settings.png" />

**If the frame rate drops while the line of sight is open, switch *SIGHT > "Mode"* to GRID.** On a laptop with built-in graphics (Core i5-10300H) the game had 60 frames a second with GRID, and 42 to 47 with SMOOTH, whichever of the ready-made settings was on.

*START > "Ready-made settings"* takes work off the processor:

| | Line of sight | Orders |
|---|---|---|
| **BEST** | Full precision, up to 100 pictures a second, drawn to 3500 m. What the mod comes with | Of all your units |
| **BALANCED** | Medium precision, up to 60 pictures a second, drawn to 3500 m | Of all your units |
| **OLDER PC** | Medium precision, up to 30 pictures a second, drawn to 3500 m | Of selected units only; Shift orders as straight lines |

All three draw hidden ground as far as anybody can spot, 3500 m. A shorter range, and more than one processor thread, can only be set while the [DEV tab](#dev-tab) is on. Does the smooth picture move in steps on your computer? Try two threads: on that laptop one thread renewed it 10 to 17 times a second, and a similar one had 43 to 50 with two (version `.10`).

They set several rows at once, and you can still change each by itself:

- *SIGHT > "Precision"*: how many points are worked out. HIGH is one every 14 m, as fine as the game's own ground. MEDIUM and LOW take less work, but can miss hidden spots smaller than 28 m or 55 m. In the modes GRID and EXACT it is a number instead; lower is quicker and coarser.
- *SIGHT > "Pictures a second"*: fewer leave more of the processor to the game, and the edge glides less smoothly. Only in the mode SMOOTH.
- *SIGHT > "Grid spacing"*: a wider grid, or none, helps the most if you use one.

The bar at the top of the options page adds up what your settings cost, and rows that matter show their own *COST*. Both are estimates. The [DEV tab](#dev-tab) measures it on your computer.

## Status tiles
Rest the mouse on a tile beside a unit's label, or in the UNITS tab, to read its name. *LABELS > "Tile names after"* sets how long, or switches it off. *LABELS > "Tile size"* scales the tiles apart from the label.

## Start of a match
*PANELS > "TABS ON THE LEFT"* picks what is open: the airport tab (once you have planes), the control groups or the 3D view. The first two share one place.

## Arrows
<img width="800" alt="The ARROWS tab: a list of arrows, each with a sample of its style" src="docs/screenshots/38-arrows-tab.png" />

The *ARROWS* tab lists every kind of arrow with a sample of it. Click one, or **SET FOR ALL**, to change it; **BACK** returns to the list.

| Setting | What it does |
|---|---|
| Style | Click a sample: a line, dashes, dots, or dashes and dots |
| Arrowheads | Click a sample: none, one, two or three. A reverse's point back at the unit |
| Width | On the ground, and the least width on the screen from afar |
| Strength | Lower lets more of the ground through |
| Arrowhead size | It also grows with the width |
| Border width, colour | A rim along the arrow. A dark one sets it off from bright fields |

With **SET FOR ALL** only what you change is set for every arrow; the rest of each stays. The sample at the bottom shows it from close by and from far away. Colours are on the *COLORS* tab. **RESET THIS TAB** resets every arrow, not only the one picked.

## Colours
<img width="800" alt="The COLORS tab: a colour, a palette and RESET for each kind of order" src="docs/screenshots/49-colors-tab.png" />

The *COLORS* tab has a row for each thing the mod draws on the ground: every kind of order, bought units, flight paths, bombing markers, artillery rings, the line of sight mesh, the ruler and the colours to draw with. The rings around a unit and the square around targets have theirs on the *RANGES* tab.

1. Click a colour in the row's palette. It shows on the ground at once, and the box beside the palette is the colour in use.
2. **RESET** brings the default back. It is grey when the row already has it.

Any other colour can be written in `dui.ini` under `[colors]`, as six hex digits such as `9A3DFF`. Spotting, exposure and weapon range rings keep their colours, because those carry a meaning.

**True colours on the ground,** at the top of the tab, is on by default. Off, everything except white is much paler, as in the original.

## Sounds
The *SOUNDS* tab has a row for each of 39 events: the enemy aircraft alarm, the bell, the binoculars, losses, zones, the match.

<img width="800" alt="The grid of sounds for the enemy aircraft alarm" src="docs/screenshots/51-sounds-grid.png" />

1. Click the sound in a row. A grid of all sounds opens: **green** are the game's, **blue** those in the folder `sounds`, and OFF is silence.
2. Click one. It plays, is chosen and saved; the white frame marks it. **BACK** returns to the list.
3. **PLAY** in the list plays the chosen one again.

The sounds of the three alerts are on the *ALERTS* tab as well.

The game's own sounds can only be heard in the tab during a battle.

The mod comes with eight sounds. Three are used by default: `air-alarm` for enemy aircraft, `unit-attacked` for the bell and `enemy-detected` for the binoculars. The others are there to pick: `aaaaaa-2sec`, `afafafaf`, `alarm-low`, `alarm-medium` and `going-up`. If you kept your old `dui.ini`, pick them here.

**To add your own,** put `.wav` files into the folder `sounds` beside `dui.dll` and open the tab again. Convert MP3 and OGG files to WAV first. Their volume follows Windows, not the game's sound settings. If a chosen file is missing, the game's alarm plays instead.

Lists of sounds, separate sounds for PACT and sounds for single zones are set [in the file](#event-log).

## Switching the additions off
Each of them has its own switch, and works or stops as soon as you click.

| Addition | Where |
|---|---|
| Squares around targets | *ORDERS > "Square around their targets"* |
| Orders of units not selected | *ORDERS > "Orders of all your units, always"* |
| Routes of Shift orders | *ORDERS > "Shift orders along their route"* |
| Bought units' arrows | *ORDERS > "Bought units on their way"* |
| Bomb markers, flight paths | *STRIKES* |
| Line of sight with several units selected | *SIGHT > "With several units selected"*. Off: it follows the mouse |
| Smooth line of sight | *SIGHT > "Mode"* |
| True colours | *COLORS > "True colours on the ground"* |
| Ruler | *PANELS > "Ruler (DIST)"* |
| Drawing on the map | *PANELS > "Drawing (DRAW)"* |
| Layers without Alt | *SIGHT > "Layers always on the rail"* |
| Enemy aircraft warning | *ALERTS > "Warn of enemy aircraft"* |
| Bell, binoculars | *ALERTS > "Bell button"*, *"Binoculars button"* |
| Banners | *ALERTS > "Banner shown for"*, each to OFF |
| Names of tiles | *LABELS > "Tile names after"*, to OFF |

The original's features have theirs on the same tabs. One that you switch off gives way to the game's own version.

## Options page
<img width="800" alt="The ALERTS tab: switch, banner time and sound of each alert" src="docs/screenshots/48-alerts.png" />

The tabs stand in a column on the left:

| Tab | What for |
|---|---|
| **START** | [Ready-made settings](#older-computers), the switches of whole features, size and font. Click a switch's name for the rest of its settings |
| **PANELS** | Unit panel, tabs on the left, right-side rail, small changes |
| **LABELS** | Labels over the units |
| **SIGHT** | Line of sight |
| **RANGES** | Rings of weapon ranges, optics, stealth and front armor, their names, the yellow ring around the unit shown and the square around targets: widths, colours, sizes |
| **ORDERS** | Order lines, squares around targets, bought units |
| **STRIKES** | Artillery, bombing, flight paths |
| **ALERTS** | Enemy aircraft, bell, binoculars, banners |
| **LOG** | Event log |
| **ARROWS**, **COLORS**, **SOUNDS** | Your [arrows](#arrows), [colours](#colours) and [sounds](#sounds) |
| **DEV** | [Tests and measurements](#dev-tab). Hidden until you switch it on at the end of START |

A yellow dot marks a setting that differs from what the mod comes with. **RESET THIS TAB** in the title bar puts all of the tab's settings back; it asks for a second click. On *COLORS* each row has its own RESET.

Larger text, scrolling with the wheel or the bar, and sliders for numbers. A dragged value counts when you let go. *START > "Size of this menu"* changes the text size.

## DEV tab
<img width="760" alt="The DEV tab: the log's detail and size, sync, frame times and the benchmark, all off" src="docs/screenshots/25-dev-tab.png" />

You do not need it to play. Switch it on with *START > "Developer tab"*. While it is on, *SIGHT* also allows a drawing range under 3500 m and up to four processor threads; such a row turns red. Switching the tab off puts them back to 3500 m and one thread. Everything in it is off at first, except for the small log. Nothing is sent anywhere. `DEV-README.txt` in the package explains every row in full.

| Row | What it does |
|---|---|
| Detail, largest size of dui.log | SMALL has the start, changes and problems. NORMAL adds frame rates and other measurements |
| Sync code on the screen | A new code every 10 seconds of game time. Two players with the mod who both switch it on should see the same one at the same time. If the codes differ and stay different, your games have gone apart. In a match between Linux and Windows the two computers agreed all the way |
| Frame times on the screen | Frames a second, the average and the longest frame, and the mod's own drawing |
| Graphics benchmark | 45 seconds with the mod's drawing off and on. If all results are the same, a frame limit decides; switch off vertical sync and frame limits to see more |
| Self-test, Test everything | The mod checks itself. See [below](#if-something-is-wrong) |
| Example deck with all of them | Copies the code of a deck with every kind of unit the full test wants. Import it in the armoury with Ctrl+V |
| Write dui-system.txt | Writes down your processor, memory, graphics card, screen and system, after a second click. No names, files or addresses |

# Part 2: everything from the original DUI

## Keys and clicks
| Do this | To |
|---|---|
| Hold **left Alt** | Show the line of sight tool |
| Double-tap **left Alt** | Keep it open; double-tap again to close |
| Alt + left-click the ground | Move the tool to the mouse, keeping your selection |
| **Space** | Go to the newest banner or event |
| **Tab** / Shift+Tab | Next / previous stack of the selection |
| Click a weapon in the unit panel | Switch it on or off |
| Click the unit's name | Open its info |
| Click the clock | Switch between time left and time elapsed |
| Click the player count | Players, then event log, then closed |

## Line of sight
Hold left Alt with a unit selected. Ground under a light wash is hidden from the unit, clear ground is in its sight. With several units selected it shows one of them; pick a stack in the unit panel, or press Tab before you hold Alt, to see another. *SIGHT > "With several units selected"*, switched off, makes it follow the mouse instead. With nothing selected the tool follows the mouse at ground level, with a sight limit of 3500 m. Alt+click on open ground does the same without losing the selection, and a click on a unit goes back.

| Button | Shows |
|---|---|
| **MESH** | The hidden ground itself |
| **OPT** | How far the unit spots enemies in the open: one ring per stealth level, Poor to Exceptional |
| **SLT** | How far away the unit can be spotted: one ring per enemy optics level, Bad to Exceptional. It changes with cover and firing |
| **WPN** | Maximum range of each weapon, and a dashed ring for a minimum range. For supply units, the resupply radius in yellow |
| **FA** | The hull's front armor arc, for ground vehicles and ships with 2 or more front armor |

- OPT and SLT do not combine. WPN is a third choice while Alt is held.
- Rings ignore terrain. Read them together with MESH.
- Infantry in a building count every firing position of that building. The picture starts with one position and fills in over the first second.
- Enemy units work too, once your side has identified them.
- After the unit stops, the mesh takes a moment to reach full detail.
- WPN shows what a weapon can reach, not whether it can fire or penetrate.
- Widths and colours of the rings are on the *RANGES* tab. The first, second and third weapon count from the left on the unit panel.

<img width="802" alt="The RANGES tab: widths of the lines, and a colour for the first, second and third weapon" src="docs/screenshots/52-ranges-tab.png" />

**Whose sight is it?** With several units selected, a yellow double ring is around the one shown. Its width, colour, size and how much it grows with distance are on the *RANGES* tab. The white circles are the game's own, under every selected unit.

<img width="773" alt="Three tanks of one stack with white circles; a yellow double ring around the one whose line of sight is shown" src="docs/screenshots/20-los-unit.png" />

- Several stacks: **Tab** picks the next stack, and your next order goes to that stack alone.
- One stack of several units: **Tab** goes to its next unit, and the whole stack stays selected. For this, keep line of sight open with a double tap of Alt, since Alt+Tab switches windows.

**The ring "Spotting range"** shows how far the unit itself can spot an enemy with poor stealth, where that is less than 3500 m. Past it the picture still tells you which ground is hidden: another unit may spot for it, and its weapons may reach. Recon units with the best optics have no such ring. *SIGHT > "Drawing range"* at SPOTS, its last step, ends the picture there. The width and colour of the ring are on the *RANGES* tab, with those of weapon ranges, optics, stealth and front armor, and the size of the names on them.

High-flying helicopters look over most things, so they have only a few hidden patches, behind woods and towns.

Slow to follow? Lower *SIGHT > "Precision"*. In the modes GRID and EXACT you can also raise "Time per frame", which may cost frame rate. More in [older computers](#older-computers).

## Orders on the ground
Select your units to see where they are going. The current order follows the planned route. Orders queued with Shift are fainter. In the original they were straight; [this edition](#order-lines) draws their route too.

| Order | Line | End |
|---|---|---|
| Move | light blue | arrow |
| Fast move | dark blue | arrow |
| Reverse | violet | three arrowheads pointing back |
| Attack-move | amber, dashed | arrow |
| Attack, fire position | red | circle on the target |
| Unload | green, or none if done on the spot | green circle |
| Load | pale green | circle at both ends |
| Supply | yellow | arrow |
| Land, climb, descend | none | circle around the helicopter |
| Evacuate (planes, queued) | none | gold circle |

The violet for reverse and the circle for landing are [changes of this edition](#order-lines). The map's light still tints them a little. Switch: *COLORS > "True colours on the ground"*; off, they are much paler. These are the defaults: [choose your own](#colours) on the *COLORS* tab. Lines stay for a second after you deselect, then fade. You never see enemy or allied orders.

## Artillery ring
Appears when you or an ally order indirect fire at a point. The inside of the ring is where shells can land. If they land wider, the ring grows. Blue is yours, green an ally's, with four letters of their name.

The ring has one arc per gun, up to four:

1. **Fills up:** the gun is aiming.
2. **Splits into rounds:** full colour is not fired yet, lighter is in the air, dark has landed, black was cancelled.

Above 20 rounds you get progress bands instead.

The text below shows rounds left, HE (or AP for bomblets), the seconds of aiming, and **DISP**, the radius in metres. After a smoke salvo the ring stays and counts the 70 seconds of smoke down.

DISP is about twice as wide when nobody on your side sees the target. Get eyes on it first.

## Unit panel
**Weapons.** Rounds left and full load, added up over the stack. The count turns amber and then red as it runs low. Click to switch a weapon; grey is off. Possible notes:

| Note | Means |
|---|---|
| MOVING | Cannot fire this weapon on the move |
| DISABLED / STUNNED | Cannot fire at all now |
| REARM | Out of ammunition |
| 2 EMPTY | Two units of the stack are out |

**Firing details** appear above a weapon while it is engaged, one row per unit: hit chance, a cyan bar for aiming, a green one for reloading, and the time to the next shot. The number is the rounds left in the salvo while it is still firing.

- **ALGN:** the turret or hull is still turning towards the target.
- **GUID:** the unit is guiding a missile and must wait for it.

*PANELS > "Always show firing details"* keeps them open.

**Below the weapons,** one tile per unit: health, veterancy and its progress, morale with the exact suppression, and fuel as seconds of movement. Red fuel means a leak or raised consumption. Under 40% health, the tile turns red. Supply vehicles have AMMO, FUEL and REPAIR switches.

For enemies you see only what the game itself shows: no exact ammunition, suppression or fuel.

## Unit labels
**Border = morale.** None is calm, green worried, orange shaken, red panicked.

**Stripes = stun.** White stripes shrink as the stun runs out. Red stripes mean the unit is routed.

**Tile on the left = aiming.** The ring fills while aiming and turns white when locked. It flashes on firing and dims between shots.

**Tiles on the right = supplies.** Black and white is low, yellow is being refilled.

**Words = critical hits,** with the seconds left:

| Word | Effect | Word | Effect |
|---|---|---|---|
| SLOW | Slower | BLIND | Sees less far |
| TURRET | Turns more slowly | -ID | Identifies worse |
| -ACC | Less accurate | -FUEL | Burns more fuel |
| -STAB | Cannot fire on the move | LEAK | Losing fuel |
| JAM | Cannot fire | -AMMO | Lost ammunition |
| DSBLD | Disabled | -HANDL | Helicopter handles worse |

A plane on its way home shows why: **BINGO** (fuel), **WINCHESTER** (ammunition), **CRIT** (damage) or **EVAC** (ordered).

## Unit, group and airport tabs
Three tabs at the bottom left.

**UNITS** lists your selection by type: what each stack is doing, its health and its size.

- Click a stack or type to command only that one. The rest stays listed, and **SELECT ALL** brings it back.
- Shift+click adds or removes one. Tab goes through them.

**GROUPS** shows control groups 1 to 0 and what is in them. Click to select.

**AIRPORT** is the game's own airport panel.

**3D** shows the selected unit's 3D view, with one stack selected.

## Right-side rail
From the top: match clock, game speed (skirmish only), scores, map markers, custom message (MSG), player count.

- A side's score is coloured only while it is winning by enough to count, which is 10%. Grey means the match would be a draw.
- The player list shows score and ping, and separates players who surrendered.
- Rest the mouse on a button to see what it does.

## Event log
Click the player count twice. It holds the last 20 events, newest first. Click a row marked `>` to go there; Space goes to the newest.

It covers:

- your units damaged, suppressed or destroyed
- objectives, spawn points and corridors
- FOBs and supply units
- beacons, players leaving, and time
- which team is winning

Useful settings under *LOG*:

- **Only units off screen:** no rows for hits you can already see. On by default.
- **Damage / suppression worth a row:** filters out light hits. Hits on one unit add up for 6 seconds.
- **Merge repeated events:** one row instead of many.

**Sounds** are chosen on the *SOUNDS* tab, described in [part 1](#sounds). For more, in `dui.ini` under `[event_sounds]`, set an event to `0` (silent), `1` (alarm), `native` (the game's sound) or a WAV file such as `sounds/lost.wav`. Put `|` between several files to get a random one. Add `_red` to an event's name for a different sound when you play PACT. `[objective:ALPHA]` sections set text and sound for one zone.

## Small changes
- **Airport:** planes show the seconds until they are ready.
- **Income** to one decimal place. In team games it shows your exact share.
- **Compass** letters on the minimap. Off by default: *PANELS > "Compass on the minimap"*.
- **Objective names:** ALPHA, BRAVO and so on for both sides, or the PACT list. *PANELS > "Objective names"*.
- **Weapon icons** react at once to the weapons-off order. The weapons themselves do not switch off any sooner.

## Sizes and files
*START > "Panel and rail size"* scales the unit panel and the rail. Only sound lists, separate PACT sounds, objective texts and a few technical values need `dui.ini` itself. Close the game before editing it.

# If something is wrong

**Let the mod check itself.** It works in a battle against bots; the self-test also works in a replay.

1. Switch on *START > "Developer tab"* and have a few of your units on the map.
2. On the tab **DEV**, click **START** beside "Self-test" or "Test everything", and close the menu.
3. Do what the list on the screen asks. For the self-test that is only to launch the battle. The full test also wants one unit of each kind your deck has, and four orders.
4. Once it says so, leave mouse and keyboard alone until it says FINISHED: a minute and a half, or about two and a half for everything.

It says what did not work, on the screen and in `dui.log`, and puts your settings back. Opening the options stops it.

**Before you report something**, set *DEV > "Detail of dui.log"* to NORMAL and play until it happens again. "Write dui-system.txt" adds what your computer is, without names or addresses; read it before you send it.

| Problem | Try |
|---|---|
| Nothing changed in the game | `version.dll`, `dui.dll` and `dui.ini` must be next to `WarGame3.exe`. On Linux, set the launch option from the README. The mod works only with game build 131544 |
| No orders, artillery rings or aircraft markers | Switch on *SIGHT > "Line of sight tool"* |
| An alert plays the game's alarm instead of its own sound | The folder `sounds` from the package must be beside `dui.dll` |
| No bell or binoculars | They need the event log and the rail, and one of your own units selected |
| A feature vanished mid-match | After three faults in five seconds the mod switches it off, and leaves it off at the next start. Delete `dui.fault` in the game folder to get it back |
| Anything else | [Report it](https://github.com/Karolcha100/DUI-karolcha-edition/issues) with `dui.log` from the game folder. If you have started the game again since, take `dui-previous.log`: that is the run before |

Everyone else can play without the mod. It shows only what your side already knows.
