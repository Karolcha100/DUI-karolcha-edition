# Aircraft: bomb release, flight paths

Static analysis of `WarGame3.exe` build 131544, 2026-12-30, for `tools/wgmod/src/aircraft.h`. The ballistics and the
drop test were run from the executable in an emulator (`tests/check-aircraft.py`). See *Seen in game* for what a match has
confirmed. Units as in `shell-flight-notes.md`; a sim tick is 0.2 s.

## Bombs

- Every bomb rack is a turret of class `TTurretBombardier` (vtable `0x19BEAC0`, 94 descriptors in `everything.ndfbin`).
  All of their ammunition is ProjectileType 4, with TirIndirect, TempsEntreDeuxTirs 0.2 s and drag 0.15..0.45.
  Weapons on other turret classes, missiles included, get no marker.
- Turret virtual `+0x58` (the readiness byte `T+0xB5`) is `0xD8ADA0` here, which asks `0xD89DD0(now)`:
  - `T+0x120` target, `T+0xC0` its position, `T+0x80` weapon, `T+0xB8` the plane;
  - position module (key `+0xAC`): position `+0x30`, velocity `+0x3C`;
  - a salvo under way keeps going (`0xCE1310`, and the last drop at `T+0x1F0` less than an interval + 0.4 s ago);
  - otherwise `0xF271B0(&t, &{range, z}, &{vh, vz}, drag, -3000, dz, 20)` gives the fall from here, and the predicted
    impact is `position + heading x range`;
  - `half = floor((shots - 1) x interval / 0.2) x 0.2 / 2`, `shots = max(1, bombs / NbrProjectilesSimultanes)`;
  - it drops once `|impact + v x half - target|` stops shrinking, i.e. **the middle of the salvo is laid on the target**,
    and the impact is within `half x speed + 10750` of it. A single drop: within 10750 (squared, `0x19BECE4`).
- `0xF271B0` halves 0..20 s ten times and interpolates. Motion: `x = vh(1-e)/k`, `z = (vz+g/k)(1-e)/k - (g/k)t`, `e = exp(-kt)`.
- Impact: `0xC2BBB0` sends type 4 to `0xC2C130`, the same solution from the plane's velocity. The shot is taken to be
  scheduled in the projectile queue like a shell (`shell-flight-notes.md`): record `+0x08` the plane, `+0x4C` the impact tick.

So, flying `along` to the target: first drop in `(along - range) / speed - half`, first impact a fall later.

## Movement: `TMouvementHandlerAirplane` (vtable `0x19BA120`, 0x390 bytes, key `+0xA8`)

| Offset | Field |
|---|---|
| `+0x164` | state: 3 no path, 4 along the path, 5 after a target (others not mapped with certainty) |
| `+0x170` / `+0x190` | position / velocity of the flight model |
| `+0x1D0` | the path, `TTargetAirplane` (vtable `0x19BE148`), or null; set by virtual `+0xB8` (`0xCE99A0`) |
| `+0x2CC` | target id in state 5 |
| `+0x378` | planner nodes, `std::deque`: proxy `+0x37C`, map `+0x380`, map size `+0x384`, first `+0x388`, count `+0x38C` |

`TTargetAirplane`: `+4` u16 loops, `+6` u16 current item, items `+0x14`, count `+0x18`, 0x44 bytes each (`0xD7BFC0`). Item:
`+0` type (0 a point, 2 chase the target), `+4` XYZ, `+0x28` target id, `+0x2C` its position and `+0x38` its velocity,
refreshed every tick (`0xD83770`).

Planner node, 0x28 bytes (`0xCF4EB0`): XYZ, unit direction `+0xC`, speed `+0x14`, `+0x18` the item reached there or -1.
Consecutive nodes are joined by the circle that leaves the first along its direction (`0x530720`); a straight is the
same with no turn. `0xCDA8B0` keeps at least four nodes ahead and drops those passed.

## Helicopters: `TMouvementHandlerHelicopter` (vtable `0x19BA3FC`, key `+0xA8`)

`+0x160` state, `+0x174` position, `+0x1BC` the path or null (virtual `+0xB4` reads it, `+0xB8` = `0xCE9E00` sets it). The path
is `TTargetHelico` (vtable `0x19BE2B0`, 0x28 bytes, `0xD73BB0`): `+0xC` XY direction to end in, points `+0x20` (XYZ, 12 bytes
each), count `+0x24`. An order puts only its end point there (`0xCD6E10`). The points' Z is not used by wgmod.

## Who sees what

- Each unit's scanner module (`TReverseScannerWithIdentification`, vtable `0x19B7044`, 0xA4 bytes, key `+0xB8`
  ScannerControllerName) belongs to the unit being looked for. `0xCAA1D0` goes over the hostile teams and, per team, over
  their candidate observers (36-byte records, `0xCA4B10`), the last identifier first.
- `+0x20 + 4 x team`: the unit that identified it for that team (`0xCAA581`). `+0x10` a vector (data `+0x18`, count `+0x1C`):
  units that made it out without identifying it (`0xCAA494`). The search stops at the first that identifies, so other
  units that also see it are not recorded.
- **The final test**, `0xB58A90`: the record's optics (`+0x1C`, from `0xCAAAD0`) >= the target's visibility module `+0x24` x 2D
  distance (`0xBA54E0`), then the line of sight `0xAEE990`. This is the comparator `los-notes.md` had not located. It has no
  15/14 factor, so that calibration must come from one of the operands.

## Orders

A plane's order is its stack's front group (`order-display-notes.md`): AirplaneShoot carries `TShootOrderParameters`,
AirplaneAttack `TOrderWithTargetParameters` (`0xCFADF0`). An AirplaneAttack group's token reads None, so the marker goes
by the parameters' class.

A sortie's queue is AirplaneTakeOff (id 0x20) with the attack behind it; the attack comes to the front only seconds before
the drop, so the marker looks through the queue.

## Seen in game (2026-12-30, one player, no opponent)

- Racks, targets, paths and the projectile queue were all found; no faults.
- Forecast for the first run: drop in 2.90 s, impact in 10.20 s, i.e. a 7.30 s fall. At the drop the queue gave 7.40 s.
- The attack was in front 2.5 to 7.7 s before the drop (4 runs), which is when the X first showed in that build.

## Seen in game (2026-12-30, against the computer)

- Five runs: the first bomb left within 0.11 s of the forecast made 6 to 12 s before (e.g. 12.34 s foretold, 12.40 s taken).
- First impacts came 0.2 s late to 3.1 s early (0, 2.8, 0, 3.1, 0.5 s early, roughly). Early ones are taken to be scatter:
  `0xC2C130` adds it to the aim before `0xF23A80` solves the flight time, so a bomb scattered short falls sooner. Not
  traced further. After the drop the marker shows the queue's own ticks.
- A helicopter's path: one point, whose Z was 4052 below the helicopter's own at 7750 over the ground.
- An enemy plane was reported.

## To confirm in game

- whether passed points leave a helicopter's list (only single-point paths seen);
- the dashes while evacuating;
- whether the cursor hooks run while the mouse is over the HUD (markers and pinned layers would pause otherwise).
