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

## Build

```sh
./build.sh        # needs clang and lld (LLVM 20 by default; set LLVM=/path/to/llvm/bin to change)
```

Produces `build/version.dll` (32-bit, no CRT).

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

None of the features change the simulation, so multiplayer sync shouldn't be affected (untested).
Reverse-engineering notes and helper scripts are in `../re/`.
