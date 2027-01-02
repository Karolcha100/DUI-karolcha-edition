# Changes in the Karolcha edition

Written for the author of the original DUI, so "you" and "your" mean fmdostoyevskiy.

Based on `852908f` ("Update README.md"), for executable build 131544. Each new feature has its own setting, on the
options page and in `dui.ini`. The LoS speed-up and the fixes to order lines have none.

The largest gain is in the LoS mesh, so that comes first.

## LoS mesh: up to 19x less CPU time per frame

The hidden-ground fill, grid and boundary were clipped and cut into grid lines again on every frame, although they only
change when a sweep is published.

| Case (host benchmark, hilly synthetic terrain) | Before | After | Quads before | Quads after |
|---|---|---|---|---|
| `grid_m=100`, `cells=512` | 4.77 ms | 0.29 ms | 165,583 | 90,279 |
| `grid_m=25`, `cells=512` | 8.22 ms | 0.43 ms | 339,179 | 133,372 |
| `grid_m=25`, `cells=256` | 3.91 ms | 0.26 ms | 176,481 | 81,339 |

These are per steady frame, with the engine's batch mocked. They are not in-game timings. Rebuilding after a new sweep
costs about the same as before.

**Drawing** (`src/los_record.h`)
- The finished quads are recorded once and replayed until the sweep, a layer or a setting changes.
- Collinear pieces of a grid line are joined into one quad while the line stays within 6 engine units under and 40 over
  the terrain mesh.
- Batches outside the camera's view are skipped, using the matrix `view.h` already keeps.
- If a mesh does not fit the recording (196,608 quads), it is drawn directly, as before.
- The fill may now also merge patches across shallow dips (up to 40 units, about half a displayed metre).

**Queries** (`los_ground_query.h`, `los_overlay.h`)
- When relief already hides a point, the obstacle and forest walk is skipped. A test compares 20,000 random cases with the
  full query: same answers.
- Terrain heights of the world-aligned lattice are kept between sweeps. Visibility is always queried again.

The cost is about 12 MB more static memory.

**Line of sight at full detail while moving** (`src/los_fan.h`, `[los] mode=grid`). A sweep asked the engine about every point, 2 to
2.5 us each, so a moving unit got a coarse grid and a resting one waited seconds.
- Everything a ray meets depends on its direction alone, apart from one height per kind of zone. The fan makes the engine's
  own line query once for each of 2048 directions and works out each point from that in about 55 ns.
- A direction takes about 4 us in the game, so a moving unit uses 1024. In a match with a 3 ms budget a full-detail sweep
  took 36 ms on average, 28 to 72.
- The rules match the game's own walk on 2400 emulated rays. Points of a resting unit are still settled by the engine.
- The mesh is turned into quads on its own thread (`src/los_builder.h`): 5 to 15 ms per sweep that used to hold up a frame.
- **Everything on the ground was drawn twice a frame**: a match has two tactical-feedback proxies, each with your render task,
  over one batch (360 draws a second at 180 fps in the log). The second is skipped, and alphas are raised to look the same.
  With both changes the player had 180 fps almost all the time, after 120 to 150 at the same settings.
- With several units selected, Alt shows the line of sight of one of them instead of the mouse (`los_selection_unit`): the first
  that can spot ground units, kept while it stays selected.
- The mesh ended at the unit's spotting range against Poor stealth (`los_detection_radius`), which for weak optics is far less than its
  sight limit. With `[los] range_m=3500` it goes on to that limit, and a lone ring marks the spotting range.
- A moving sweep was cut off after 100 ms, finished or not. With the fan that left whole patches out: 8 to 37% of the hidden ground in a
  test with a helicopter 104 m up. It now has up to 400 ms; in that test it took 62 to 211.
- Fixed: the building of a squad was never found, so its grid was that of the squad's centre. The LinkToDistrict module is the
  stack's, not the unit's: `B3A18A` turns the id into the stack's with `DAFE20` first (`src/los_garrison.h`, `unit_stack`).
- Infantry in a building (`src/los_eyes.h`) goes over the grid position by position with one fan, instead of asking the engine
  from every position for every hidden point. In a test with 40 positions the whole picture took 136 callbacks of 3 ms.
- Usually about 1% of the points compared with the engine differ, in one match 2.6%. For one vehicle on the move it was 5 to 12%
  for a few seconds, mostly shown as visible when the engine hides them; the cause is not known yet. The comparison always runs, and rests the fan
  for a few seconds when they disagree too much.

