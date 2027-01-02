# Ground line-of-sight overlay — WarGame3.exe build 131544

Hold left Alt with no selection or a stack (2+ units) for a cursor observer, or one ground unit/helicopter for a unit observer
(right Alt is not read). The first press enables only the terrain mesh;
later presses restore the previous session's toggles. The rail's SLT/OPT buttons switch to exposure and back while
Alt is held; release saves the toggles and hides the overlays. MESH replaces the roster/log toggle while Alt
is held and independently controls wash/grid/contour. With neither SLT nor OPT on, its radius uses spotting
settings but no detection rings are sampled. Supply units show only their resupply radius.
The current viewing team must have identified the selection (see Identification below).
While LoS is active, a left press away from units switches to the cursor observer without changing
the selection. A unit click (including the same selected unit) or a changed selection restores unit
tracking. The override ends with the LoS session. Clicks the HUD consumes (rail, panel) change nothing.

Left Alt is read from the game's key table, not from Windows: `TUserInputAdapter_Win` (singleton pointer
`20159A0`, stored by its constructor at `7C543F`; the window procedure `7D1B00` passes it to `7CC270`) has its
keyboard object at `+18` with one byte per key at `+1+key`. Its message pump (vtable slot 0, `7CCE90`; key
handler `7CB140`) maps keys by scan code and, after every key message, brings `A4`/`A5` (left/right Alt) in
step with `GetKeyboardState` (`7CB3C0`); focus loss clears every key (`7CB4E0`). So left Alt is the byte at
`adapter+BD`. LoS makes no USER32 call: `GetAsyncKeyState` was polled from the render and cursor threads
until a tester with Chinese/Japanese IMEs lost the keyboard to the IME a few seconds into each match, only
with LoS enabled. With the key table the tester reported it much rarer but not gone (once, after a whole
match; his log shows the new build and one genuine Alt session). The Windows-side reason is still not
established.

Player capture received 2026-11-18 (`wgmod.log` in the repo root): at +128.063s,
before Windows deactivation, `MESSAGE EDITOR focused=1 shown=0 state=4 placing=0`.
After focus returns, W/D/S reach the game with `held=1 mods=none los=off`; repeated
window switches leave the hidden editor focused until +159.094s. This capture
points to the hidden message field consuming input, rather than a held modifier
or LoS latch. The initial trigger is not established. The rail now releases the
inactive editor through the native focus API, including its pending request;
see [rail notes](rail-notes.md). The temporary keyboard trace and window-message
hook were removed after diagnosis. Local regression passes; player validation is pending.

Alt menu command. Releasing Alt alone makes `DefWindowProc` send `WM_SYSCOMMAND`/`SC_KEYMENU`. The window
procedure swallows it (with `SC_SIZE`/`SC_MOVE`, block `7D1CD6`) only when `dl` is set, i.e. in fullscreen
(`[200A41C]+A8` set and `5BA370()->+C` clear; `WM_NCHITTEST` is forced to client under the same flag). A
windowed game (style `CA0000`: caption and system menu, `66A49B`) passes it on and enters menu mode, where
keys go to the system menu. Vanilla has no use for a bare Alt; LoS does, so with LoS installed byte
`7D1DC8[0]` of the `F100..F170` case table goes 0 -> 2 (return 0, as for `SC_SCREENSAVE`). Alt+Space and F10
no longer open the system menu in a window. Whether this is what the tester hit is not known.
Planes (spatial kind>4) are rejected in both modes. The current runtime has one query/render path;
former probes, test geometry, diagnostic detours and Fire Pos. compatibility modes are removed.
Earlier Fire Pos. shading was confirmed accurate and visible on native Windows. Alt-only activation
and movement are implemented and pass local regression checks. The current clipped white wash/grid and
white contour replace that shading; native Windows validation is pending.

## Battle only

The armory (ShowRoom) reported LoS triggering on Alt: it has its own 3D scene and session, and the cursor and
tactical-proxy hooks are not battle-specific. Its session may also build rules objects (not ruled out: `C15FC0` falls
back to the base tactical rules), so `[201D318]+3C` is no safe test. The UI roots are: `TUIWargame2InGameMainContainer`
(vtable `1A024D8`, ctor `11E8A60` from in-game bootstrap `1204E30` -> `11FF240`, dtor body `11EA500`) and
`TUIWargame2ShowRoomMainContainer` (vtable `1A0CD7C`, ctor `12C9600` from armory bootstrap `12CD690` -> `12C9940`).
Both ctors are thiscall with one stack argument (ret 4). `los_battle.h` opens the tool at the first ctor and closes it at
its dtor or at the armory's ctor. A real log shows the battle root is new in each of four matches (the roster reset).

## Threads and ownership

- `BDE0D0` is cursor feedback (`void thiscall(cursor,event,order,position,flag)`, ret16).
  The hook forwards once. Standalone calls produce a budgeted chunk on the same IA thread;
  calls nested in shared input only forward because that input owns the nonblocking worker guard.
