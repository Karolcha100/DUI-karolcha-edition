# Artillery shells: flight time, impacts and scatter

Static analysis of `WarGame3.exe` build 131544, 2026-12-12. It answers the open questions in
`tools/wgtool/flight-time-spec.md` and gathers what the artillery salvo marker needs
(canvas "Artillery order marker"). No native playtest yet; *To confirm in game* lists the checks.
`tools/re/flight_time.py` is a Python transcription of the flight-time code below.

Units: native NDF distance. 26 native = 1 RTS metre; displayed (tactical) metres = RTS metres x 0.35,
so 1 displayed metre ~ 74.29 native. Sim time runs in 0.2 s ticks (`[[0x201D318]+0xD0]`).

## TAmmunition field offsets

Decoded from the property registration `0xC2F780..0xC30060` (`push offset; push 0; push name; call`).
Known fields land where the code already uses them (PorteeMaximale +0x6C, TempsDeVisee +0x58,
NbrProjectilesSimultanes +0xD8, NbTirParSalves +0xDC).

| Off | Field | Off | Field | Off | Field |
|---|---|---|---|---|---|
| +0x50 | WeaponCursorType | +0x94 | AngleDispersion | +0xC4 | TempsAnimation |
| +0x54 | Puissance | +0x98 | tan(AngleDispersion), derived at `0xC2852B` | +0xC8 | NoiseDissimulationMalus |
| +0x58 | TempsDeVisee | +0x9C | DispersionAtMinRange | +0xCC | HitRollRule |
| +0x5C | TempsEntreDeuxTirs | +0xA0 | DispersionAtMaxRange | +0xD0 | TempsEntreDeuxSalves |
| +0x60 | TempsEntreDeuxFx | +0xA4 | CorrectedShotDispersionMultiplier | +0xD4 | SupplyCost |
| +0x64 | min of all min ranges (derived) | +0xA8 | RadiusSplashPhysicalDamages | +0xD8 | NbrProjectilesSimultanes |
| +0x68 | max of all max ranges (derived) | +0xAC | PhysicalDamages | +0xDC | NbTirParSalves |
| +0x6C/+0x70 | PorteeMaximale/Minimale (ground) | +0xB0 | RadiusSplashSuppressDamages | +0xE0 | AffichageMunitionParSalve |
| +0x74/+0x78 | ...TBA | +0xB4 | SuppressDamages | +0xEC | ProjectileType |
| +0x7C/+0x80 | ...HA | +0xB8 | RayonPinned | +0xF1 | TirIndirect (byte) |
| +0x84/+0x88 | ...Projectile | +0xBC | FX_vitesse_de_depart | +0xF5 | FX_tir_sans_physic |
| +0x8C/+0x90 | ...Bateaux | +0xC0 | FX_frottement | +0xF6 | FX_tir_tendu |
| | | | | +0xF7 | IsFireAndForget |
| +0xF9 | IsSubAmmunition | +0x100 | MissileDescriptor | +0x11C | RandomDispersion |

Range getters by target kind: max `0xC2BB60`, min `0xC2BA70`. The kind is the shot context's +0x64:
1 boats, 2 ground, 3/4 TBA, 5 HA, 6 projectile, anything else ground (table `0xC2B4C0`).

Stock 131544 (`everything.ndfbin`, 205 artillery entries: TirIndirect, ProjectileType 1, no missile):

| Field | Values |
|---|---|
| speed | 55000 (129 entries), 43000 (30), 36000 (24), others 32000..70000 |
| drag | 0.01 (182), 0.001 (18), up to 0.08 |
| FX_tir_sans_physic, TempsAnimation | never set |
| FX_tir_tendu | set on 4 entries |
| NbrProjectilesSimultanes | 1, except 2 entries with 2 |

## Shot path

1. **Turret fire.** `0xD8800F..0xD88219` pops the next shot context (0x48 bytes) from the weapon's
   list at `W+0x0C`/`W+0x10` (`0xCD5250`). It fires `min(NbrProjectilesSimultanes, 0xCE3430)` projectiles
   through `0xCDEF60`, then copies the context to turret `+0x30..+0x77` (`0xD8821E`). So the last shot's
   context, including its scatter radius at context +0x44 (turret `+0x74`), stays readable on the turret.