**One smooth surface, worked out away from the game's threads** (`src/los_world.h`, `src/los_smooth.h`, `[los] mode=smooth`, the default)
- Heights, zones and smoke are copied from the game once a match, in slices of 1 ms: 4.4 s on a map of 17.7 x 26.5 km, 48 s on a laptop (Core i5-10300H). Everything after that
  asks the game nothing but the unit's place, and a few points a round to compare. In matches about 0.3% of those differed.
- Since `.14` the copy holds the whole map (some 50 MB; about 100 MB with the rest). Before it was a window of 17.6 km, made again for the other end.
- A circle of 3500 m takes one thread about 18 ms in a match. `[los] threads` gives it up to four, but since `.14` only with the DEV tab on, as does a
  range under 3500 m (`dv_limit` in `src/dev_state.h`): otherwise it is one thread, and the picture reaches as far as anybody spots.

## New features

**Bomb markers** (`[aircraft] bombs=1`). A red X where your own or an ally's plane will bomb, with seconds to the drop
(`DROP`) and to impact (`HIT`), the bombs and HE, and the ally's name.
- The times come from the game's own release test (`0xD89DD0`), solved along the planned path.
- In 30 emulated runs of the original code the forecast drop was within 0.10 s.
- Bomb racks only (`TTurretBombardier`), and never for the enemy.

**Flight paths** (`[aircraft] path=1`, `helicopters=1`). White dashes with an arrowhead.
- Planes: along the planner's own arcs, at flight height.
- Helicopters: straight to where they were sent, at their height over the ground, then a fainter leg for each order queued with
  Shift (not yet seen in a match).

**Enemy aircraft warning** (`[events] enemy_aircraft=1`). An alarm, a log row and a banner beside the rail when your side
comes to see an enemy plane. The type is only named once the plane is identified.

**Orders always on** (`[orders] always=1`). Routes and arrows of all your units stay up without a selection.
`always_opacity=100` sets how strong those of unselected units are.

**Wide rail** (`[rail] wide=1`). SLT, OPT, WPN, FA and MESH get their own column and can stay on without Alt. They follow the
selected unit, or the first one of a stack. `wide=0` gives your slim rail back.

**Bell for watched units.** A button left of the unit panel (own units). While it is lit, a hit on the stack gives an alarm, a
log row and the banner, whatever the `offscreen_only` filter and thresholds say. It uses the damage hook you already have.

**Binoculars for watched units.** The same, for when that unit sees an enemy. It uses the game's record of who found the enemy
and, when that was another unit, your LoS query with the unit's optics. Only enemies the team already sees are considered.
On the way I found the final spotting test your `los-notes.md` was missing: `0xB58A90` (optics >= visibility `+0x24` x 2D
distance). It has no 15/14 factor.

**Pause and one-shot for both.** After one bell has rung the others stay quiet for `[events] watch_pause_ms` (10 s), and the
same among the binoculars; what is held back is still logged. `bell_once=1` / `binoculars_once=1` switch a stack's button off
after its first alert. Space follows the newest banner while it is up.

**Stacked banners** (`src/banners.h`). Up to five stand one under the other, each kind for its own time
(`[events] banner_aircraft_ms`, `banner_attack_ms`, `banner_contact_ms`, all 6000; 0 = none).

**Squares around targets** (`src/targets.h`, `[orders] targets=1`). A red square around each enemy that a selected unit's
turret is engaged with, reloading included. It is drawn only while the local team sees that enemy, since a turret may go on
aiming at one that is out of sight.

**Tile size** (`[labels] tile_scale=175`). Status and lock-on tiles scale apart from the label, and stay readable on small,
distant labels.

**Bought units on their way** (`[orders] incoming=1`). A dashed arrow in your side's colour, from where units you bought will
enter to where you sent them, until they appear.
- The game picks the entry point at the purchase and keeps it, so it is only read.
- The route comes from the game's own path finder (`0xB48700`), asked once per purchase with the values a real move uses. It
  keeps all its state on the caller's side; run in an emulator over a small map it wrote to nothing else.
- Own purchases only. The ghosts it starts from are never made for the enemy's.

**Shift orders along their route** (`src/queued.h`, `[orders] queued_routes=1`). Queued legs were straight. The same path finder is
asked once per leg, from where the one before it ends, within about 0.5 ms a refresh, and the answer is kept.

**Ruler.** A DIST button on the rail: two clicks, or a drag, give the ground distance in metres.

