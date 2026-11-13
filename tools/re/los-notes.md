# Ground line-of-sight overlay — WarGame3.exe build 131544

Hold Alt with one ground unit/helicopter selected. The current runtime has one query/render path;
former probes, test geometry, diagnostic detours and Fire Pos. compatibility modes are removed.
Earlier Fire Pos. shading was confirmed accurate and visible on native Windows. Alt-only activation
and movement are implemented and pass local regression checks; native Windows validation is pending.

## Threads and ownership

- `BDE0D0` is cursor feedback (`void thiscall(cursor,event,order,position,flag)`, ret16).
  The hook forwards once, then produces a budgeted chunk on the same IA thread. A nonblocking worker
  guard makes competing/reentrant calls forward without touching the producer.
- Cursor+70 is active; selected IA list at+3C has data+2C/count+30. Require exactly one unit.
  Unit+20 is its registered ID; +E4 masked by~3 is its spatial module.
- Windows traces confirmed query and render threads differ. Only copied coordinates, classifications,
  snapshots and metadata cross chunks or threads. No live IA pointer survives its callback.
- Work/published/render frames use nonblocking CAS guards. Exchange copies are aligned words;
  cache building and batch submission happen after releasing the exchange lock. Results expire after2s.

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
and current modifiers. Helicopter spatial kind4 interpolates its low/high optics limits from relative
altitude. Spatial kinds>4 are unsupported. The ground fake has no optics module/category, so BB1CB0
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

Temporary engine layouts, matching B3B860 initialization and cleanup:

- Cell iterator0x94: inline+4, allocation flag+84,data+8C,count+90. External storage freed through
  52B2D0()->52B230(data).
- Run vector0x90: inline+0, allocation flag+80,data+88,count+8C.
- Scratch0x300: vectors at0/90/E0/170 with capacity offsets80/40/80/180 respectively.
  These five vectors free external storage with528B40(0,data) only when their allocation flag is set.
- Type totals0x208: count/flags+0,data+4,inline+8; AEBC20 cleans it up.

## Distance and sampling

26 engine units =1 RTS metre, not1 tactical metre. Cursor BDE937 divides by26; proxy BD7607 also
multiplies by live float[1DA3F48], stock .35. B91FC2 copies this setting from GD descriptor+244;
property name is MultiplicateurMetreRTSVersDistanceFeedbackTactique. Thus tactical metres = native/26
* multiplier. This omission caused the original3000m ring to display1050m. Read the multiplier live.

Use an even16..512-cell Cartesian grid over the sight disk, initially at most32 cells, then progressively
halve spacing until every fine endpoint is sampled. Multiple distances preserve hidden-near/visible-far
islands. Ring360 segments,720 terrain vertices,4 tactical metres wide. Default512 gives13.67m spacing
at3500m sight. Query chunks target3000us and at most512 slots; a single game call can exceed the budget.

Accumulated motion>.1 tactical metre marks moving; cap at64 cells and repeat completed moving sweeps.
After400ms without motion restore configured detail. Freeze the full snapshot, sight point, forest
interpolation and radius per sweep, reacquiring engine pointers every chunk. Keep the previous same-unit
mesh until a coarse disk is ready; never translate terrain vertices. Selection, callback gaps>2s,
scale changes, movement>radius/16 while moving, or material sight-range changes restart sampling.
Moving range tolerance25 tactical metres; stationary tolerance1m. Stationary refresh2s after completion.

## Mesh and task lifecycle

`los_mesh.h` supplies40-byte vertices: XYZ,ARGB,U,V,extrudeXY,width,dash. Use U13000,V.5 and zero
extrusion/style. U0 or V0 suppresses filled geometry in the game shader. Vertex offset is rawZ+26
engine units (about.35 tactical metres). Shade FF402060, clear00402060, ringFFFFC060. Opacity scales
shade alpha. Mesh allocation is batch vt0(out,verts,indices,0,0), commit vt2(handle); output20 bytes:
vertices,indices,shortIndices,baseVertex,handle. Quad winding0,3,1/0,2,3. Submit64 quads per allocation;
handle both16/32-bit indices and validate the16-bit base. Commit failed allocations without writes.

Switch detail levels only when each full level is sampled. Uniform patch reduction requires every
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

## Verification

`sh tools/wgmod/build.sh` builds the PE32 DLL without CRT. `sh tools/wgmod/tests/run-los.sh` runs the
current ground-query/producer/mesh/task checks against mocked engine calls. The Linux harness runs on a
MAP_32BIT ucontext stack so engine u32 pointer fields round-trip real stack addresses. ASan warns that
ucontext switching is not fully supported; sanitizer results are limited. Mocks and ABI inspection do
not establish game runtime safety, numerical equivalence or native performance.
