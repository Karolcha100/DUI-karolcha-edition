# Weapon firing gates and native progress bars

Static analysis of `WarGame3.exe` build 131544, 2026-11-13. SHA-256:
`5eaa6d6168c9570ff9789bffb3b2cc16fd908be61263b12fcc1e8b2f09efc75d`.
Addresses are preferred executable virtual addresses. No native playtest was
performed. This maps the traced firing path, not every unit/order state in the game.

## A completed bar is not permission to fire

The final turret firing predicate at `0xD8E020` requires:

- an active weapon at turret `+0x80`;
- the target/weapon eligibility result at turret `+0x88`;
- the turret-specific readiness result at turret `+0xB5`;
- turret state `+0x84` equal to 3 or 6.

`0xD8B320` calls that predicate, updates the stock with `0xCEF3F0`, then
checks `0xCE1F60` before dispatching the shot through `0xD87E80`.
`0xCE1F60` requires stock state 3, 5 or 6, weapon state other than 1,
and no firing-disable flag at weapon `+0x69`.

## Missiles can defer the start of reload

The ammunition property registration at `0xC2FC95` identifies ammunition
`+0xF7` as `IsFireAndForget`. At `0xCE1830`, projectile type 5 follows the
missile creation path. `0xCE19A3` adds the projectile ID to the weapon's
outstanding-missile vector only when `IsFireAndForget` is false. Its count is
weapon `+0x28`; `0xCD1BD0` tests whether that count is nonzero.

The shot path at `0xCDEFA0` / `0xCDF136` calls the normal stock shot handler
`0xCD7580` immediately for ordinary / fire-and-forget shots. For a non-fire-and-
forget missile it instead calls `0xD9AE70`: the shot is removed from loaded
stock `S+0x08`, added to outstanding stock `S+0x04`, and stock state `S+0x28`
becomes 3. This path does not start a fresh reload clock.

At `0xCEF3F0`, when stock state is 3 and the weapon's outstanding-missile
count reaches zero, the game calls `0xCD7580` with the completion argument set.
That reaches `0xD9AFA0`, removes outstanding ammunition, and schedules the
shot/salvo delay. `0xD9AE90` also defers scheduling while stock `S+0x04` is
nonzero. Shared stocks therefore matter as well as the current weapon.

This is a distinct phase before timed reload, not simply a reload timer that
has elapsed while another independent firing condition remains false. Do not
equate any missile in flight with a universal prohibition on every further
shot: loaded salvo rounds, shared stock, and turret states also participate.

## Other firing gates found

| Gate | Evidence |
| --- | --- |
| Weapon switched off / firing disabled | Weapon state tested by `0xCE1E80` and `0xCE1F60`. `TCriticalEffect_DisableShoot` apply/remove (`0xC5AE60` / `0xC55B90`) reaches `0xDAF630`, which sets/clears weapon `+0x69` through `0xCEA470`. |
| Cannot fire in motion | `0xCE1050` combines mounted-weapon `TirEnMouvement` (`+0x1C`, registration `0xCE4FBB`) with weapon `+0x68`. `0xD892CC..0xD892FD` checks the movement module when firing in motion is unavailable. `TCriticalEffect_DisableShootInMotion` reaches `0xDAF670` / `0xCEA480` to change `+0x68`. |
| Unit damage/status restrictions | `0xD89256` calls the damage module's virtual `+0x58`, `0xC95BF0` for `TModernWarfareDamageModule`. It rejects three status flags (`+0x1C7`, `+0x1D1`, `+0x1C6`), plus a unit-category/morale combination. The individual status flag names were not fully mapped in this pass. |
| No valid target or target category | `0xD891F1` and `0xD89300..0xD8937C`; candidate filtering through `0xDA2C70` checks target validity, target flags and a positive applicable weapon range. |
| Outside minimum/maximum range | `0xD8944D..0xD8953B` reads both bounds and compares squared distance. |
| Target visibility / blocked direct shot | `0xD8957E..0xD895BC` checks target visibility unless the applicable override is set; `0xD895C2..0xD89600` calls the direct-fire obstruction test `0xBB21F0`. Indirect ammunition follows a separate branch. |
| Turret/hull alignment | Virtual turret `+0x58` supplies the additional readiness byte. Two-axis turrets use `0xDA0630` -> `0xDAB3F0`; the angular movement at `0xDAB1C0` returns ready only within the angle tolerance. Infantry and hull-mounted turrets have their own checks (`0xDA0480`, `0xDA0860`). |
| Empty stock / shot or salvo reload / aiming | Stock predicates `0xCE1EC0`, `0xCE1F60`; turret state machine at `0xD8DC30`. These remain separate from the gates above. |
| SEAD target has no enabled radar weapon | At `0xDA2D44`, ammunition `Guidance == 2` requires the target's weapon manager to contain an enabled weapon with ammunition `Guidance == 1` (`0xDA2DC2..0xDA2DE0`). The native trait builder at `0xCBE54D` labels value 2 `SEAD`; value 1 follows the `RAD` trait branch at `0xCBE56F`. This is a target-radiation check, not a requirement for a friendly illuminator. |