- Cursor+70 is active; selected IA list at+3C has data+2C/count+30. One entry uses the unit;
  multiple entries use the cursor observer, so feedback then samples cursor+0C, not its position argument.
  `BE0787..BE079B` passes world XYZ as feedback's third argument.
  Although `BDE104..BDE12B` handles an empty list, the ordinary empty-selection path never reaches it:
  `BE00B9..BE00D4` calls vtable+38 instead of +34 (`BE0130`/`BE0A20`). Hook shared cursor input
  `BDFEF0` (`u32 thiscall(cursor,position,units,targets,flag,feedback)`, ret20) as well. Forward once,
  then produce one chunk for either observer from cursor+0C, the world XYZ copied/clamped by
  `BDFF42..BDFFAE`. Acquire the worker before forwarding so nested feedback does not spend a second
  budget or sample a unit/order position in mouse mode. No cursor pointer is retained. Input dispatch,
  coordinate storage and the feedback caller are fingerprinted and checked against the executable.
  The cursor observer uses reserved value identity `FFFFFFFE`, never passed to module lookups.
  Its eye is terrain XYZ + (0,0,520), ground category 2, range 260000 engine units, optics 60,
  stealth 1, and no garrison/armor. It draws only the mesh disk over the full default ground range:
  no detection, weapon or armor rings, a fixed spotting mode (OPT/SLT/WPN/FA never restart it), no
  extras authorization, and nothing with MESH off.
  Missing/invalid cursor coordinates or missing terrain revoke both render authorizations.
  Unit+20 is its registered ID; +E4 masked by~3 is its spatial module.
- `los_follow.h` keeps the mouse override in the session-local control bit 128. Root HUD input
  (`rail.h`) publishes left presses after native/custom widgets run, including whether UI consumed them.
  Only that intent crosses threads. Shared cursor input refreshes its under-mouse IA list at +78
  (`BE006A..BE0073`), using data+2C/count+30 (`BE0010..BE001C`). The query worker consumes the click:
  a press with a unit under the mouse reattaches, otherwise it detaches. A consumed UI press is dropped
  before it is published, so it neither detaches nor reuses a stale battlefield hover. So is a press that
  places an armed order: `[20266D4]` is TCubeOrderLocalPlayerState (stored at `A7C3F9`), whose +10 is the
  TCubeOrderAction waiting for a target (`A81E9B`); the target press queues TSynchronisationItemSendLaunchOrder
  (`13017B0`), which executes it and clears +10 (`A7F210`). An order seen at the previous root input event still
  counts, in case the launch ran first. Selection count/registered-ID changes clear the override;
  render-side control synchronization drops it when the session closes. No selection or order is changed.
- Windows traces confirmed query and render threads differ. Only copied coordinates, classifications,
  snapshots and metadata cross chunks or threads. No live IA pointer survives its callback.
- Work/published/render frames use nonblocking CAS guards. Exchange copies are aligned words;
  cache building and batch submission happen after releasing the exchange lock. Results expire after2s.
  When the renderer finds the exchange busy (the producer copying a ~4.7MB 512-cell sweep in, about
  ten times a second while moving), it draws its own previous copy instead of skipping the frame;
  skipping made the OPT/SLT rings blink while the unit moved. Observer, mode and age checks still apply.

## Sight and geometry

The original Fire Pos. query is `B3B860`, void cdecl7(shooter,target,float,outRange,outBlocked,entry,snapshot).
Its target must be a registered unit; a bare vec3 or zero-initialized fake is invalid. The current
implementation ports its ground-target control flow while calling its actual geometry/forest helpers.
It creates no target unit and changes no simulation object. The original LOS function is not detoured.

| Address | Role |
|---|---|
| B97A20 | thiscall(outSnapshot,spatial), builds a full0x34-byte snapshot |
| BAF220 | float cdecl(spatial,snapshot,optics), live ground/heli sight limit |
| BB12B0 | float cdecl(spatial,relativeAltitude), helicopter forest interpolation |
| A72D10 | thiscall(unit), terrain unit category, including naval adjustment |
| BAED80 | u8 thiscall([201D31C],fromXYZ,toXYZ,hitXYZ,0), terrain ray |
| A7F590 | thiscall([20266C0],cellIterator,from,to), obstacle cells |
| AEDCB0 | cdecl(scratch,from,to,runs,relief,1,0,2,0,cells), original ground obstacle runs |
| AB06F0 | thiscall([2026174],terrainType), descriptor |
| AAC940 | bool thiscall(descriptor,shooterKind), cost membership |
| AB01E0 | float thiscall(descriptor,shooterKind,groundCategory0,forestFactor), sight cost |
| AEAE70 / AEBC20 | aggregate lengths by terrain type / destroy temporary map |

Optics lookup follows BB1CB0: descriptor[201E6A0]+B4 selects manager[2026F10+index*4];
manager vt+3C(&data_count,0) provides the registered shooterID.low16 module. BAF220 uses live optics
and current modifiers. Spatial kinds>4 are unsupported. The ground fake has no optics module/category, so BB1CB0
uses the BAF220 branch. Ground sight is clamped to live float[202625C].

Spatial base XYZ is+30, kind+E4, relative terrain altitude+7C; descriptor+4 gives sight offset+34.
Snapshot first XYZ is the base position, +18 sight offset, +24 gfxID, +28 kind, +2C relative altitude.
Shooter sight point = snapshot base + spatial descriptor offset. Ground target sight offset is
(0,0,520), verified in stock `131544/NDF_Win.dat::pc/ndf/patchable/gfx/everything.ndfbin`:
#114260 FakeTargetInGeoDB, position descriptor #114265 RelativeScanningPosition. This constant is in
`los_overlay.h`; data mods changing it require a code change. No runtime calibration/test hook remains.

BAF300 supplies ground-target flags from bytes[20263CD] (relief) and[20263CE] (perform checks).
Helicopters force relief. The ground-only caller reproduces these branches:

1. Zero-length or checks-disabled returns the optics limit.
2. Terrain ray caps the distance at its 3D hit.
3. Walk exact engine obstacle runs. Ignore hard cover containing either endpoint, using the original
   starts-in-cover flag and AEDB90's reverse scan for the last clear run. Middle cover blocks at entry.
4. Aggregate qualifying lengths by terrain type. Apply AB01E0 cost times total length (BAF2F0 is
   multiplication), clamp at minimum, then cap at the nearest hard blocker.