**Drawing** (`src/sketch.h`, `src/sketch_state.h`). A DRAW button on the rail with a toolbox: pen, highlighter, five colours, width, opacity, undo, redo, clear. The
UI thread takes the left button, the IA thread lays a curve over the ground under the mouse, the render thread draws it. It is kept in the
mod's own memory and never reaches the game or the network. It has a fault guard of its own (`drawing`).
Ctrl+Z and Ctrl+Shift+Z are taken from the one call that hands key events to the game's layers (`0x7CB6B7`), only while DRAW is on.

**Tile names** (`[labels] tile_name_ms=500`, 0 = off). Resting the mouse on a status or lock-on tile shows what it means, on
the battlefield labels and in the selection panel.

**Open when a match starts** (`[selection] start_airport=1`, `start_groups=0`, `start_3d=0`). Before, no tab was open and the
3D button kept its state from match to match.

**Reverse orders are violet** instead of burnt orange, which was close to a hunt's orange.

The violet, and the blue and red of the bought units' arrows, are not from the game's palette.

**True colours on the ground** (`src/los_mesh.h`, `[los] true_colours=1`). Everything drawn on the ground came out much lighter
than its value: this violet looked lilac, the blue almost white, pure red salmon. The game's line shader (`LoS.cg`) puts the
vertex colour out as linear light, and the post processing then raises the frame to 1/2.2. Its solid style also covers half of
the ground at most.
- Colours are now turned into light first and drawn with the shader's other style, which covers fully.
- White is left as it was, so the grid and the flight paths look the same.
- A model of the whole chain gives the colours seen in the screenshots to within a few units for red and violet.
- The brightness depends on the scene, so a middle value is used. Seen in matches, on Linux.

