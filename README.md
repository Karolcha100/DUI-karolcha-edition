# DUI (Dostoyevsky UI), Karolcha edition

A version of [fmdostoyevskiy's DUI](https://github.com/fmdostoyevskiy/dui) with more for aircraft, units you keep an eye on, and measuring. It is based on the code after v1.0 and contains everything the original does. It is not an official release: please report problems with it [here](https://github.com/Karolcha100/DUI-karolcha-edition/issues), not to the original author.

**[Download the latest version](https://github.com/Karolcha100/DUI-karolcha-edition/releases/latest)** · [How to install it](#installation-and-configuration)

## New in this edition

### Aircraft
A red X marks where your or a teammate's planes will bomb, with the seconds until the drop and until impact. White lines show the flight paths of your planes (dotted) and helicopters (dashed), a helicopter's Shift orders included. When your side spots an enemy plane, you get an alarm and a banner.

<img width="700" alt="A bomb marker counts down to the hit; the tank beside it is stunned, with stripes on its label" src="docs/screenshots/30-bomb.gif" />

<img width="1000" alt="The dotted flight path of a Tornado that has dropped its bombs, and their marker: five seconds to the hit" src="docs/screenshots/31-plane-path.jpg" />

### Bell and binoculars
Two buttons beside the unit panel. With the bell on, you are told when that unit is attacked. With the binoculars on, you are told when it sees an enemy. Alerts stack up beside the rail, and Space takes you to the newest.

<img width="560" alt="The binoculars and the bell, both on, at the left edge of the unit panel" src="docs/screenshots/32-bell-binoculars.png" />

<img width="340" alt="Two banners beside the rail warn of enemy aircraft" src="docs/screenshots/33-banners.png" />

### What your units are firing at
Select a unit and a red square marks each enemy it is firing at.

<img width="917" alt="A red square around the M1 Abrams that the selected helicopter is firing at" src="docs/screenshots/05-target-square.png" />

### Orders you can read from any height
Order lines and arrows keep their width when you zoom out, stay whole with many units on the move, and follow the road all the way on long drives. The orders of all your units can stay on screen. Units you have bought get a dashed arrow along the way they will take, until they arrive.

<img width="1000" alt="Orders of many units from a high camera: moves, attack-moves, helicopters and two mortar salvos" src="docs/screenshots/34-orders.jpg" />

<img width="900" alt="A bought transport that has not arrived yet: a dashed line along the road it will take" src="docs/screenshots/35-bought-unit.jpg" />

<img width="977" alt="Arrows on the battlefield: a violet reverse with three arrowheads, a dashed amber attack-move, a dark blue fast move along the road" src="docs/screenshots/19-arrows.png" />

### Smooth line of sight
Hidden ground is one surface whose edge glides along with a moving unit, worked out on processor threads of its own. It reaches up to 7000 m. You can also have it as a grid, or point by point from the game as in the original.

<img width="760" alt="The smooth line of sight follows the mouse over fields and a river" src="docs/screenshots/21-smooth-los.gif" />

### Drawing on the map
**DRAW** on the rail gives you a pen, a highlighter, five colours, undo and redo. Only you see the drawing.

<img width="760" alt="Drawing with the highlighter: a circle around a tank, and an arrow to it" src="docs/screenshots/39-drawing.gif" />

### Your own arrows, colours and sounds
Pick the style, arrowheads and colour of every kind of order from samples. Each of 39 events can have its own sound, one of the game's, one of the eight that come with the mod, or a `.wav` file of yours.

<img width="800" alt="The ARROWS tab: a list of arrows, each with a sample of its style" src="docs/screenshots/38-arrows-tab.png" />

<img width="800" alt="The sounds to pick from: the game's in green, those of the mod and your own in blue" src="docs/screenshots/51-sounds-grid.png" />

### Rings the way you like them
Width and colour of weapon ranges, optics, stealth and front armor, with a colour for each of a unit's weapons. The rings move along with the unit, planes included.

<img width="1000" alt="Weapon ranges of an AH-1W Supercobra: one ring each for its TOW 2, its gun and its Sidearm missiles" src="docs/screenshots/53-weapon-ranges.jpg" />

### Ready-made settings for older computers
BEST, BALANCED or OLDER PC on the first settings tab. OLDER PC works the line of sight out with fewer points and pictures, and only selected units show their orders. Hidden ground is drawn to 3500 m with all of them. If the frame rate drops while the line of sight is open, also switch *SIGHT > "Mode"* to GRID: on a laptop with built-in graphics that brought it from about 45 back to 60, which the ready-made settings alone did not.

<img width="760" alt="The START tab: BEST, BALANCED and OLDER PC under Performance, the cost bar above" src="docs/screenshots/23-ready-made-settings.png" />

### Ruler and always-on layers
The side rail has a second column. Exposure, optics, weapon ranges, front armor and the line of sight mesh can stay on without holding Alt. **DIST** measures the distance between two points.

<img width="720" alt="The ruler: a click on a tank, and the distance in metres follows the mouse" src="docs/screenshots/36-ruler.gif" />

<img width="1000" alt="The front armor cone of a tank, kept on without Alt" src="docs/screenshots/37-front-armor.jpg" />

### Smaller things
- An options page with larger text, scrolling and sliders
- Hold the mouse on a status tile to see what it means, and set the tiles' size apart from the labels
- Reverse orders are violet, so they no longer look like attack-move orders
- Choose which tabs are open when a match starts
- A DEV tab with a benchmark and self-tests, hidden until you switch it on

<img width="800" alt="The options page: a column of tabs, and ALERTS with a switch, banner time and sound for each alert" src="docs/screenshots/48-alerts.png" />

<img width="463" alt="The name of a status tile: LOW MISSILES" src="docs/screenshots/11-tile-name.png" />

The basics are in the [guide](#guide) below, and [GUIDE.md](GUIDE.md) explains every feature: first the ones new here, then the original ones. [CHANGES.md](CHANGES.md) lists every change, with what has and has not been tested. [CHANGELOG.md](CHANGELOG.md) has what each release brought.

### Multiplayer
You can play against people who do not have the mod. Two network matches of 28 and 24 minutes stayed in sync to the end, one with a player without the mod and one with a player using the original DUI. The replay of the second gave the same simulation at all 144 moments compared. Please report any out-of-sync error, with your `dui.log` from before the next launch.

## Guide

This covers what is new in this edition. For everything on screen, see [GUIDE.md](GUIDE.md).

Every setting named here is in the game: options menu (from the main menu, or Escape in battle), then the **DOSTOYEVSKY UI** tab in the top right corner. It works and is saved at once, without starting the game again.

The page scrolls with the mouse wheel or the bar on its right. Drag a slider or click − and + to change a number; a dragged value counts when you let go. If the text is too small or too large, change "Size of this menu" under START.

### Bell: tell me when this unit is attacked
1. Select one of your units. Two small buttons appear at the left edge of the unit panel, at the bottom of the screen. The lower one is the bell.
2. Click it. It turns orange, which means it is on. It covers every unit of the selected stack.
3. When the unit is hit, on screen or not, you get a sound, a banner with a red edge beside the right-side rail ("Under attack: LEOPARD 2A4") and a row in the event log. While the banner is up, **Space** takes the camera there.
4. After that one alert the bell goes out. Click it again for the next time, or click it earlier to switch it off.

If you switch off "Bell off after the first attack" (see below), it stays on: it rings at the first hit, again when the unit is hit after 10 quiet seconds, and every 30 seconds of a lasting attack. It goes out when the unit dies.

### Binoculars: tell me when this unit sees an enemy
The button above the bell, used the same way. You are told what was seen ("Contact: SCOUT sees T-72 +2", where +2 means two more), and **Space** takes the camera to the enemy.

- What the unit already sees when you switch it on is not reported.
- An enemy counts as new again once the unit has not seen it for 30 seconds.
- It is about this very unit, not your team. Another unit seeing the same enemy does not set it off.
- Planes only count when this unit was the one that found them.

Good uses: a recon unit at a forest edge, or a lone unit watching a road.

### Settings for both
All under ALERTS:

| Setting | What it does |
| --- | --- |
| Pause between their alerts | After one bell has rung, all other bells stay quiet for this long (10 s of game time). The binoculars do the same among themselves. The log still gets every row. |
| Bell off after the first attack | The bell rings once and goes out. Click it again for the next time. On by default. |
| Binoculars off after the first enemy | The same for the binoculars. On by default. |

If the buttons are missing, the event log (LOG) or the right-side rail (PANELS) is off, or the selected unit is not yours.

### Banners beside the rail
Enemy aircraft, attacks and contacts each put up a banner, a new one under those already there, up to five. How long each kind stands is set under ALERTS, "Banner shown for", from 3 seconds to a minute. OFF leaves only the sound and the log row. **Space** goes to the newest banner that still stands.

### Ruler
1. Click **DIST** on the right-side rail.
2. Click two points on the battlefield, or press at one and drag to the other. The distance is shown in metres, the same distance weapon ranges go by.
3. Click again to measure anew, or **DIST** to stop.

While it is on, left clicks do not select units. Right clicks still give orders.

### Line of sight and ranges without holding Alt
The left column of the rail: **SLT** (how far away the unit can be spotted), **OPT** (how far it spots), **WPN** (weapon ranges), **FA** (front armor), **MESH** (line of sight). Click one to keep it on for the selected unit; a bar marks it. Click it again to switch it off. Holding Alt works as before.

### Planes and helicopters
Nothing to click. Give a bombing order and a red X appears at the target: **DROP** counts down to the release, **HIT** to the impact. `~` means an estimate, `--` that it cannot be told yet, as while the plane still takes off. White dashes are the flight path. Each can be switched off under STRIKES.

### Orders and units on their way
All under ORDERS:

- "Orders of all your units, always" keeps every route on screen, selected or not. "Strength when not selected" makes those you have not selected fainter.
- "Bought units on their way" shows where a unit you bought will enter and the way it will take: a dashed arrow, tinted blue if you are on the left of the score, red if on the right.
- "Shift orders along their route" draws queued orders along the way the unit will take. Off, they are straight lines.

### What a unit is firing at
Select a unit and a red square marks each enemy it is firing at or reloading for. Enemies your side does not see are not marked. Switch: ORDERS, "Square around their targets".

### Status tiles
Rest the mouse on a small tile beside a unit's label for half a second to read what it means. Under LABELS, "Tile names after" sets the time or switches this off, and "Tile size" the size.

### What is open when a match starts
PANELS, "TABS ON THE LEFT". The airport tab opens once you have planes. It shares its place with the control groups, so only one of the two shows.

## About the original DUI
tldr: A mod for Wargame: Red Dragon to improve the UI and port features from Warno.
- Fully compatible with vanilla multiplayer
- Line of sight tool, like in Warno
- Visible orders, like in Warno
- Scrollable event log with configurable audio notifications
- Much more intuitive unit view UI
- Clearer unit labels
- Compact side UI
- Planes show exact repair times
- Artillery salvos from you or your teammates leave a clear marker
- See exact decimal income in team games
- Wanted to be able to see the morale effect of an artillery strike without clicking on each unit individually?

Slopcode warning: vibe coded with Claude.

## Features of the original

### Line of Sight Tool
Hold down Alt to see a mesh showing the unit's exact line of sight. Double tap to toggle, or left click on the ground to freely move it around. If you additionally use the sidebar redesign (see below) you also get access to rings showing your unit's stealth/optics thresholds, weapons range, supply units' supply, and a cone showing the direction of armored units' front armor.

Note: with several units selected it shows one of them. Pick a stack in the unit panel, or press Tab before you hold Alt, to see another. Layers clicked on in the sidebar without Alt stay on for the same unit.

<img width="1000" alt="Line of sight of a transport: the ground it cannot see is shaded, a ring marks its spotting range" src="docs/screenshots/40-line-of-sight.jpg" />

### Visible orders
Move/unload/attack/whatever orders will now visibly show on the ground, including queued orders. Styles/logic ported from Warno. No more wondering if your transports are about to travel through an ATGM killzone unintentionally.

<img width="760" alt="Orders on the ground: moves, a helicopter's path and mortars firing" src="docs/screenshots/47-orders-close.jpg" />

### Redesigned unit view UI
Wargame's HUD is actually really good out of the box (unlike Warno's) but there are still certain things that are either arbitrarily hidden from the player, unclear, or require you to have a pre-existing understanding of game mechanics to interpret correctly. All that's been fixed:
- See a unit's exact morale numbers (only for your own team)
- See exact second numbers when a unit is aiming/reloading (no more guessing how much of an ATACMS's 240 second reload you have left from the aiming squares)
- See when a unit is aligning it's turret before aiming
- See exact ammo/salvo counts that Eugen hides by default
- Muted color palette for healthy stats and bright one for damaged ones, so urgent things pop out immediately
- It now takes the same amount of space regardless of how many units are selected

<img width="700" alt="The unit panel of two vehicles firing: each gun's aim in percent and seconds, ammunition, strength and fuel" src="docs/screenshots/41-unit-panel.gif" />

### Redesigned siderail
The base game's right side of HUD is atrocious. It takes up an enormous amount of space and never goes away, despite that most of the space is functionally useless. That part has been replaced with a slim siderail with an optional collapsible player list. The player list also clearly separates surrendered players from ones in-game and highlights players with high ping.

### Improved unit labels
Base game's unit labels were done quite well, but certain things were inefficient.
- Instead of the easily-missable panic indicator, units now have a morale ring surrounding the label.
- The low ammo/health/fuel indicators have been slimmed down
- The aiming indicator has been redesigned, and is much easier to make out now.
- Crits now show a one-word description indicating exactly what the effect is instead of a lore-friendly-but-abstract effect
- Stunned units now have a dashed label, with a timer indicating the duration of the stun

<img width="900" alt="Unit labels: lock-on tiles beside them and the word HARDENED after a hit that did nothing" src="docs/screenshots/42-labels.jpg" />

<img width="560" alt="A stunned tank: stripes on its label" src="docs/screenshots/43-stunned.jpg" />

### Improved multi-unit selection
Redesigned the UI for multi-unit selection. Now, it shows you unit health and actions, stays out the way, and allows you to select the same kinds of unit easily and quickly. Also, shows graphically view your command groups.

<img width="350" alt="The UNITS tab: two kinds of units, the strength of each stack and what it is doing" src="docs/screenshots/44-units-tab.png" />

### Artillery ring
When either you or a player places down an artillery order, a ring is put on the map, showing the radius, exact number of shots, HE, and travel time for each round. No more having to remember where exactly you placed the order down.

<img width="630" alt="Two mortar salvos being aimed: rounds, damage and seconds left under each ring" src="docs/screenshots/46-artillery.gif" />

### Event log
A fully configurable events/notification system that lets you see all important events at a glance and control if they make a sound. Custom sounds are supported, with a good deal of configurability. Yes, you can make exact voice-acted lines for when a specific objective is taken now.

<img width="507" height="550" alt="image" src="https://github.com/user-attachments/assets/491b2b6b-fcd6-4592-b766-744f511ed45c" />

### Airport panel shows exact seconds until planes are resupplied
Self-explanatory.

<img width="350" alt="The airport tab: 51 seconds until the F-15D is ready" src="docs/screenshots/45-airport.png" />

### Point counter shows decimals points for income/stored points in team games
Self-explanatory.

### Minimap shows NESW markers
Self-explanatory.

### Use consistent objective names on both blue and red
Redfor uses a really stupid adaptation of the Russian phonetic alphabet for objective names. Not only does this complicate communication, it's not even immersive since the names are adapted however Eugen felt like it and the order of the letters is still based on the English alphabet. Use all-NATO objectives for both sides, or all-PACT if you hate yourself I suppose.

## Installation and configuration
1. Download `dui.zip` from the [latest release](https://github.com/Karolcha100/DUI-karolcha-edition/releases/latest).
2. With the game closed, copy `version.dll`, `dui.dll`, `dui.ini` and the folder `sounds` into the game's installation folder. In Steam: right-click the game > Manage > Browse local files.
3. **Linux (Steam + Proton) only:** in Steam, open the game's Properties > Launch Options and enter `WINEDLLOVERRIDES="version=n,b" %command%`. The mod does not load without it.

To update, copy the new files over the old ones. Leave `dui.ini` out if you want to keep your settings; anything new then uses its default. Sounds of your own in `sounds` stay, unless they have the same name as one of the mod's. To uninstall, delete the files.

Due to legal restrictions, I am not allowed to redistribute the game's font with this mod. A placeholder (Noto) is used by default. If you want the mod's fonts to match the game's, also download the Bombardier font from [this link](https://www.dafont.com/bombardier.font) and place BOMBARD_.ttf into the game's folder.

All the features are configurable and can be enabled/disabled at will in the game (options menu, **DOSTOYEVSKY UI** tab) or by editing `dui.ini`. Nearly everything is on by default. The exceptions are the minimap compass and the match start and end rows in the event log. Edit to your liking.

## Future plans
What may come next is in [ROADMAP.md](ROADMAP.md).

## Stability and Disclaimer
The original mod has received fairly thorough testing from about a dozen individuals throughout its development. What this edition adds has been played by one person in a handful of matches on Linux, and on Windows by another in two matches and a short battle against bots. One of them was online, Linux and Windows together, and stayed in sync. Due to the intrusive nature of how it works, it may cause bugs, crashes, corruption, etc. Your use of the mod is at your own risk. Please report bugs in this edition [here](https://github.com/Karolcha100/DUI-karolcha-edition/issues).


## Credits
- [fmdostoyevskiy](https://github.com/fmdostoyevskiy) made the [original DUI](https://github.com/fmdostoyevskiy/dui), which most of this mod still is.
- [Karolcha100](https://github.com/Karolcha100) came up with this edition's features and tested them in the game.
- Claude, Anthropic's AI model, wrote this edition's code and documentation.