These are firing gates; their presence does not establish that they pause,
restart or defer the stock's reload clock. No additional non-missile analogue
of the outstanding-missile reload hold was established in this pass.

## Native aim and reload display during guidance

`0xD8FD20` publishes turret state and bar values. Its table at `0xD90178`
maps states 0/1 to aim 0, state 2 to timed aim progress, and states 3/4/5/6
to aim 100 (`0xD8FE30`). The post-shot path at `0xD8B3B5..0xD8B438` tests
outstanding missiles and enters state 4. That is direct evidence for the native
aim signal staying fully complete while guiding. The native widget consumes
the published aim/reload values at `0x11DEE9F` and `0x11DEF20`; exact visual
appearance still depends on its display conditions.

The reload publisher `0xCE5A00` uses timed progress only for stock states 1/2;
it returns progress 1 for states 3/5/6, including the outstanding-shot state.
Thus even a native full reload value is not proof that a shot can occur.

## Implemented panel statuses

The panel now models the outstanding-shot phase separately. `pm_real()` does
not run a stale countdown or synthesize a loaded salvo while stock state 3 has
outstanding ammunition. `pm_fire_status()` additionally reads the displayed
active weapon's outstanding-missile count. GUID fills the reload track white
and replaces its number slot, including while the last missile is in flight.

ALGN uses the active turret's cached eligibility/readiness results, requires an
assigned target and matching active weapon, and is limited to two-axis and
hull-mounted turret vtables. Missing unit-status data, physical firing blocks,
or failed target eligibility do not produce ALGN. No simulation update or
rotation routine is called to derive this display. `pm_aim()` retains the
independent native aim clock.

The pre-aim weapon labels are MOVING, DISABLED and STUNNED. MOVING combines
the native movement restriction predicate with the mounted weapon's ability
to fire on the move and its movement-disable critical flag. `panel_status.h`
mirrors the native module lookup's two spans, checks the full object ID to
reject recycled entries, and reads the movement getter's fields without
invoking the movement updater. Unknown movement predicates produce no label.

The stun flag is now mapped: damage module `+0x1C7` is set by `0xC9EFF0`
after `0xC9FD4D..0xC9FD9C` compares accumulated stun damage to descriptor
`StunDamagesToGetStunned` at `+0x44` (registration `0xC9D719`). Damage flags
`+0x1C6` and `+0x1D1` also block firing; they receive the generic DISABLED
label. The latter is set by `TCriticalEffect_Disrupt` (`0xC5B13A`).
STUNNED takes precedence over DISABLED, then MOVING, per unit and per card.
DISABLED and STUNNED tint the card and replace its name/ammo with the highest-
priority reason across the stack. MOVING is a small muted label beside the
weapon name, preserving the normal background and ammo. The card's size and
click rectangle stay unchanged.
Manual weapon-off suppresses these labels. Additional sim statuses are only
collected for own/allied units. Target-specific range states are not displayed.

Host regressions cover the classifiers, current/pending module lookup and
recycled IDs, deferred reload, mixed stacks, native input, and both render
paths. Native Windows playtesting of the new status signals remains pending.
