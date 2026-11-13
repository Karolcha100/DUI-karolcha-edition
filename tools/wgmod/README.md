# wgmod

HUD tweaks for Wargame: Red Dragon, loaded into the game as a `version.dll` proxy.
Only works with `WarGame3.exe` build 131544. On any other build it checks the code it patches, finds a mismatch, and does nothing.

## Features

- **Morale number**: the selected-unit panel shows the unit's suppression value instead of CALM / WORRIED / SHAKEN / PANICKED,
  in the colour the game uses for that state. `wgmod.ini` switches between raw points and a percentage of the unit's max.
- **Airport countdown**: planes being refuelled / rearmed / repaired in the airport panel show the seconds until they're
  ready (white digits on a dark box, top-right of the plane icon) instead of the sliding progress bar.
  The refuel / rearm / repair icons stay. `[airport] countdown=0` in `wgmod.ini` brings the bar back.
- **Label morale colour**: the unit name on battlefield labels blends from its normal colour to yellow at 25 % of
  max suppression, orange at 50 % and red from 75 % (the game's morale thresholds), for every unit you can see.
  It uses the exact suppression published by the morale-number feature; if that feature is disabled it falls back
  to the four morale states. `[labels] morale_colour=0` turns it off.
- **Instant weapon icons**: the weapons-off order now flips the selected unit's weapon buttons straight away, as
  clicking a single weapon does, instead of about a second later. Only the icons change: the weapons themselves
  switch off at the same moment as before (one network turn later, for either method). `[weapons] instant_icons=0`
  turns it off.

Each feature checks its own patch sites, so a mismatch disables only that feature.

The **selected-unit panel redesign** is in progress. `[panel] redraw=1` replaces the panel with the new layout
(see *Panel redraw* below); set it to 0 to keep the game's panel. For the game's own HUD font, put `bombard.ttf`
next to `version.dll` (see *Panel font*); without it the panel uses its built-in font.

The **ground line-of-sight overlay** is available with `[los] enabled=1`. Select one ground unit or
helicopter and hold Alt. Purple shading marks hidden ground; visible ground stays clear. Fire Pos. is
not required. The orange ring follows the unit's live ground sight limit, including optics, sight
modifiers and helicopter altitude, before hills and forests shorten it. It is not a weapon range ring
or a guarantee of detecting concealed enemies. Release Alt to hide it.

The default stationary grid has 512 cells across the diameter, about 14m spacing for 3500m sight.
A coarse preview refines progressively. Moving units use a 64-cell grid that refreshes repeatedly;
after 400ms without movement the finer grid returns. Each sweep freezes its sight point for consistent
queries, and the previous result stays visible during refresh. This introduces a sampling delay while
moving. Terrain vertices stay at their actual world coordinates. Heights and visibility between
samples are interpolated; coarse triangles can cross steep relief before refinement arrives.

`[los]` exposes only `enabled`, `cells` (even 16..512), `opacity` (1..100), and `budget_us` (1000..10000).
The default 3000us query budget and 512-slot cap apply per cursor update; one engine call can exceed
the budget. `cells=256` trades stationary detail for faster refinement. Sight determines the radius.

The game helpers supply terrain, obstacle, forest and optics calculations. Query work runs after the
existing IA cursor callback. An independently owned render task consumes copied geometry, with no
simulation queries or pointers on the render thread. The tactical UI proxy removes its task before
freeing resources. Code fingerprints disable the feature if the expected game code does not match.

The earlier Fire Pos. overlay was tested successfully on native Windows. Alt-only activation and
moving-unit updates have local regression coverage; native Windows validation is still pending.
The ground target's sight offset uses the stock game data (0,0,520 engine units); data mods changing
that offset require a corresponding code change. The old probes, test shapes, tracing and compatibility
modes have been removed.

## Build

```sh
./build.sh        # needs clang and lld (LLVM 20 by default; set LLVM=/path/to/llvm/bin to change)
```

Produces `build/version.dll` (32-bit, no CRT).

`sh package.sh` builds `build/wgmod.zip`, containing the DLL and an INI with the overlay enabled.
The source INI leaves the overlay disabled by default.

`sh tests/run-los.sh` runs the current query, producer, mesh and task-lifecycle regression checks.
They cover hills and cover/forest costs, ground/helicopter optics, minimum range, engine allocation
cleanup, slow movement and stopping, Alt/selection clears, query budgets, missing terrain, live sight
radius and tactical conversion, progressive enumeration for every supported grid size, full-density
visibility against a separate oracle, conservative mesh reduction, both index formats and allocation
bounds, contention/staleness, and render-task ownership. The Linux harness uses a below-4GB stack for
the game's 32-bit pointer fields. Mocks do not establish native Windows ABI or game safety.

## Install (Windows)

1. Close the game. Back up any existing mod `version.dll` and `wgmod.ini`.
2. Copy `build/version.dll` and `wgmod.ini` next to `WarGame3.exe` in the Windows game folder.
3. Launch normally. `wgmod.log` appears next to the exe. No launch options are required.

Alternatively, extract `build/wgmod.zip` and copy both files beside `WarGame3.exe`; its INI enables
the overlay. Select one unit and hold Alt. No Fire Pos. command or special launch option is needed.
To uninstall, remove the copied `version.dll` (or restore your backup).

## Install (Steam + Proton)

1. Copy `build/version.dll` and `wgmod.ini` next to `WarGame3.exe` in the Steam install.
2. Steam → Wargame: Red Dragon → Properties → Launch Options: `WINEDLLOVERRIDES="version=n,b" %command%`
3. Start the game. `wgmod.log` appears next to the exe and records what was hooked.

To uninstall, delete `version.dll` (and remove the launch option).

## How it works

### Morale number

The simulation keeps each unit's suppression in its damage module (`+0x190`, float), but only publishes
the 0–3 morale state to the UI. The DLL hooks:

| Address | Function | Change |
|---|---|---|
| `0xC95E00` | damage module: recompute morale from suppression | afterwards, publish a packed value (state, suppression, max) in the UI snapshot's state field |
| `0xCA04C0` | damage module: publish all fields to UI snapshot | same, so fresh units show 0 |
| `0x11DE900` | selection panel: set morale label | let the game set colour + word for the state, then replace the text with the number |

### Airport countdown

The airport module counts each plane's remaining refuel / rearm / repair steps (one per 0.2 s logic tick) and
publishes `floor(max(steps) × 0.2)`, the whole seconds until the plane is ready. The airport panel turns that into
`done = 1 − remaining / first_remaining` and animates a bar with it. The DLL hooks, all on the UI side:

| Address | Function | Change |
|---|---|---|
| `0x120AFC0` | plane icon: start refit bar `(T0, done)` | remember `T0 × (1 − done)` = seconds left for that icon |
| `0x120CF90` | plane icon: draw | while refitting, skip the bar for this call, then draw the number with the game's rectangle drawer (5×7 pixel font) |

The number is the game's value + 1, so it counts down like a timer (3, 2, 1, ready): the game rounds down, and
otherwise the last second would show 0.

### Label morale colour

Battlefield labels are built from `CompanyLabel` UI elements; the name is a text element that asks one function for
its colour every time it's drawn. The hooks:

| Address | Function | Change |
|---|---|---|
| `0x9B4930` | label instance: push state to its UI elements | remember which label owns which element holder |
| `0x11B7A60` | label element holder: colour for an element slot | for the two name slots, tint the game's colour by morale |

To get from a label to its unit's morale, it follows the lookups the game's own selection handler does: the label's
selection proxy holds the unit id, the unit map (in-game selection handler, global `0x201DF18`, → logic holder
`+0x15C` → logic → `+0x2C`) turns that into the UI-side unit, and its damage module carries the morale field (packed
with suppression by the morale-number hooks). It checks that the unit's label module points back at the same label
before using the value, and gives up on any pointer that lands inside the exe image instead of the heap. Merged labels (several units on one
label) take the colour of the label's own unit.

### Instant weapon icons

Clicking a weapon and the weapons-off order both send the same network action (`0xCFFA10`), so the weapons switch
at the same time either way: one lockstep turn later. The click just doesn't wait: the button flips its own state
at once and bumps a pending counter, so the panel's next refresh doesn't overwrite it with the old state. The
order does neither, so its icons wait for the simulation to report back.

| Address | Function | Change |
|---|---|---|
| `0x11CEB15` | weapons-off order: send for one unit (call to `0xCFFA10`) | call a wrapper that sends, then updates that unit's weapon buttons the way a click does |
| `0x11E0040` | selected-unit panel: update | remember the panel (its weapon components are at `+0x124`) |
| vtable `0x1A01210[0]` | selected-unit panel: destructor | forget it |

### Panel redraw (in progress)

The new panel follows the "fixed frame" mockup: 600 × 82 px at 1× whatever the stack size, centred on the game
window at the bottom of the game's panel (whose own rectangle is off centre), styled like the game's HUD (olive
panels, pale green text and borders, weapons as buttons that turn grey when off). Weapons go across the top (name,
**real** rounds left / full load summed over the stack, the current salvo and its reload countdown with one unit,
how many units of a stack are empty, *REARM* when all are, an ammo line), units below (type name, then one chip per
unit with health segments and exact health, morale in four bands with the suppression number, veterancy rank and
progress, fuel). In combat a fire panel floats above each firing weapon with a row per unit: hit chance, aim bar,
salvo bar and the time to the next shot (the reload or aim countdown, else the rounds left in the salvo), *EMPTY*
for a unit out of that ammo. The reload countdown is exact (sim stock); the aim countdown starts from the ammo's aim
time (`TempsDeVisee`) when aiming is first seen, since the game's panel only gets coarse aim steps. Supply vehicles
show their supply in the weapons row; unarmed units have no weapons row and no veterancy. Health segments are grouped
(2, 5, 10... points each) when one per point wouldn't fit. Command units get a CMD tag before the name. Sections
whose UI module is missing are left out rather than shown as zero (seen for selections with small positive ids, which
look like unit cards rather than units on the map). Spotted enemy units are untested. The game's weapon icons are
textures and are left out.

Clicks: the game's own buttons, which the redraw doesn't draw, are moved onto the new panel every frame
(`src/panel_buttons.h`): the unit info button (looking glass) onto the unit name, the weapon toggles onto the weapon
columns. The supply toggles (repair / refuel / rearm) and the transported-unit button stay where the game puts them
for now; `[panel] dump=1` logs the panel's widget tree to map them.

The data comes from `src/panel_model.h` (addresses and fields in its header comment): the UI modules the game's panel
reads (damage, experience, fuel, supply, weapons), the unit's descriptor modules (name token, health shown at full
health), the game's localisation lookup for the name, and the sim stocks for real ammo, salvo and reload, found
through the weapon manager's UI bridge (`0xDAF8F0` is hooked to map bridge → manager). The layout is
`src/panel_layout.h`, pure drawing from that model.

