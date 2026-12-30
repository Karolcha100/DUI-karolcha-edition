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

Compared with upstream `852908f` the changes add no patch site and call no game function upstream did not call. The one new
game address is a vtable used to recognise a class.

A network match (two players and two AIs, 2026-12-30) ran for at least 28 minutes, the other player without the mod, and
ended normally: no out-of-sync error, no fault in `dui.log`. The first
version of the hash had unit ids in it. Those are not the same on every client (ghosts of bought units take places in the same
table), so it differed from 1:00 on in the replay, while the changes fell in the same 10 s steps, a unit died in the same step
and both bomb runs had the same forecasts to 0.01 s. The ids are out now; the comparison has to be made again. `[debug] sync_log=1` (`sync_log.h`) is the end-to-end check: a hash of every unit's
position, damage and suppression every 10 s of game time, compared between a match and its replay, or between two
players' logs, by `tests/compare-sync.py`. If a match and its replay differ, watch the replay again with every feature off:
if that differs too, the replay itself does not reproduce the match and says nothing about the mod.