2. **Aim point and flight time.** `0xCDEF60` → `0xCE0290` → `TAmmunition::0xC2BBB0`, which dispatches by
   ProjectileType (jump table `0xC2BE4C`). Types 1 and 2 go to `0xC2BE70`, which calls `0xC2AF60`. Its result
   is +0..+8 the impact XYZ, +0x0C..+0x10 the velocity, +0x14 the flight time. The scatter offset (context
   +0x20..+0x28) is added to the impact point **after** the time is computed, so scatter never changes
   the flight time. `0xC2BBB0` finally adds TempsAnimation (+0xC4) to the time. `0xCE0290` replaces
   Z with the terrain height (`0xBB0EC0`) for target kinds <= 2.
3. **Scheduled impact.** `0xCE1830` (non-missile branch) → `0xCF7FE0` on the projectile manager
   `[0x203C328]`. That appends a 0x68-byte record to the manager's `+0x2C` data / `+0x30` count
   (+0x44 = earliest tick) with:
   `impact tick = now tick + ceil(5 x flight time)` (`0xCF8015..0xCF8068`; 5.0 at `0x193DE20`, `ceil` import).

| Record | Meaning |
|---|---|
| +0x00 | ammunition |
| +0x04, +0x08 | handles, presumably target and shooter |
| +0x14..+0x1C | launch XYZ |
| +0x20..+0x28 | impact XYZ |
| +0x2C..+0x34 | impact XYZ copy |
| +0x38..+0x40 | delta |
| +0x44 | horizontal distance |
| +0x4C | impact tick |
| +0x5C | serial |
| +0x60 | flight time in seconds |
| +0x64 | 7 |

   The save/replay serializer at `0xCF602F` writes `+0x4C − now` and the fields after it.

**Spec question 1: damage waits for the shell.** There is no simulated projectile: damage is a scheduled
event at a fixed tick. Shells already fired can be read exactly from this queue; prediction is needed only
before the shot.

## Flight time (spec questions 2-5)

`0xC2AF60` with the 3D distance `D` from the launch point to the aim point:

- `D > 1.5 x max range` for the target kind: `t = clamp(D / speed, 1e-4, 20)` (the long-range branch).
- Otherwise `0xC2C7E0`, iterated with the target's predicted position (`0xB4FF00`), which does nothing
  for a static ground point. `0xC2C7E0` takes one of two branches:
  - `FX_tir_sans_physic` set: `t = D / speed`.
  - Otherwise: `0xF23A80(speed, drag, (d, dz), FX_tir_tendu)`, where `d` is the horizontal distance and
    `dz` the target height minus the gun height. FX_tir_tendu is passed on but never read.

`0xF23A80`:

- Below `d = 0.001`: `t = 1e-4`.
- Otherwise, repeat the launch-angle solve; on failure, `speed x= 1.2` (`0x195D774`).
  - **The game raises the shell speed until the target is reachable.**
  - If `speed²` overflows (> 3.06e38): `t = D / 75000`.
- On success: `t = −ln(1 − drag x d / vx) / drag`, where `vx` is the horizontal launch speed
  (0.2 s if `vx − drag x d < 1e-4`).

`0xF26D90`, the launch-angle solve:

- **Motion model.** Linear drag `a = g − k v`, with `g = −3000` native/s² (`0xC53B8000`) and `k` = FX_frottement:
  - `x(t) = vx(1 − e^(−kt))/k`
  - `z(t) = (vz − g/k)(1 − e^(−kt))/k + (g/k)t`
- **Iteration.** Newton on the angle θ, starting at 0, or at `atan2(dz, d)` when the target is lower.
  - Each step: `Δθ = (dz − z(T)) / (dz/dθ)`, using the analytic derivative from `0xF26FD0..0xF270BE`.
  - θ is capped at 1.5677 rad by moving 0.9 of the way towards the cap.
  - It stops when any step is ≤ 0.0005 rad, or after 16 iterations once the miss is < 1.5.
- **Failure.** It fails, triggering the speed increase above, when `vx − k d < 1e-4` or `dz/dθ ≤ 0`, i.e. past
  the angle of maximum range. Starting from 0, Newton converges on the **low arc**.
- **Height difference (question 5).** It solves against the target point's height (`dz`), not the terrain
  along the path.

Emulated times (displayed km → s; `*` = speed raised):

