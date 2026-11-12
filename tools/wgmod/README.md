# wgmod

HUD tweaks for Wargame: Red Dragon, loaded into the game as a `version.dll` proxy.
Only works with `WarGame3.exe` build 131544. On any other build it checks the code it patches, finds a mismatch, and does nothing.

## Features

- **Morale number**: the selected-unit panel shows the unit's suppression value instead of CALM / WORRIED / SHAKEN / PANICKED,
  in the colour the game uses for that state. `wgmod.ini` switches between raw points and a percentage of the unit's max.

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

The simulation keeps each unit's suppression in its damage module (`+0x190`, float), but only publishes
the 0–3 morale state to the UI. The DLL hooks:

| Address | Function | Change |
|---|---|---|
| `0xC95E00` | damage module: recompute morale from suppression | afterwards, publish a packed value (state, suppression, max) in the UI snapshot's state field |
| `0xCA04C0` | damage module: publish all fields to UI snapshot | same, so fresh units show 0 |
| `0x11DE900` | selection panel: set morale label | let the game set colour + word for the state, then replace the text with the number |

The simulation itself isn't changed, so multiplayer sync shouldn't be affected (untested).
Reverse-engineering notes and helper scripts are in `../re/`.