The selected-unit panel (`TUIWargame2InGameHUDSelectedCompanyInfoPanel`) is laid out in C++, not NDF, so the redesign
hides it and draws a new one in its place. Its draw, vtable slot 2 at `0x11E3EE0`, runs the panel update `0x11E0040`,
then (if shown, HUD scale > 0 and drawable) fills a background with the game's rectangle drawer and draws every child
widget through `0x10C4B90`. The panel's screen rectangle is at `+0x14`, the HUD scale comes from the style object
(`0x117CDD0` on `+0xC0`, virtual 0), and the rectangle drawer clips to `[ctx+0x34]`.

| Address | Function | Change |
|---|---|---|
| `0x11E3EE0` | selected-unit panel: draw | run the update so the child widgets keep their data, skip the vanilla drawing, draw ours, move the vanilla buttons onto it |

Text uses no texture: glyphs are 4-bit coverage bitmaps (8 to 28 px), and each horizontal run of equal coverage is
one rectangle. The built-in font is Noto Sans SemiCondensed SemiBold (OFL), baked by `fontgen.py` into
`src/panel_font.h`. The hook logs the panel rectangle, scale, clip rectangle and draw time to `wgmod.log`;
`[panel] dump=1` also logs what the panel shows.

#### Panel font

The game's HUD font is Bombardier (Apostrophic Labs), `assets\fonts\bombard.ttf` in the game's `Data.dat`. Its
licence doesn't allow re-releasing it modified, so wgmod doesn't ship it. With `bombard.ttf` next to `version.dll`
(`[panel] font`, `font_face`), the first panel draw renders it at every size through GDI (`AddFontResourceExA` with
`FR_PRIVATE`, `GetGlyphOutlineA` with `GGO_GRAY4_BITMAP`; `src/panel_gdifont.h`) and uses it instead; if the file is
missing or GDI picks another face, the built-in font stays and `wgmod.log` says why. To get the file:

    tools/wgtool/wgtool extract "<game>/Data/WarGame/PC/48574/Data.dat::assets/fonts/bombard.ttf" bombard.ttf