5. Compare the sampled endpoint's squared3D sight distance to squared returned range. Blocked alone
   is not visibility. Fire Pos.'s final minimum clamp and a2-engine-unit endpoint tolerance also apply.

Terrain BAED80 converts XYZ to XZY internally. Raw mesh heights use a vertical ray from Z+1e6 to-1e6.
No spatial setter or quantized simulation-height query is needed by the ground-only branch.

### Two tasks a frame

`dui.log` of 2026-12-31 has 360 overlay draws a second at a steady 180 frames. A match has two tactical-feedback proxies, so
two of our tasks, whose resource (`+98` -> `+10` -> `+2C`) is one batch. `los_first_task` compares the pointers and logs the
count. The next match logged two tasks, one over a batch already drawn, and the player reported nothing missing.

### The walk's rules

Read from the code and compared with it in an emulator (`tests/check-fan.py`):

- `[2026E74]` is the zone map (`TTriangleTerrainZoneQueryEngine`, vtable `19DEC00`). Slot 2, thiscall(scratch, line, mask,
  circles), line = XY, unit direction, 0, length, fills scratch+88/+8C with (share of the line where a stretch ends, type).
  Slot 4 is the type at a point. All of it is flat: height plays no part. The mask is `[types+C4+4*2]`. The "cells" of
  `A7F590` are circles (smoke), also flat, and the line query works them in.
- `AF0680` cuts stretches over 52000 units (700 m), and the ray's first and last over 5200, on rays longer than 52000.
- Each piece is as high as the higher ground of its two ends plus descriptor `+48`. A piece is entered or left where the ray
  meets that height (`AEF4B0`). The code takes the sine of the ray's angle for its tangent there. The last piece always counts
  at the endpoint. Types 0 and 1 are open.
- Neighbouring runs of one type are merged (`AEFFB0`). Descriptor `+56` marks hard cover.

### A copy of the world

`src/los_world.h` (2027-01-01) reads everything sight depends on, so that a circle can be worked out without the game. The
zone map reaches far past the playable part (the first try, 2^21 heights, was too small for it), so a window is read, since v1.0-karolcha.14 large enough for 17.7 x 26.5 km, all of it on every map seen (17.6 km before, and it had to be copied again for the other end):

- Ground: `BAED80` every 1024 units (13.8 m).
- Zones: slot 4 of `[2026E74]` (`F6EB50`), thiscall(out type, XY, mask), or the triangles themselves drawn into cells of 256 units (3.4 m). `F6C020` takes the first layer
  whose mask holds ours, or the last. Layers: `[map+1C]`, count `+20`, 6C bytes each: mask, then the layer. Layer: min XY,
  max XY, triangles `+18` (three vertex indices), types `+28`, vertices `+38` (XY), cells `+40` x `+44`, cells per unit `+50/+54`,
  cell pointers `+60` (triangle list `+18`, count `+1C`). Of the triangles over a point the type of the highest rank
  (`F6CA10`) wins, the later one among equals, and only those turned clockwise hold a point (`F6DAF0`); elsewhere the type is 1. Slot 6 is a distance query to triangles, not many points at once.
- Smoke: `DEBCD0` goes through one flat list. Manager `[20266C0]`: list `+14`, count `+18`, 16 bytes each {in use, x, y,
  radius}, types `+128` (u32 each).

Outside the game a circle of 3500 m takes about 10 ms on one thread and differs from whole rays at 0.4 percent of points.
The module logs the same from a match (`LOS world copy:`, `LOS smooth:`), and whether zone cells ever change during one.

### Where a unit is seen

The simulation's place (spatial `+30`) changes five times a second and is ahead of the model on screen. Each visual unit
(`TGfxInstancePorteur`, vtable `1984490`) has a movement interpolator at `+EC`. The task layer `[2044664]`
(`TTaskLayerMovementInterpolator`, `99F400`) calls `982A30` for every moving one in every frame: thiscall(time, ..) ret 10.
Interpolator: up to six places from `+40`, 60 bytes each (XYZ first, time `+50`), count `+280`, the result like
a place at `+290` (not `+2AC`, which a match showed to be something else). `src/los_mark.h` hooks `982A30`, only reads, and knows a unit's interpolator by the places it
shares with the unit's last ones in the simulation. Spatial `+80` is the visual unit's id; its table was not looked for.

How far the model is behind goes with the speed: 140 m for a plane (log of 2027-01-02), two of its steps. A fixed limit of 120 m
took that for somebody else's interpolator, and a plane's rings jumped; the limit is now 120 m and four steps. The targets of the
selected units are followed the same way (`targets.h`), each by a follower of its own while it is seen.

Rings and captions are laid out around the simulation's place as before and moved while drawn (`los_glide_begin`), so a frame
costs no terrain queries. Their heights shift by the difference in the copy of the world.

### Garrison origins

Fire Pos. callers B3A793/B3A8E9 first capture a snapshot, then B3A7AA/B3A900 optionally
call B3A080 to replace it with a district firing position. Merely porting B3B860's
starts-in-cover rule misses this: a squad's centre can be in a courtyard/open run with
its own walls in the middle of the ray.

`los_garrison.h` reads the registered LinkToDistrict module via descriptor[201E6A0]+1A4
and the usual manager vt+3C view (B3A148). Link+10 is the district index; -1 means
outside a district. The id is the stack's, not the unit's: B3A18A calls DAFE20 (company id of the unit's
TCompanyUnitModule, key +148) first, and in a match the unit's own slot was empty (C85A00; the RTTI-identified LinkToDistrict constructor C80627 sets
vtable19B49F0 and initializes +10 to -1). C824B0 cdecl(district,&points,0,0)
enumerates the available firing positions, applying the game's destroyed-position
filter/fallback. Its vector is capacity+0, data+8, count+C, with 20-byte entries
(XYZ, flags, gfxID); B388F0 destroys it, including allocated storage. The sight
offset comes from the link descriptor+18, exactly B3A2ED..B3A358, rather than the
ordinary spatial descriptor+34.

