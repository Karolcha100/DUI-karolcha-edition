# Minimap compass — build 131544

The native in-game minimap is `TUIWargame2InGameMinimapComponent`, primary vtable
`0x1A02AF8`. Draw is slot 2, `0x120DF10` (thiscall, `ret 4`), and layout is slot 9,
`0x1210100`. The compass wraps Draw for every instance, leaves native drawing in
place, and appends four upright letters using the incoming, unrotated context.
It retains no widget or simulation pointer between callbacks.

| Field | Meaning / evidence |
| --- | --- |
| widget `+0x14` | Screen rectangle, used by Draw and layout via `0x5A3840` |
| widget `+0x26/+0x27` | Native visibility flags |
| widget `+0x8C -> +0x44` | Style reference; layout `0x1210145`, Draw `0x120E4DA` |
| style `+4 -> +0xC -> +0x10` | FillRect drawer (the same chain as the selected-unit panel) |
| widget `+0x90` | `TUIWargame2InGameMinimapResources` |
| widget `+0x98` | Native drawing alpha |
| widget `+0xC4` | Native minimap size multiplier; zero means hidden (`0x120DF64..0x120DFDE`) |
| widget `+0xD0` | Applied camera rotation in radians, including the native snap transition |
| resource `+0x18` | NorthTexture, components #2227 -> #2254, `Minimap/North.png` |
| resource `+0x58` | RotateWithCamera; `+0x59` is RotateCameraSnap90 |
| `*0x204E280 +0x1C` | Map north angle in degrees, multiplied by `*0x1956EB4` (pi/180) |

Draw builds the map rotation at `0x120E2A2..0x120E2F6`, using `+0xD0` only when
RotateWithCamera is true. It constructs the north texture's additional rotation
at `0x120FA78..0x120FACF` from the map north angle, then composes it into that map
context. Layout puts the north marker at `(sin(angle)*halfWidth,
-cos(angle)*halfHeight)` relative to the centre (`0x12101F4..0x121028C`), confirming
that zero degrees points up. Matrix builder `0x540E30` uses cosine/sine columns
`(cos,sin)` and `(-sin,cos)`, so clockwise screen bearings are:

```
angle = mapNorthDegrees * pi/180 + (RotateWithCamera ? appliedCameraRadians : 0)
N = (sin(angle), -cos(angle))
E = (cos(angle),  sin(angle))
S = -N; W = -E
```

The overlay calls the same `0x531870` cosine/sine helper (cdecl, writes four
floats). Letter centres intersect each bearing with an inset rectangle, accounting
for each glyph's ink bounds. Labels stay upright and use 12 HUD pixels, the HUD's
muted olive line colour and a one-pixel dark text shadow. `[panel] scale` does not
resize the native minimap; the compass follows its native style scale instead.

`install_minimap()` fingerprints Draw, layout, vtable, cosine/sine, style lookup
and shared rectangle/batch rendering independently of panel and rail settings.
The compass only changes the vtable draw slot; events leaves native minimap Draw
untouched (beacons keep the stock pulse). Its transaction is independent of
rail/events and needs no allocation or input/destructor hook.

`tests/check-minimap.py` checks the supplied executable and orientation ABI.
`tests/rail.c` checks quarter turns, an intermediate angle, wide/square rims,
multiple HUD scales, non-overlap and both batch index widths against FillRect.
`tests/startup.c` checks disabled/standalone installation, altered and unreadable
dependencies, protection/flush rollback, and installation alongside events.
Native Windows validation of appearance, north-arrow alignment through camera
rotation/snap, minimap size choices and replay/observer views remains pending.

## Map rotation source (ground captions)

Draw (`0x120DFF2..0x120E02B`) takes the camera from resources `+0x54` and passes
`0x53D7E0` the vectors `(0,-1)` and the camera's ground direction `(+0x194, +0x198)`.
`0x53D7E0` returns `acos(dot)` of the normalised pair, negated when the cross
`a.x*b.y - a.y*b.x` is positive, so `theta = -sign(f.x)*acos(-f.y)`. With
RotateCameraSnap90, `0x1205280` snaps it to quarter turns (with hysteresis from
resources `+0x5C`), and `+0xD0` animates toward the result. wgmod's ground captions
(view.h) take `+0xD0` when RotateWithCamera is on, and 0 otherwise: screen right is
`(cos theta, -sin theta)` and screen top is the camera's direction `(-sin theta, -cos theta)`.