| Shell | 2 km | 6 km | 10 km | 12 km | 15 km | 18 km | 22 km | 26 km | 30 km |
|---|---|---|---|---|---|---|---|---|---|
| 55000, drag 0.01 | 2.7 | 8.7 | 16.5 | 15.7* | 22.0* | 20.3* | 29.2* | 25.3* | 32.9* |
| 43000, drag 0.01 | 3.5 | 12.2 | 19.6* | 17.4* | 17.6* | 23.0* | 22.2* | 29.1* | 25.4* |
| 36000, drag 0.01 | 4.3 | 12.1* | 19.3* | 17.3* | 17.4* | 22.8* | 22.0* | 28.7* | 25.2* |

Because of the 1.2x speed steps, the time is a sawtooth in distance, not monotonic. A display must use
the formula, not a speed-only estimate.

## Scatter radius (spec question 6 and the marker's ring)

`0xC961B0(ammo, shooter, shot context, distance)` returns the scatter radius. Let `f` be the position in
the range band:

```
f    = clamp((distance − minRange) / max(1, maxRange − minRange), 0, 1)
base = (DispersionAtMinRange + (DispersionAtMaxRange − DispersionAtMinRange) x f
        + tan(AngleDispersion) x distance) x M38 x shooter+0xA4
```

- `minRange` and `maxRange` come from the range getters, by target kind.
- `M38` is a float from shooter module `[0x201E6A0]+0x38`, vtable `+0x60`.
- `shooter+0xA4` is a per-unit float.

ProjectileType 1 then multiplies by:

- the experience-level record's `+0x44`. The record is at `[0x2026C0C]+0x2C`, indexed by module `+0x68`'s
  `+0x10 − +0x14`, clamped;
- one of two factors, chosen by `0xA737B0(target, shooter's owner)`:
  - if the target is not an enemy of the shooter, or is visible to the shooter's side
    (`target+0x140`, `0xBA5850 ≥ 1`): CorrectedShotDispersionMultiplier x `G` when the multiplier is > 0,
    otherwise 1.0;
  - otherwise: `G`.

  `G` is the global `[0x203DD08]`, copied at `0xCBA42D` from a constants descriptor's +0xA0.

The shot planner `0xC9FDE0` (called from `0xC9FFF0` at `0xCA0177`; the turret calls `0xC9FFF0` at `0xD881AF`):

- multiplies that radius by a hit-roll factor: `(1 − min(1, p)) x 10`, with `p` from HitRollRule (+0xCC)
  vtable `+0x2C`, or `max(0, ctx+0 − ctx+4) x 10`;
- adds the target's size and splash when a target unit exists;
- stores the result at context +0x44;
- generates the offset in `0xC8EF40`.

What is settled and what is not:

- **Scatter vs flight time (question 6).** Scatter never changes the flight time.
- **Radius.** The game's own radius for the last shot can be read at turret `+0x74`. A radius before
  the first shot needs the hit-roll factor, which is not yet pinned down.
- **Offset shape.** Uniform disc or otherwise, inside `0xC8EF40`; not read yet.

## Fire at position

All attack-type orders carry only a target id:

| Token | Parameter class |
|---|---|
| Attack2 (+0x28) | `TAttackOrderParameters` (`0xCFAE1A..0xCFAE71`) |
| Shoot (+0x30) | `TShootOrderParameters` |

Firing at the ground therefore targets a ground fake object (`FakeTargetInGeoDB`, the target kinds 2/3 in
`los-notes.md`), and the aim point is that object's spatial position. Which token the client sends for a
ground click is still to see in game.

## Salvo data for the marker

- **Rounds left.** Stock `S+0x08` (units left in the salvo) / `S+0x10` (units per shot), against
  `S+0x14` shots per salvo (`panel-notes.md`, confirmed in game 2026-11-12).
- **Aim.** Turret state 2 plus the aim clock `T+0x28`/`T+0x2C` (`label-notes.md`). The aim takes
  TempsDeVisee (+0x58) x the modifier at `0xCE0F20`, and repeats after every salvo.
- **Shots.** Shot interval TempsEntreDeuxTirs (+0x5C); salvo reload TempsEntreDeuxSalves (+0xD0).
- **Rounds in flight and landed.** Projectile-manager records whose shooter handle is the unit;
  a round has landed once `+0x4C ≤ now tick`.