The overlay copies up to256 firing eyes and combines their visibility for each ground
sample: any visible origin makes the sample visible; hidden requires all origins to
fail. It tries the nearest horizontal eye first and stops once a clear view is found.
Terrain rays, obstacle walks, forest costs and the final squared-distance comparison
use each origin independently. This does not depend on which position the squad
currently occupies. The centre still anchors the detection disk/rings. The union is
ground-only and does not need C830D0's registered target. It never creates a target or
edits simulation objects. Empty, oversized or nonfinite garrison lists reject the
overlay instead of silently reverting to the blocked centre. The engine vector is
released on every path after enumeration.

Each union sample completes before the outer producer checks its callback budget.
Consequently a hidden sample can make up to256 sight queries and overrun the nominal
budget. There is no per-sample ray cap or timeout that could misclassify an untested
origin as hidden. Lattice and contour probes, including stationary obstacle watches,
all use the same union classifier. Clear samples exit as soon as any origin succeeds.

The producer freezes these copied values per sweep, and compares the live list each
callback. Entering/leaving a district or changing its available positions starts a
fast adaptive refresh, even without centre movement. No district pointer crosses
callbacks or reaches rendering. Fingerprints cover B3A080, C824B0, B388F0 and the
LinkToDistrict layout evidence. Mock regression tests pass; native Windows appearance,
ABI and performance validation remain pending.

Temporary engine layouts, matching B3B860 initialization and cleanup:

- Cell iterator0x94: inline+4, allocation flag+84,data+8C,count+90. External storage freed through
  52B2D0()->52B230(data).
- Run vector0x90: inline+0, allocation flag+80,data+88,count+8C.
- Scratch0x300: vectors at0/90/E0/170 with capacity offsets80/40/80/180 respectively.
  These five vectors free external storage with528B40(0,data) only when their allocation flag is set.
- Type totals0x208: count/flags+0,data+4,inline+8; AEBC20 cleans it up.

## Detection modes

`los_detection.h` adds value-only mode/radius metadata to each frame. VK_LMENU(A4)
held opens an Alt session with the saved toggles (spotting initially); the rail's SLT/OPT choose the mode. The renderer also compares the current
mode against the copied frame, suppressing obsolete modes before the producer catches up.

