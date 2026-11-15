# wgtool

Headless Linux command-line tool for Wargame: Red Dragon data files: edat `.dat` packages and `.ndfbin` NDF binaries.
Built on the core of [TK3600/moddingSuite](https://github.com/TK3600/moddingSuite) (MIT), with the WPF GUI removed.

## Running

```sh
tools/wgtool/wgtool <command> ...
```

The wrapper uses the .NET 9 SDK in `~/.dotnet` (or `$DOTNET_ROOT`) and rebuilds automatically when sources change.

A **SOURCE** is a loose file, or `PACKAGE.dat::inner\path` for a file inside a package (`/` also works).

| Command | What it does |
|---|---|
| `list PACKAGE.dat [SUBSTRING]` | List files in a package. Set `WGTOOL_OFFSETS=1` to show offsets |
| `find DATA_DIR SUBSTRING` | Find which packages contain a path |
| `extract SOURCE OUT_FILE` | Write raw bytes of a packaged file |
| `ndf-classes SOURCE [SUBSTRING]` | NDF classes with instance counts |
| `ndf-dump SOURCE [OUT] [--class X]` | Readable dump of all instances |
| `ndf-show SOURCE ID [--depth N]` | One instance, with references expanded inline |
| `ndf-script SOURCE OUT_FILE` | Upstream's incomplete NDF script export; see limitations below |
| `ndf-check SOURCE` | Round trip parse → write → parse; compare bytes, falling back to instance/property signatures |
| `ndf-set SOURCE OUT.ndfbin ID.Prop=VALUE ...` | Edit existing values; output is compressed like the original |
| `replace PACKAGE.dat INNER NEW_FILE OUT.dat [--force]` | Copy a package and swap one file in the copy, then verify every file |

## Example

```sh
P="Wargame Red Dragon/Data/WarGame/PC/131544/NDF_Win.dat"
I='pc\ndf\patchable\ui\components.ndfbin'
tools/wgtool/wgtool ndf-show "$P::$I" 2226 --depth 1          # in-game HUD resource
tools/wgtool/wgtool ndf-set "$P::$I" /tmp/c.ndfbin '2227.ScaleUnitInsideMinimap=1.5'
tools/wgtool/wgtool replace "$P" "$I" /tmp/c.ndfbin /tmp/NDF_Win_mod.dat
```

## Patch chain

Each numbered folder under `Data/WarGame/PC/` is an update, and later ones ship newer copies of changed files.
This repository targets build `131544`; individual files may come from earlier folders.
Use `find` to see every version of a file in your local installation.

## Source layout

- `src/Program.cs`: usage text, command dispatch and usage-error exit status.
- `src/CommandLine.cs`: shared argument parsing and filtering.
- `src/GameFiles.cs`: package opening and loose/package source loading.
- `src/PackageCommands.cs`: package listing, search, extraction and verified replacement.
- `src/NdfCommands.cs`: NDF inspection, export, round-trip checking and edit commands.
- `src/NdfEditor.cs` / `src/NdfFormatter.cs`: typed edits and readable value formatting.
- `vendor/moddingSuite/`: adapted upstream readers, writers and data models; version pinned by `UPSTREAM_COMMIT`.

## Verified

- `ndf-check` is byte-identical (ignoring the compression flag) for `ui\components`, `ui\cluster`, `ui\managers`,
  `ui\logicmanagers`, `gameoptionsinterface` and `gfx\everything` (21 MB uncompressed).
- `replace` with unchanged content reproduces the game's own `NDF_Win.dat` byte-for-byte.
- Not yet tested in game.

## Changes from upstream moddingSuite (all in `vendor/`)

- GUI-only code removed (`NdfBlob` export commands, `NdfPropertyValue` details navigation, unused WPF/IronPython usings).
- `Point3D` stand-in in `src/Compat` (WPF type).
- `Utils.ByteArrayCompare` no longer calls `msvcrt.dll memcmp`; `SaveDebug` writes to the current directory.
- The NDF reader keeps the on-disk TOPO order and the writer reuses it. Upstream re-sorted it by class id, so rewrites weren't byte-identical.
- The V2 package rebuild keeps Eugen's 8 KiB file alignment instead of 200-byte gaps.

## Known limitations

- `ndf-script` uses upstream's incomplete script exporter. Object references throw `NotImplementedException`;
  use `ndf-dump` for readable output of files containing them.
- `TransTableReference` values display wrong names (e.g. `ShowUnitInfosHotkey = CreditsDescriptor`).
  moddingSuite indexes the TRAN table directly; the real path probably goes through IMPR. Bytes are preserved, so this only affects display.
- `ndf-set` only edits properties that already have a value, of scalar, string, vector or colour types.
  It can't edit references, lists or maps yet.