**Colours of your choice** (`src/colors.h`, `[colors]` in `dui.ini`, the options page's tab COLORS). 24 colours: each kind of order,
target squares, bought units, flight paths, bombing markers, artillery rings, hidden ground and its edge, the front armor cone,
the resupply radius and the ruler.
- A row has a field of 39 colours to click and RESET. Changes show at once. Any other colour goes into the file as RRGGBB.
- The defaults are the colours from before, except fast move (dark blue `1E2894`), reverse (violet `9A3DFF`) and attack-move (amber
  `FFB000`), which the edition's owner picked in the game. The artillery ring's darker and lighter shades follow the one picked; the ring
  itself is a brighter blue (an ally's: green), as the label colour it had is nearly black once it is shown as it is.
- Tried in the game, on Linux.
- Since v1.0-karolcha.13 detection rings and weapon rings have theirs too, on the tab RANGES with the widths of their lines, the
  size of their names and the look of the square around targets. The defaults are the colours from before,
  and wider lines: 200 % for weapons, optics and stealth, 150 % for front armor, where 100 % is your width.
  Tried in the game, on Linux.

**Markers readable from afar** (`[artillery] text_size`, `text_scaling`, `[aircraft] bomb_text_size`, `bomb_text_scaling`; 120 % and 50 %). The text of salvo and bombing markers had a fixed size on the ground and was
a few pixels high from a high camera. Now it grows as the camera goes up, at 100 % scaling enough for a least size on screen, and is drawn
  taller when the ground tilts away.
- The render thread sizes it again in every frame, so it changes smoothly while the producer runs 30 times a second.
- Its plate came out gray, for the reason under "True colours on the ground"; it is dark now, and denser.
- The X's arms, the ring's band and its outline have a least width on screen. The ring's radius stays the real one.
- Checked with a camera 300 m to 10 km away in the host tests, and seen in matches on Linux.

**Sounds of your choice** (`src/sound_choice.h`, the options page's tab SOUNDS). `[event_sounds]` could only be set in the file.
- Each of the 39 events has the game's cues, the `.wav` files of the folder `sounds` beside `dui.dll`, and what `dui.ini` had before,
  such as a list. They are
  chosen from a grid, the game's green and the player's blue. A choice plays at once and is saved; PLAY plays it again.
- The folder is made, and read, when the tab is opened. The game's own cues are only heard there during a battle.
- `_red` voices and `[objective:...]` sounds stay in the file. Choosing own files and hearing them has been tried in the game, on Linux.
- Eight sounds come with the mod, in `tools/wgmod/sounds` and the package's folder `sounds`: `air-alarm`, `unit-attacked` (the bell) and
  `enemy-detected` (the binoculars), made by the edition's owner. These three are the defaults of their events; the other five are
  there to pick.
- A file that is missing or cannot be played is now replaced by the game's alarm; before, the event was silent.

**Settings without a restart** (`src/live.h`). The options page marked 18 of your settings AFTER RESTART. Your hooks already read their
feature's flag on every call and forward to the game, for the fault guards; the switches now use that.
- All hooks are installed at the start, whatever `dui.ini` says. `live_end` notes which are in, and then follows the file.
- A few hooks had no such check, as they were only installed when wanted: panel, rail and minimap draws, the income text, the
  refit bar, weapon icons, zone names, and the parts of the labels. They have one now.
- A feature that faulted stays off until the next start. Objective names count from the next match.
- So `dui.ini` no longer keeps a feature's hooks out of the game, only what they do.
- New switches: `[rail] ruler`, `[events] bell`, `binoculars`, and `[los] several` (0: with several units selected the tool follows the
  mouse, as yours does).

**Options page in ten tabs** (`src/settings_layout.h`). HUD, BATTLEFIELD and EVENTS had grown to 59 rows between them. The tabs are now a column: START,
PANELS, LABELS, SIGHT, ORDERS, STRIKES, ALERTS, LOG, COLORS, SOUNDS. START repeats the eight switches of whole features
(`g_st_main`); the name of one leads to its tab. No key in `dui.ini` has changed.
- ALERTS repeats the sound rows of its three alerts in the same way.
- A dot marks what differs from the shipped settings, and RESET THIS TAB puts them back after a second click. The defaults come from
  reading the settings once from a file that does not exist (`load_settings`), so they are not written down twice.

**Self-test** (`src/selftest.h`, on the DEV tab). During a battle it selects own units, opens the LoS layers and the
ruler, flips every toggle and plays three alerts. It checks what can be told from the mod's side: faults, whether the rail, panel,
tabs and labels are drawn or gone, whether a LoS picture arrives, and each step's longest frame. It calls the same selection
function as your unit tabs and sends no orders. In a battle against bots on 2027-01-01 it went through 113 steps
without a problem; each feature was switched off and on in it.

**DEV tab** (`src/dev.h`, `src/dev_state.h`, `src/deck.h`, `src/sysinfo.h`, `src/log_level.h`), hidden until `[dev] tab=1`. Log level and size, a sync code on the screen, frame times,
a benchmark, the self-test and a full one, and a file about the computer. All of it is off as shipped and explained in `tools/wgmod/DEV-README.txt`.
- The full test reads the player's own deck from memory to say which units to bring. Layout, and the format of the armoury's deck codes: `tools/re/deck-notes.md`.
- The benchmark moves an imaginary observer round a square, so that every scene has the same sight to work out.
- First tried in matches on 2027-01-02, on Linux. That found false alarms in the tests, since fixed: the smooth line of sight was looked for
  in the wrong place, and the first stroke of a drawing was taken for one from the match before. The full test then went through its 249 steps without a
  problem, and the replay of that match gave the same numbers at all 21 moments.

**Arrow styles** (`src/line_style.h`, `[arrows]` in `dui.ini`, the options page's tab ARROWS). Pattern, number of arrowheads, width, strength and border for
twelve kinds of arrow, one line each in the file. The defaults are the edition owner's: as before, with a border, three heads
on a reverse and dots for planes.
- **The renderer now shapes the arrows** (`od_draw_line`, `od_draw_scaled`). The producer, 30 times a second, still works out routes, heights
  and samples, and publishes each pair's distance to the tip. Width, arrowhead, circle and pattern are worked out in every frame from that
  frame's camera, so `od_zoom` no longer has steps.
- Dashes far from the arrowhead would race along the line if the pattern grew evenly with the zoom. It doubles instead: every second period
  fades out while the others grow (`ln_piece`).
- Samples that lie on one line within 0.6 pixels are drawn as one stretch (`OD_JOIN`), which made 200 arrows of 2.4 km with borders eight times
  cheaper over even ground in a test: 0.12 ms instead of 0.97.
- Stretches off the screen are skipped, and after 60,000 pieces in a frame the rest is drawn plainly. `dui.log` has the time it takes
  (`orders: drawing over 3000 frames`): before the joining 0.13 to 0.37 ms on average in two matches.

**Whose line of sight** (`los_mark.h`, `[los] mark_unit`). With several units selected, a double ring around the one shown. While one stack is
selected and the tool is open, Tab steps through its units (`g_los_step`, by id); before, that Tab was left to the game.

## Changed defaults

The shipped `dui.ini` and the code's fallbacks follow the edition owner's own settings: `[los] opacity=50`, `grid_m=0`,
`[minimap] compass=0` and `[weapons] instant_icons=1` differ from yours.

## Fixes to existing code

- **Order lines from a high camera** (`src/orders.h`). A line was a fixed 5 m, which is less than a pixel from far away, and it
  broke up. It is now at least about 3 pixels wide; arrowheads, circles and dashes grow with it.
- **Holes in order lines with many units.** A stretch was left out while its ground height waited for the per-refresh budget.
  It is now drawn between its neighbours' heights, and every line gets its coarse samples first.
- **Long routes ended in a straight line.** `od_route` kept 129 waypoints and then the last one. It now reads up to 4096 and
  leaves out those that hardly change the line, down to 511. A road route in a match had 361 points.
- **Land, climb and descend orders drew a line to a meaningless point**, often at the edge of the map. They happen in place, so
  they are now a circle around the helicopter, or at the end of the move they are queued behind.
- A line shorter than the 177 m fade-in now reaches its full colour.
- **Unreadable options page** (`src/settings_layout.h`). The page shrank until its longest sub-tab fitted, which left the text
  about 8 px high on a small screen. It now keeps its size (`[panel] menu_scale=140`) and scrolls by whole rows, with the
  mouse wheel or a scroll bar. Numbers have sliders; a value is applied and saved on release.
- `[objectives] names`: `dui.ini` shipped `blue` but the code fell back to `0`, so `run-startup.sh` failed.
- `fuzz-orders` sometimes failed when a junk pointer landed in the test binary's own code. It now counts those as
  contained calls.
- Bomb racks no longer count as indirect-fire guns for the artillery ring while bomb markers are on.

## What has been tested

- All 17 suites in `tests/run-all.sh` pass, including the new `run-aircraft.sh`. `fuzz-orders` now also covers the aircraft
  code.
- About ten matches on Linux (Proton), mostly against the computer. The player confirmed that the features work, among them
  the stacked banners, the options page, the order lines, the squares and landing helicopters. One log has the 361-point route, a square
  around a target, both kinds of unit alerts, and no faults.
- In twelve bomb runs the drop came within 0.15 s of the forecast. The first impact came up to 3.6 s earlier than forecast,
  probably from scatter; after the drop the countdown uses the game's own impact ticks.
- **Not confirmed in a match yet:** the pause and one-shot settings, and the LoS speed-up measured in
  game. Later, `v1.0-karolcha.10` was played in one match against bots on Windows, without errors in its log.
  Drawing and the ready-made settings of `.11` were played on Linux against the computer, without errors in the logs.

**Multiplayer sync.** Two network matches have been played, each two players against two AIs. Both ended normally, with no
out-of-sync error and no faults in `dui.log`.
- 2026-12-30, at least 28 minutes, the other player without the mod.
- 2026-12-31, 24 minutes on `v1.0-karolcha.6`, the other player with the original DUI. Bought units' routes, Shift routes, the
  squares and the sight fan were in use. Positions, damage and suppression were the same in the match and its replay at all
  144 moments, and the replay file has both players' packets for every step.
- A later solo match of 3:30, with the bell, the binoculars and a planned route in use, gave the same hashes as its replay at
  all 21 moments.
- At the time of these matches the changes added no patch site, and the one game function DUI did not already call was the path finder.
  Added since: the movement interpolator (`0x982A30`, since `.10`) and the hand-over of key events (`0x7CB6B7`, since `.11`). Neither writes
  to the simulation.
- Fault injection, which now covers the squares too, found no write to the simulation. The DLL never changes the
  floating-point mode, and the hooks keep the registers their callers need.
- `[debug] sync_log=1` writes a hash of the simulation every 10 s, so a match can be compared with its replay
  (`tests/compare-sync.py`). Details and gaps: `tools/re/sync-notes.md`.

## For review

- Reverse-engineering notes: `tools/re/aircraft-notes.md` (bomb release, airplane and helicopter paths) and
  "Bought units" in `order-display-notes.md`, mouse input in `options-menu-notes.md`, and `sync-notes.md`.
- New sources: `src/aircraft.h`, `src/los_record.h`, `src/unit_watch.h`, `src/contacts.h`,
  `src/unit_ids.h`, `src/incoming.h`, `src/targets.h`, `src/ruler.h`, `src/sketch.h`, `src/sketch_state.h`, `src/banners.h`, `src/tile_names.h`, `src/sync_log.h`.
- New patch sites: none. The features run in the existing LoS, order and rail hooks, behind their own fingerprints and
  fault guard.
- The emulator check needs `pip install unicorn` and is skipped without it.
- Built with clang 22 here; your releases use 20.