(or download Bombardier from its author's site).

One FillRect per rectangle measured ~3.4 µs each in game (10.6 ms for a 3159-rectangle test pattern): every call
looks up a layer, a batch manager and a batch, then allocates 4 vertices. With `[panel] batch=1` (default) the
rectangles are queued and sent as one vertex batch per frame instead, the way FillRect `0x10D7860` builds its own:

| Address | What | Used as |
|---|---|---|
| `[ctx+0x40]->vt[0x28]` | layer for a rectangle | once per frame, for the union of all our rectangles |
| `0x10E2F90` | UI batch manager of `[ctx+0x40]` | once per frame |
| `0x10E3370` | batch for (vertex format `*0x200E298`, material `[drawer+0xC]`) | once per frame |
| batch `vt[0]` / `vt[2]` | allocate vertices + indices / commit | per chunk of up to 1024 quads |
| `0x96DDF0` | context 4×4 transform, when `[ctx+0x30]` is set | applied to every vertex, as FillRect does |

Vertices are 16 bytes (`x, y, z = 1, colour 0xAARRGGBB`); indices are 16- or 32-bit as the batch says. If a lookup
fails, the hook logs it and falls back to one FillRect per rectangle. `tests/run-panel.sh` renders the panel from
sample stacks (one unit, one unit firing, four units firing, supply trucks, a 300-point ship, an unarmed command
car) at 1× and 1.5× on the host with the built-in font, both ways
(the batched one by rasterising the vertex and index buffers), checks they're identical and writes the images to
`build/panel-*.ppm`.

None of the features change the simulation, so multiplayer sync shouldn't be affected (untested).
Reverse-engineering notes and helper scripts are in `../re/`.

### Line of sight

The implementation and decoded engine addresses are documented in [the LOS notes](../re/los-notes.md).
The entry point is `src/los.h`; it installs the cursor and UI task-lifecycle hooks. Ground queries,
sampling, mesh submission and task ownership are kept in separate headers. The runtime keeps bounded
failure logs and setup messages; experimental traces and per-sweep profiling are absent.

The render callback reschedules its task every frame, including while Alt is released. The initial
Alt-only implementation omitted this: its task could run once before Alt was pressed, then stop even
as query frames were published. The lifecycle regression now covers delayed Alt presses, repeated
release/press cycles and cancellation of queued callbacks on proxy destruction.
