# Selection, control groups and the left HUD block

Build 131544, static analysis only (2026-12-27); in the first run the panel did not show (see the cells below). Used by
`tools/wgmod/src/selection*.h`.

## Selection handler

`H = [0x201DF18]`, `TSelectionHandlerInGame`, vtable `0x1987E84`.

| Offset | |
|---|---|
| +0x54 / +0x58 | pending ids: data, count |
| +0x84 / +0x88 | committed ids: data, count (sorted, no duplicates) |
| +0x14C | the type the panel focuses on (string) |
| +0x15C | logic holder: `[holder]->vt[1]()` = logic; +0x2C unit map, `[+0x28]+8` the local team's id |
| +0x160 | resources (key bindings) |

- `0x9935F0(H)` clears the pending ids, `0x991C00(H, id)` adds one, `0x99D040(H, id)` toggles one.
- `0x996EC0` commits every manager tick: drops units that cannot be selected (`H->vt[16](unit proxy)`, used at
  `0x99E4D1`), completes stacks, sorts, tells the listeners.
- Tab: `0x9AB920(H, key event, byte *consumed)`, which moves the focus to the next type (`0x992F50`, Shift `0x993330`)
  and hands the key on to `0x99A090`. Bound key: `[[[H+0x160]+0x48]+0x68]+0xC`. Event: +0 Ctrl, +1 Alt, +2 Shift, +4 key,
  +8 pressed.

A unit is the player's own when its link-team proxy (key table offset 0x88) +0x18 is the local team's id.

## Control groups

`R = [M+0xB0]`, vtable `0x19B4608`, `M` the in-game manager (`[left block+0xC0]`). Group n: ids `[R+0x2C+16n]`, count
`[R+0x30+16n]`. The key handler `0xAC9C80` takes n from the digit itself (key - '0', so 0 is group 0). Recall:
`0xACA6C0(R, n, replace)`, replace = 0 adds to the selection.

## UI module keys (offsets in the table at `[0x2026170]`)

0x3C damage, 0x80 HP descriptor, 0x88 link team (+0x18 team), 0x138 company (+0x18 stack id), 0x164 fuel, 0x174 label,
0x188 supply (+0x1C max, +0x20 now), 0x1A0 transporter, 0x1AC company's units.

Label descriptor (`DescFind([unit+4], key 0x174)`): +0x1D supply, +0x20 command, +0x21 plane, +0x28 company name token,
+0x38 NATO symbol texture, +0x3C the plain one. Both textures are of the kind the weapon icons are.

## Left HUD block

`TUIWargame2InGameHUDLeftCubeAction`, vtable `0x19FFE84`, 0xF0 bytes. Draw `0x11D0A30`: layout if needed (`0x10C4250`),
update `0x11CFD90`, children. Input `0x11D0D00`: children, then consumes everything inside its own rectangle.

| Offset | |
|---|---|
| +0xC0 | M |
| +0xC4 | vertical list: 3D view's title, 3D view list, airport list, title, button bar, each in a cell |
| +0xC8 / +0xCC | airport list / 3D view list; +0xC8 of a list is its item count |
| +0xE0 | airport toggle (+5 checked); `0x1169490(button, on)` sets it without telling the listener |
| +0xEC | the 3D view is wanted (setter `0x11CC850`); the update attaches or detaches it |
| +0xEE | the player has an airport (`0x11C4F50`, which also opens the panel when that starts) |

A list (`0x10CB2E0(list, widget)`) wraps every item in a cell of its own (`0x10C70A0`, vtable `0x19EA854`, item at +0x68
and its only child). The list's children are the cells, so the item after the airport is the airport's cell's next
sibling's child. Going from the airport itself gave nonsense, and the panel stayed off without a word.

Open the airport: check the toggle, `0x11C5550(L)`. Close: uncheck, `0x10D0480(list)`, `0x10C11A0(L, 0)`. That is what the
toggle's own listener does (`0x11CB0C0`). Neither the draw nor the input of children tests the parent's rectangle, so a
child moved elsewhere with `0x10C3D20` still draws and takes clicks.

## The game's own multi-selection strip

`TUIWargame2InGameHUDSelectionPanel` (vtable `0x1A0185C`, draw `0x11F9E90` = update `0x11F8CE0` + children, input
`0x10C5290`) sits at the bottom centre. The update gives it one of two contents:

| Offset | |
|---|---|
| +0xB4 | `SelectedCompanyInfoPanel`, the selected-unit panel: one kind of unit selected, or hovered |
| +0xB8 | `MultiSelectionPanel` (vtable `0x1A00824`): labels for a selection of several kinds |

The mod runs the update and leaves the children out while +0xB8 is set and its own panel is up.

## Helicopters

`TMouvementHandlerHelicopter` (sim key 0xA8, vtable `0x19BA3FC`): state +0x160; its IsMoving (`0xCE1E60`) is false for
states 2, 3, 10 and 17. No state was found that tells the ground from the air for sure, so the panel compares the unit's
height with the terrain. +0x1AC is the distance flown, not the altitude.

## To check in the game

- `dui.log`'s `selection panel: on` line (the block's and the title's rectangles), or its `off` line with the reason
- a mixed selection: nothing at the bottom centre until a stack is picked, and clicks there reach the battlefield
- the panel's place and scale, and the airport moved above the tab bar
- the 3D view in the rail: size, turning it with the mouse
- picking, Tab and SELECT ALL; what the selected-unit panel focuses on meanwhile
- hovering / landed / landing, laying smoke