- Scanner configuration+30/+34 contains live OpticalStrength/OpticalStrengthAltitude. CAAAD0
  (observer optics vs one target, called from CA68B7) picks by TARGET: B59990 first returns the
  specialized strength optics[48+key*4] for keys 3..8; ground target kinds 2/3 use +30 (or +38 when
  larger and the target passes CE1E80/CE1EC0); kind5 uses B597A0(4); helicopter targets interpolate
  +30 -> +34 by the target's altitude (B9C4B0(target)+7C through BB12B0). So a helicopter OBSERVER
  spotting ground uses plain +30, with no altitude blend. Earlier builds blended by the observer's
  altitude, which was wrong. The tool tracks ground only and never reads +34.
  Ground OpticalStrength is absent on 21 of 99 stock scanner configs: 19 planes/FOBs/fake targets,
  HEMTT_E3 (#113411), and #43749, shared by all 26 supply helicopters (CH-47 family, Mi-26, Mi-6,
  Mi-8T, CH-53, AS.532 VRACHT = Descriptor_Unit_AS532_Cougar_NL, SA 330L, ...). The descriptor
  constructor B5A0E0 zeroes every field, so absent means 0: they cannot spot ground units.
  The FOB config (#47206) is the same. Suppliers now bypass this gate and show their resupply
  radius alone (see below). Other spatial kinds <= 4 with ground optics <= 0 are rejected before
  the extras producer. Planes (kind > 4) keep weapon rings; los_ground_prepare still rejects them.
  The BAF220 limit still caps spotting.
- BA9DF0 publishes visibility module+24 = descriptor+18(UnitStealthBonus) * module+1C(live cover)
  * float[2026264] / module+20(noise/firing modifier). Unit+140 is that module (BB0DCE).
  Read the published value for exposure; do not mutate/recompute the simulation module or reapply cover.
- float[2026264] is GD's MultiplicateurDistancePourBonusDissimulation (B91654; stock .000385).
  Open-ground detection range is optics / (stealth * this scale), in engine units, clamped to sight
  and the existing minimum. Spotting tests stealth {1,1.5,2,2.5,3}; exposure tests optics
  {40,60,80,120,170,220} against the live effective visibility value.
- Calibration: that formula gives 35 tactical metres per optics point (Bad 40 vs Poor stealth =
  1399 m), but in-game spotting is empirically 37.5 (1500/1000/750 m for Bad vs Poor/Medium/Good,
  2250/1500/1125 for Poor optics). Both modes scale by LOS_DETECTION_CALIBRATION = 15/14. The
  source is not located: CAAAD0 returns raw +30 optics, 103B5xx divides optics by the same scale,
  CA6830/B586A0 only queue 36-byte candidate records (optics at +1C); the final comparator that
  consumes them was not found. The metre scale is correct: weapon PorteeMaximale values convert
  to their unit-card figures (169000 = 2275 m, 182000 = 2450 m), so weapon rings are unscaled.
- Reference observers use stock ground sight260000 engine units (3500 tactical metres with .35).
  Exposure needs the optics module (ground optics > 0) but not a usable live sight range.
  These are hypothetical opponents; the rings do not inspect enemies or their terrain/altitude/modifiers.
- Category colours, ARGB: Bad/Poor FFFF5454, Medium FFFFA845, Good/Very Good FF7FFF75,
  Exceptional FF75FFFF (stock UI text palette). Equal/clamped radii occupy the same circle.

### Supply radius

After single-selection and viewing-team identification checks, `los_update` recognizes suppliers
through the sim module table: A80408 registers `ModernWarfareSupplyControllerName` at
`[201E6A0]+1B0`; BE6496..BE64C8 obtains its value view through vtable+3C. Instances have vtable
19B9F60 (`TModuleModernWarfareSupplyInstance`). CF33C4..CF340B resolves descriptor+24
(`SupplyRange`, registered at CE4F34) to instance+24, falling back to
descriptor+28 (`SupplyDescriptor`)->+2C (`DefaultSupplyRange`) for nonpositive overrides.
The overlay reads the resolved instance+24 directly in world units; it never guesses a fixed radius
or applies the tactical-metres scale to that value again. New executable fingerprints guard these
layouts and the supply instance vtable.

Suppliers use the existing bounded extras producer and mesh renderer for one white circle with
60 terrain-following segments. They skip detection preparation, hidden-ground sampling, weapon
rings and front armor, even with every rail toggle on; holding Alt with every toggle off still
shows the circle. No ground optics are required, covering trucks, helicopters, ships and FOBs.
Nonfinite/nonpositive radii yield no geometry. Empty stock and disabled supply do not change its
geometric reach. Alt release, identification loss, a stack selection and stale-frame timeouts
hide it through the existing authorization/render gates. Regression coverage exercises these
paths and return to ordinary LoS; native Windows appearance/ABI validation remains pending.

The displayed disk ends at the largest active detection radius: Poor stealth for spotting and
Exceptional reference optics for exposure. Ring thickness is clipped at this cap too. Preserve the
separate frozen BAF220/reference sight range for geometric forest-cost queries; replacing that budget
with the smaller detection radius would subtract forest costs from the wrong starting distance.

The hidden-ground wash/grid and white contour remain the geometric terrain/forest overlay from the selected sight point. Rings are
open-path detection limits, not terrain-clipped detection contours. Left-Alt reference targets have no
cover; exposure includes the selected target's actual cover/noise. While stationary, ring changes over
one tactical metre restart sampling without retaining old detail, even when the outer radius is fixed.
While moving, small detection/range changes are adopted on the next sweep to avoid starvation during
climbs. A mode/selection/scale change still invalidates old geometry immediately. Ring and label probes
share the query budget and 512-slot callback cap; refinement offsets include both.

## Identification

`los_selection.h` runs before any snapshot, optics, stealth or terrain query. The current viewing
player is `[201D31C]+64` (70AC20, used by BD5A40); player+5C is the observing team. Never substitute
the selected unit's team. Visibility module is unit+140 masked by~3. BA6C60 resolves shared allied
spotting into byte `visibility+28+16*team`: 0 hidden, 1 visible/unidentified, 2 identified, 3 unresolved.
BA9AE0 copies this state to UI visibility+18+3*team (except unresolved); 11E0339 requires state 2
before showing the actual selected-unit name. Require exactly 2 and team<25. Missing world/player/
visibility data denies activation. Own/allied units receive identified state through the same engine path.
All new reader sites are fingerprinted.

A separate aligned volatile authorized unit ID is invalidated before checking each selection and on
clear. The renderer requires its copied shooter ID to match. This suppresses a previously published
mesh even when an unidentified selection's clear loses the exchange try-lock. No IA pointer or
identification query crosses into the render thread.

## Distance and sampling

26 engine units =1 RTS metre, not1 tactical metre. Cursor BDE937 divides by26; proxy BD7607 also
multiplies by live float[1DA3F48], stock .35. B91FC2 copies this setting from GD descriptor+244;
property name is MultiplicateurMetreRTSVersDistanceFeedbackTactique. Thus tactical metres = native/26
* multiplier. This omission caused the original3000m ring to display1050m. Read the multiplier live.

Stationary sampling uses the configured even16..512-cell world-aligned Cartesian grid over the detection disk,
initially at most32 cells, then progressively halves spacing until every fine endpoint is sampled.
Multiple distances preserve hidden-near/visible-far islands. Stationary detection rings sample360 angles;
moving rings sample60, with two terrain vertices per angle. Both draw360 circular pieces; moving
intermediate XY is normalized back onto the ring, with Z interpolated between sampled heights.
Missing endpoints suppress the whole affected sector. The query worker caches unit directions
once, normalizing them to keep float recurrence drift inside the sight cap. Ring width is4 tactical
metres, clipped at the outer limit. Each label adds four terrain probes. Default512 gives13.67m
spacing at3500m sight. Query chunks target3000us and at most512 slots; a single game call can exceed
the budget.

Lattice points outside the disk are sampled when a patch that touches the disk can use them as
a corner: within radius + level*step*sqrt(2), where level is the largest power-of-two patch with a
corner there (capped at the frame's coarsest stride). They keep their real XY and terrain height;
their visibility (and that of boundary probes past the rim) is taken on the circle in the same
direction, because beyond the sight radius the engine reports all ground hidden. Points farther out
are state 4 and never block merging or force splits. The renderer clips every hidden polygon, grid
line and contour to the circle, following the arc in about one-degree pieces. Before this, only
fine points were projected onto the radius, so coarse moving patches at the rim, whose outer
corners were absent, were dropped and the rim showed as coarse steps.
Coincident/clamped detection-ring edges reuse earlier height results within the same frozen sweep,
including misses. This cache contains values only and is cleared on every new sweep; no assumption
about terrain-service lifetimes across world updates is required.

Accumulated motion>.1 tactical metre marks moving. Moving sweeps use the largest power-of-two grid
no greater than configured, beginning with a16-cell lattice. Sample five midpoints per
patch; patches with both visible and hidden corners get a priority FIFO before uniform/curved
terrain patches. The two FIFO lifetime totals share the original fixed queue, growing from opposite
ends. Subdivide when the nine probes disagree on visibility/surface state or hidden terrain differs
from the parent triangles by>13 engine units. Uniform regions stop early. Narrow features between
probes may be missed. A packed producer-only queue holds at most512*512/3+1 non-leaf patches.
Every midpoint job, including deduplication, counts against the512-slot callback limit.

`los_contour.h` tracks differing visible/hidden endpoints on horizontal, vertical and
mesh-diagonal edges at every rendered power-of-two lattice level as those samples arrive.
A fixed16,384-record cache plus a half-full open-addressed
hash deduplicates shared edges. Each record stores canonical endpoint indices and a queried crossing
fraction/height. Bisection brackets and probe counters stay producer-only. After the initial lattice,
half of available sampling slots refine these transitions; after grid sampling, remaining slots finish them. Each job
makes at most one height and one visibility query. Stop at a one-tactical-metre bracket or eight
probes. The crossing is the last actually queried point, with actual terrain height. Missing terrain
invalidates the edge and suppresses affected triangles. Cache saturation is recorded and leaves
untracked crossings at grid midpoints. Pending coarse edges use midpoint crossings until queried. Bisection
finds one transition per bracket; narrow alternating features between probes remain unresolved.

The completed stationary mesh still samples every lattice endpoint; it does not collapse each
direction to a nearest blocker. Moving time limits also apply to transition jobs and may leave
partly refined contours. All copied records/hashes are frame-owned values. Starting a sweep clears
the cache, so boundaries from another position, selection or mode cannot be reused accidentally.

While moving, keep the last finished sweep published until the next completes; only a first sweep
(nothing finished to keep) publishes its preview immediately, bypassing the normal100ms throttle.
The lattice centre is snapped to world multiples of the fine step (`step = 2*radius/(cells-2)`, extent
radius+step) so sweeps sample identical ground points. Once a preview exists, end refinement at snapshot age>=100ms;
start the next sweep at the latest position on the next callback. Expensive preview sampling can
exceed100ms. Keep the previous mesh while those initial probes run; the next finished snapshot
replaces it. After400ms without motion sample every fine endpoint. When grid size, snapshot, eye,
garrison, forest interpolation and detection/geometric ranges still match, continue the moving frame
instead of restarting: retain lattice classifications and boundary jobs, expand ring samples backwards
in place from60 to360 angles, and fill only missing points. This incremental dense frame can display
ready children individually, preserving the moving frame's detail while full levels fill. Other changes
start a fresh sweep. Freeze snapshot, eye, forest interpolation and geometric sight range per sweep;
reacquire engine pointers every callback. Mode/selection/scale changes, callback gaps>2s and eye/
range changes>radius/4 restart moving work. Stationary range/position tolerance stays1m.

Keep nearby finished stationary detail during its refresh2s after completion. Renew the timestamp
without rebuilding geometry. Large published-to-live eye shifts>radius/16 or range changes>25m allow
coarse stationary previews. Never translate terrain vertices.

`los_labels_draw.h` uses the panel's14px Noto Sans coverage data with the same untextured mesh path.
A dark ground-aligned patch just inside each ring carries the corresponding category name in the ring
colour. Six distinct angular anchors keep equal-radius captions separate. Four sampled corners define
an interpolated terrain patch; glyphs sit26 engine units above its background. All corners stay inside
their detection radius; absent terrain suppresses that caption. Labels share the existing mesh
allocation bounds and16/32-bit index handling. They scale with world distance and rotate with the map;
in-game readability across zoom and camera angles still needs native validation.

## Mesh and task lifecycle

`los_mesh.h` supplies40-byte vertices: XYZ,ARGB,U,V,extrudeXY,width,dash. Use U13000,V.5 and zero
extrusion/style. U0 or V0 suppresses filled geometry in the game shader. Vertex offset is rawZ+26
engine units (about.35 tactical metres). `los_contour_draw.h` clips each triangle against binary
visible/hidden classifications, producing a three/four-vertex hidden polygon. Its wash uses
ARGB 30FFFFFF and its grid strips (two tactical metres wide, world multiples of `grid_m`, 6 engine
units above the wash, split along the mesh diagonal) A0FFFFFF; both alphas scale by `opacity`.
Clear areas emit no fill. A separate white contour
(FFFFFFFF, four tactical metres wide) runs along the two crossing points,13 engine units above
the fill. Stroke vertices are clipped to the detection disk; their heights interpolate the queried
crossings. Uniform hidden patches still use conservative mesh reduction. Both saddle orientations
use the terrain mesh's existing diagonal, preserving every sampled island in a completed grid.
Fill draws before strokes, then labels. Rings use the stock UI red/orange/green/blue palette;
adaptive ring colour lookup uses its actual60-segment stride.
Mesh allocation is batch vt0(out,verts,indices,0,0), commit vt2(handle); output20 bytes:
vertices,indices,shortIndices,baseVertex,handle. Quad winding0,3,1/0,2,3. Submit64 quads per allocation;
handle both16/32-bit indices and validate the16-bit base. Commit failed allocations without writes.

Fresh dense sweeps switch detail levels only when each full level is sampled. Adaptive moving sweeps
and their incremental stationary continuation switch individual patches after all five shared
midpoints are ready. Uniform patch reduction requires every
fine sample to agree, and hidden patch heights to fit parent triangles within13 engine units. Preserve
interior islands, ridges and missing surfaces. Coarse interpolation can still cross steep terrain.
The reported seam/sag is not proven fixed.

The tactical proxy vtable is1A106B0. Hook update130AA30 (6-byte83EC08568BF1) and deleting destructor
1305750 (5-byte558BEC6AFF). Original update runs once first. Proxy+98 ->+10 is the LOS resource;
resource+2C is the mesh batch. Register once per proxy in four bounded ownership slots:

- Allocate48 bytes with1304F50; construct588D00(this).
- Custom vtable {1305390,51BC20,ourRender}; task+40=owning UI proxy.
- Register58D630(task,[2044658],1), matching original task creation at1308302.
- At the start of EVERY render callback call58E490(task,1), matching1308B2E..1308B37.
  Registration schedules one execution;58E490 moves the task into the next frame's queue. This must
  precede the Alt/enable checks or an initial callback with Alt released permanently stops rendering.
- Render borrows the owner's resource/batch only during the callback and consumes copied geometry.
- Before original proxy deletion, clear ownership slot and call1305390(task,1). Its589F90 cleanup
  unregisters and1304F80 frees48 bytes; then original proxy destructor runs with unchanged flags.

No original Fire Pos. renderer hook is needed. Every required query/task entry is fingerprinted before
installation; the guard table is in `src/los.h`. The renderer and IA lifetimes follow the game's pattern,
but native Windows Alt-only, movement, and match exit/restart validation is still pending.

## Colours

Read from the game's shader caches (`pc\shader\v34\*.shc` in `ZZ_Win.dat`; `opengl.shc` unpacks to GLSL source; read 2027-01-01).
The DirectX caches were not disassembled; the same `.cg` files are taken to be behind them.

- `ShaderDescriptorLoS` (`LoS.cg`): blend One/InvSrcAlpha, no depth test. With c, a the vertex colour and style = the vertex's `width`:
  solid (0) gives rgb `c*a*0.5*sat(U/13000)`, alpha `a*a*0.5*sat(U/13000)`; dashed (1) gives rgb `c*dash`, alpha `a*dash`, where
  the dash is full while `fract(2*U/13000-0.5)` is between 0.10 and 0.25. Both are times the stripe across V.
- The colour is not raised to 2.2 first, as other vertex shaders there do.
- Post processing: exposure K = MiddleGray/adapted luminance, Reinhard by luminance with WhiteLuminance, Desaturation, OverlayColor,
  DominantColor by DominantColorProp, Gamma on luminance, Brightness, then 1/2.2. Values by time of day: `TPostProcess` in
  `nonpatchable\system3d\graphics.ndfbin` (`RD_morning_PostProcess`...). K is only on the GPU.
- Check, two layers as drawn then: red at alpha C0 comes out (255,146,116) with `RD_morning`, K 5.7; the screenshot has (252,148,116).
  Violet with `RD_morning_cloud`, K 2.1: (251,204,233) against (252,205,236). K and the time of day were fitted.
- The game's own overlays undo the post processing in `MaterialInterface2D_BlendOverlay_CompensatePostprocess`, with K taken as 1.
- `LOS_LIGHT` 0.3 had the least mean error over the seven RD presets and K 2 to 8 in that model.

## Front armor cone

Static checks of the supplied build131544 installation confirm a90-degree total
front sector, centred on hull facing (45 degrees to either side). Hull rather
than turret facing was also confirmed by the user. The rear sector is90 degrees
as well. These are armor-direction sectors, not weapon traverse limits.

- `131544/NDF_Win.dat::pc/ndf/patchable/gfx/gdconstanteoriginal.ndfbin`,
  instance#1 `TModernWarfareTunableConstante`: `FrontSideAngleInDeg=90`,
  `RearSideAngleInDeg=90`.
- Registration at `CC1807..CC181E` maps the front property to descriptor+B0;
  the rear property maps to+B4 at `CC1823..CC183A`.
- `CBA3C3..CBA429` multiplies each value by0.5 and by radians-per-degree
  (`float[193BFB8]=0.5`, `float[1956EB4]=0.01745329238474369`), calls the
  trigonometric helper531870 and stores its second component into live front
  threshold `float[1DA7C50]` and rear threshold `float[1DA7C54]`. The setting
  therefore describes the full opening, not a90-degree angle on each side.
- `C83FD0..C842B8` transforms the query into the target's local frame, flattens
  and normalizes its direction, then compares the transverse component against
  the positive/negative thresholds at `C84260..C842AC`. The simpler local-vector
  classifier `C84320..C8437C` uses the same thresholds. For the configured90-degree
  opening the boundary is at45 degrees; front/rear boundary comparisons include
  equality. Separate branches handle special/top-hit cases.

`los_extras.h` now implements the terrain-following outline with the live front
threshold. `B51F70..B5201F` converts the hull quaternion at spatial+60 (WXYZ)
through `540AE0..540BDE` into the world-to-hull rotation at+A0/+B0/+C0. Its
shuffle sequence leaves the conversion helper's three rows in the same order.
`B54BE3..B54C03` copies those rows to the armor query's+30/+40/+50. The first
row is the longitudinal world axis: spatial+A0/+A4/+A8, normalized in XY from
+A0 and+A4. Reading+A0 and+B0 instead mixes rows, mirroring heading on level
ground and distorting it on slopes. Host regressions use complete rotation
matrices through a full turn and a pitched hull to catch this. The incoming negative local-X half-space
is front, so the outgoing display points along positive hull X. No turret
module is read. Ground/ship spatial kinds<4 support the cone; higher kinds omit it.

The cone also needs displayed front armor >= 2. Displayed armor is BaseBlindage - 4: M1A2 26 -> 22,
T-80U 24 -> 20, T-55A 11 -> 7, M113A1 5 -> 1, trucks/Humvees 4 -> 0, infantry 2-3. Sim path:
damage module key [201E6A0]+38 (A7F9F6, DamageControllerName), module from the 2026F10 table view
like optics/weapons, TModernWarfareDamageModule vtable 19B5B08. CA0990 walks
[[[[module+4]+18]+6C]+C]+18: descriptor -> CommonDamageDescriptor (+18, C9D857) ->
BlindageProperties (+6C, C9D7D8) -> ArmorDescriptorFront (+C, C9D5D7) -> BaseBlindage (+18, A752A6).
Sides/rear/top follow at blindage +10/+14/+18. All six sites are fingerprinted in install_los.
The outline extends 337.5 tactical metres as a display choice, not a damage rule.
Arc endpoints use sin(half-angle)=live threshold and cos=sqrt(1-sin²).

## Rail controls and weapon envelopes

`los_controls.h` owns one atomic bitset. The rail's SLT/OPT/WPN/FA/MESH buttons call
`los_control_toggle`; `los_controls_state` returns the live session bits.
Stealth selects exposure; optics selects spotting. Enabling either clears the
other atomically; weapons/armor/mesh remain independent. `los_controls_sync` in
`los.h` restores the saved toggles on left-Alt press and saves them on release.
Only MESH is saved before the first session. Supply units bypass these choices
and show only their resupply radius.

Weapon source: `A80670..A80687` registers WeaponManagerControllerName at module
descriptor+208 (`[201E6A0]`); `DA0225..DA025A` resolves that key through2026F10.
Use the table's+3C value view, as for existing optics, indexed by unitID.low16.
Require manager vtable19BF3A8. `DAF925..DAF93C` and the existing panel research
establish manager+20/+24 as turret pointer array/count, turret+20/+24 as weapons
array/count and each weapon as70 bytes. Weapon+14 is the mounted descriptor;
mounted+C is TAmmunition. `C2F81D..C2F895` registers ground max/min+6C/+70,
TBA max/min+74/+78, HA max/min+7C/+80. These are engine-unit ammunition limits.
Weapons the player switched off are skipped: the panel toggle reaches turret `D8FB90` ->
`CE1360`, which sets weapon+0 to 1 (2 while still guiding) and back to 0, and `CE1753` publishes the
panel's enabled byte as weapon+5C = (weapon+0 == 0). Switched-on weapons are still drawn when
crit-disabled (+69), empty or reloading. Only the weapon panel's columns draw: each sim weapon keeps
its panel entry at +34 (`D8A5FA` copies it to the UI turret in weapon order), so +50 is the entry's
+1C interface group, copied at `CE179E` from mounted `SalvoStockIndex_ForInterface` (+18, `CE4FA2`).
As in the panel (`11E1110`), groups below 0 are hidden and the lowest three groups are the columns,
chosen regardless of on/off. One envelope per weapon, in column order: ground
max and min, or for a weapon without a ground range its longer TBA/HA range. Weapons with the
same name and maximum merge, bounded at 8 weapons with an overflow flag. Each weapon
gets a palette gray (Line[1], Text[4], Text[21], Text[8]); minima are dashed. The name is the
weapon's panel entry (+34, `6368C0`) string handle at entry+4 = weapon+38, the handle `D86840`
copies into the UI turret; every ring has a caption with it, sampled after the strips.
They are geometric envelopes, independent of detection caps and shot eligibility.

`los_extras.h` samples a separate, value-only frame (armor first, then weapon
rings). It shares the callback's existing budget, taking at most one third when
a detection mode is active, with128 extra terrain probes maximum per callback.
Those probes also consume slots from the existing512-slot total callback cap.
No forest/visibility queries or snapshot allocation are needed for extras alone.
Moving captures freeze up to100ms after their first points to make progress;
stationary terrain refreshes every2s. `los_extras_draw.h` submits copied strips
through the same owned task/batch/render lock as LOS, suppressing missing
surfaces, stale frames (>250ms without producer publication), control mismatches
and unauthorized selections. Supply units need no ground optics; other ground/helicopter
units without ground optics are rejected before extras. Planes retain weapon rings.
Code fingerprints cover the new decoded fields/helpers. Host regressions cover
controls, hull rotation/live angle, categories/minima, deduplication/bounds,
missing terrain, independent rendering, authorization and query budgets. Native
Windows appearance and ABI validation remain outstanding.

## Verification

`[los] profile=1` enables rate-limited in-game measurements in `los_profile.h`. Query and render
threads own separate counters and each emit at most one line per second. Query fields accumulate
within a sweep: vertical terrain-ray time/calls, visibility-query time/calls (including relief and
forest work), publication copies, first-preview age, maximum sampling chunk time and edge-cache
size/saturation. Render fields accumulate between reports: frame copies, geometry preparation
(including clipping/captions/cache building) and batch allocation/buffer copy/commit time. These
are CPU durations, not GPU completion timings. Profiling is off by default and adds timer overhead.

`sh tools/wgmod/build.sh` builds the PE32 DLL without CRT. `sh tools/wgmod/tests/run-los.sh` runs the
current ground-query/producer/mesh/task and detection-mode checks against mocked engine calls. The Linux harness runs on a
MAP_32BIT ucontext stack so engine u32 pointer fields round-trip real stack addresses. ASan warns that
ucontext switching is not fully supported; sanitizer results are limited. Mocks and ABI inspection do
not establish game runtime safety, numerical equivalence or native performance.