- **HE value.** Presumably PhysicalDamages (+0xAC). The weapon card's source was not traced; check one
  card in game.

## Confirmed in game (2026-12-12)

From the marker's diagnostics (`wgmod.log`): one single-gun stack (PhysicalDamages 15, TempsDeVisee 20, speed
55000) and a four-gun stack (PhysicalDamages 3, TempsDeVisee 4, speed 36000). Both had default experience and
fired at the ground.

1. **Impact queue.**
   - Record `+0x08` is the shooter's unit id: every round matched its gun. `+0x04` is the target id (`0xFFFFFFFF`
     once the target is gone).
   - Shells land on `+0x4C`.
   - `+0x60` agrees with `flight_time.py`: 4.21 s logged, 4.21 s predicted at the gun's mean distance of
     146000 with dz −154.
   - `+0x44` is the scattered distance, not the aimed one: it differs per round while the flight time stays
     the same.
2. **Scatter.**
   - Turret `+0x74` read 0 throughout, so it is not the last shot's radius. The shot context `0xC9FDE0` fills is
     a local of the caller (`0xD881AF` passes frame addresses).
   - Logged rounds (the first 48, all corrected): the largest distance from the aim point is 0.80 x the
     corrected radius. For 7800/7800 with no corrected multiplier (x 1), the base is 7976 and the widest
     impact 6377. For 10400/20800 (corrected multiplier 1, so x G either way) it is ≤ 0.77 over 4 rounds.
     The 0.80 is the hit-roll factor `(1 − min(1, p)) x 10`, the experience record's `+0x44`, or both, at
     default experience.
   - Many impacts sit right at 0.8R, so the offset is not a uniform disc.
   - `G` ≈ 2.0 at run time: the 10400/20800 gun had a planner radius of 23205 against a base of 11613.
   - The user saw corrected shots land inside the ring of 94c0202, and uncorrected ones outside it. That
     build always assumed the corrected path, but uncorrected shots get x G.
3. **Corrected or not** (`0xA737B0`, called from `0xC963EA` on the target with the shooter's team object):
   - corrected when the target's owner (`target+0x24` → team `+0x5C`) is not the shooter team's enemy
     (`0xA635E0`, relation 2);
   - otherwise, corrected while the shooter's team sees the target. `0xBA5850` on `target+0x140` gives 2 when
     the visibility's side (`[+0x10]+0x3C`) is that team or an ally, else byte `+0x28 + 16 x team`; ≥ 1
     counts as seen;
   - no visibility component means uncorrected.

   The marker makes the same test each frame (`ar_corrected`) and logs every change with the target owner's
   team, the relation and the sight value.

   A ground fake target's owner is team 0x17. The relation table (`[0x2025F94]+0x24`) has `[+0x28]` rows of
   20 bytes (as `0xA64F30` copies it), each with `[+0x10]` entries at `[+0xC]`, so it holds more than 20 teams.
   The first build of the test stopped at team 20 and read "relation 0" for 0x17, so it called every ground salvo
   corrected. In the next log, salvos landing at x1.6 of the corrected radius (= 0.8 x G) were logged as
   corrected, and the ring widened only as those rounds landed. `ar_relation` now keeps to the table's own bounds.
   If a relation cannot be read, the test leaves the shot as "not known" and the ring takes the uncorrected radius.
4. **Fire-at-position order.** A ground click sends **Shoot** (+0x30). The target is a `TUniteFakeTarget`
   (vtable `0x19A94E4`). Its ids are recycled: in the test, 12 orders used only 4 and 5, and an order often
   got the same id as the one before (back to back 4, 4). So stack + target id does not name an order: the
   first build missed every order that reused the id of one whose salvo had landed or was still in the air
   (serials 25-32 in that log: 8 rounds without a marker). An order fires one salvo; there is no repeat.
   The marker now ends a gun's order when the gun is seen off it (no attack order, another target, or the
   ground target moved), and logs a reused id and a moved target once.
5. **HE value.** The marker shows PhysicalDamages rounded (3 and 15). Not yet checked against a weapon card.

Still open:

- smoke rounds in the queue;
- the hit-roll factor at other experience levels and morale (the marker logs each salvo's widest impact
  against the formula);
- a unit target.
