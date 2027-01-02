# Selection, control groups and the left HUD block

Build 131544 (2026-12-27). Static analysis, corrected after two runs in the game; what `tests/startup.c` runs against the
game's own code is marked (run). Used by `tools/wgmod/src/selection*.h`.

## Selection handler

`H = [0x201DF18]`, `TSelectionHandlerInGame`, vtable `0x1987E84`.

| Offset | |
|---|---|
| +0x54 / +0x58 | pending ids: data, count |
| +0x84 / +0x88 | committed ids: data, count (sorted, no duplicates) |
| +0x14C | the type the panel focuses on (string) |
| +0x15C | logic holder: `[holder]->vt[1]()` = logic; +0x2C unit map, `[+0x28]+8` the local team's id |
| +0x160 | resources (key bindings) |

- `0x993030(H, const int *mode, const array *ids)` sets the pending ids, mode 0 replaces (run). Array: capacity, -, data,
  count. A control group's recall ends in it, through `H->vt[10]` = `0x9A5AA0`.
- `0x9935F0(H)` clears the pending ids, `0x99D040(H, id)` toggles one. `0x991C00(H, id)` is the mouse's way to add one: it
  does nothing, without a word, for an id that is not in the map at H+0x110 (run), so it cannot hand over a selection.
- `0x996EC0` commits every manager tick: drops units that cannot be selected (`H->vt[16](unit proxy)`, used at
  `0x99E4D1`), completes stacks, sorts, tells the listeners.
- Tab: `0x9AB920(H, key event, byte *consumed)`, which moves the focus to the next type (`0x992F50`, Shift `0x993330`)
  and hands the key on to `0x99A090`. Bound key: `[[[H+0x160]+0x48]+0x68]+0xC`. Event: +0 Ctrl, +1 Alt, +2 Shift, +4 key,
  +8 pressed.
- A key's way there: the window's messages (`0x7CBDC0`, `0x7CB140`) turn the scan code into a key (table built at
  `0x7CEB00`: 0x0F -> 9), set the key table (los-notes.md) and queue an event; `0x7CB5F0` hands every event to every active
  layer (`0x7D3490`), and the selection's listener (`0x99B0B0`) calls `H->vt[3]` for each keyboard event, used up or not.
  The hook left no line in the log of the third test, but did in the fourth, where Tab works. The panel also looks at the
  key table once a frame.
- The key table and +8 of a queued event name keys by their place on a French keyboard: scan code 0x10 is `A`, 0x11 `Z`, 0x2C `W`.
  The event also has the key as Windows names it: 0x24 bytes, +4 what (4 pressed, 8 repeating, 0x10 let go), +8 the game's key,
  +0xC the message's wParam, +0x10 3 for a key, +0x18 modifiers (1 Shift, 2 Ctrl, 4 Alt). `0x7CB6B7` is the only call of `0x7D3490`;
  the drawing's shortcuts are taken there (`rh_key`, rail.h).
- The key table has the left and right Shift (0xA0, 0xA1) only; 0x10 is never set.

A unit is the player's own when its link-team proxy (key table offset 0x88) +0x18 is the local team's id.

## A unit's two ids

The UI's id of a unit (selection, unit map, `0xC000002F`) is not the sim's (`0x0000001D`), and neither half of it matches.
The fourth test showed empty tiles because the panel asked the sim's collections with the UI's id. The link: a sim module's
bridge (+0xC) has the sim's copy of the UI data at +0x1C, and every such data object has the UI's id at +0x14 (`0x131B3E6`
looks a unit up by it). `0xAF86E0` makes the bridge, the UI's copy and the entry in the unit's module map from the same id.
The panel uses the state engine: bridge vtable `0x19A2764`, data `0x1A12268`, current order token at data +0x18.

## Control groups

`R = [M+0xB0]`, vtable `0x19B4608`, `M` the in-game manager (`[left block+0xC0]`). Group n: ids `[R+0x2C+16n]`, count
`[R+0x30+16n]`. The key handler `0xAC9C80` takes n from the digit itself (key - '0', so 0 is group 0). Recall:
`0xACA6C0(R, n, replace)`, replace = 0 adds to the selection.

## UI module keys (offsets in the table at `[0x2026170]`)

0x3C damage, 0x80 HP descriptor, 0x88 link team (+0x18 team), 0x138 company (+0x18 stack id), 0x164 fuel, 0x174 label,
0x188 supply (+0x1C max, +0x20 now), 0x1A0 transporter, 0x1AC company's units.

Label descriptor: it belongs to the stack's descriptor, not the unit's. `D = DescFind([unit+4], key 0x138)`, then
`DescFind([D+0x18], key 0x174)` (as `0x11EC9B0`): +0x1D supply, +0x20 command, +0x21 plane, +0x28 company name token,
+0x38 NATO symbol texture, +0x3C the plain one. Both textures are of the kind the weapon icons are.
Which one the player has on the labels: TUnitIcon +0xCC, 1 plain (RTS), 2 NATO (`0x11BC7D0`, option IconType).

The label of a stack from the UI's side: `[module(proxy of the stack id, key 0x174)+0x48]` (as `0x9B5081`).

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
child can stand elsewhere.

Moving a list takes more than `0x10C3D20` (SetRect). That tells the children to lay themselves out again, they tell the
list, and the list's `vt[14]` (`0x10D4730`) drops its own layout, so the next draw puts it back (run). With +0x26 bit 4 (in
a layout pass) set around the call the list is not told and keeps the rectangle (run): `sl_move_list` in `selection.h`.

A widget with +0x27 bit 0 (hidden by its parent) is neither drawn (`0x10C4B90`) nor given input (`0x10C5290`). The panel
sets it on the title "GAME PANEL" and the HQ / CHAT / AIR COMM bar and puts its tabs on the bar's buttons. Those are not
laid out any more once hidden, so their place is worked out from the bar's row: 10 in from both sides of the block, 4 below
the row's top, 42 high (at interface scale 1, block 426 wide; measured in the third test's log).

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
- the tabs on the game's three buttons, and the airport right above them
- the 3D view with the 3D button on (`3D view` line in `dui.log`): size, turning it with the mouse; above the tabs with one
  stack selected, above the airport with one plane (taken to be in the handler's committed ids like any other unit, not
  proven); gone with several or none selected and while the list of units or of groups is open
- movement icons (moving, fast, reverse, attack move, hovering, landed). An idle unit's tile is empty, as in the design.
  `dui.log`: a line per kind of order (`unit .., state .., its stack's order ..: move`), one per status the first time it is
  drawn (`status icon shown: move`), and `units without a state engine in the sim` if the lookup below fails
- Tab: `Tab reached the game's handler`, `Tab seen in the key table only`, `Tab picks stacks` or `Tab left to the game: why`
- picking (Shift+click too, which never worked before) and SELECT ALL; what the selected-unit panel focuses on meanwhile
- hovering / landed / landing, laying smoke
