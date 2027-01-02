# Multiplayer sync: what could break it, and what was checked

2026-12-30, build 131544. The game is lockstep: every client runs the whole simulation from the same orders, so a client
goes out of sync when its simulation state differs. A mod can cause that in five ways.

| Way | Check | Result |
|---|---|---|
| Writes to simulation memory | `fuzz-orders` / `fuzz-aircraft` compare the mock simulation before and after, 320,000 damaged worlds; `lint-sim-reads` | no write |
| Calls game code with side effects (random numbers, caches) | the reachable code of every game function called on the simulation side, disassembled: all stores that are not to the stack | the only global stores are the allocator's and first-use setup; no random numbers. Virtual calls were not followed |
| Changes the floating-point mode | the built DLL disassembled | no `fldcw`, `ldmxcsr`, `finit` or `emms` |
| A hook clobbers a register its caller still needs | 21 hooked functions: registers read at entry, and after every direct call | only `ecx` in, as the hooks take it; nothing used afterwards but the return value, which is passed on |
| Orders sent around the network | clicks end in the game's own paths (`0xCFFA10` for weapons, native selection and marker calls) | no order is built by the mod |

Compared with upstream `852908f` the changes add no patch site, and one game function is called that upstream did not call: the
path finder (below).

## The path finder

`incoming.h` asks `0xB48700` for the route of units that are bought but not there yet. That is the call every move makes
(`0xB81260`), on the thread the moves are made on. Why it cannot disturb the simulation:

- the finder object (`[world+0x2C]`, `TNavGraphPathFinder`) has no fields but its vtable;
- what it has visited, its queue and the nodes' costs are in a 0x1CC-byte context on its stack (`0xB26990`, `0xB257E0`,
  `0xB21B00`, `0xB23A10`), the route in the caller's result (`0xB42950` makes it, `0xB42C90` frees it);
- the terrain and road graphs are only read. `tests/check-route.py` runs the game's code in an emulator over a made-up map and
  records every store: stack, heap and result only, and the same answer when asked again. The allocators are stubbed there.

A solo match of 3:30 with a planned route, the bell and the binoculars in use gave the same hashes as its replay at all 21
moments (2026-12-31).

A network match on `v1.0-karolcha.6` (two players and two AIs, 24 minutes, 2026-12-31, the other player with the original DUI)
gave the same hashes as its replay at all 144 moments. Bought units' routes, Shift routes, squares and the sight fan were in use.

A network match (two players and two AIs, 2026-12-30) ran for at least 28 minutes, the other player without the mod, and
ended normally: no out-of-sync error, no fault in `dui.log`. The first
version of the hash had unit ids in it. Those are not the same on every client (ghosts of bought units take places in the same
table), so it differed from 1:00 on in the replay, while the changes fell in the same 10 s steps, a unit died in the same step
and both bomb runs had the same forecasts to 0.01 s. The ids are out now; the comparison made with that is above. `[debug] sync_log=1` (`sync_log.h`) is the end-to-end check: a hash of every unit's
position, damage and suppression every 10 s of game time, compared between a match and its replay, or between two
players' logs, by `tests/compare-sync.py`. If a match and its replay differ, watch the replay again with every feature off:
if that differs too, the replay itself does not reproduce the match and says nothing about the mod.

## Two computers, 2027-01-02

A match of two players with `v1.0-karolcha.14` against two computer players, one on Linux (Proton), one on Windows 10, `[debug] sync_log=1` on
both: all three numbers the same at all 70 moments up to 11:40 (`tests/compare-sync.py first.log second.log`).
