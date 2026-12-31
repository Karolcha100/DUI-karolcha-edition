# Changelog

What changed in each release of the Karolcha edition. [CHANGES.md](CHANGES.md) compares it with the original DUI.

## v1.0-karolcha.5 (not released yet)
- **The line of sight grid keeps up with a moving unit.** It has its finest detail in every update. In a match with "Time per frame" at 3 ms an update took 46 ms on average. A unit you select shows its whole picture almost at once.
- **Smoke shows on the grid** about a tenth of a second after it lands or clears, in tests outside the game.
- **Smoother frames with the grid on.** The grid is prepared on a thread of its own, and the grid and order lines are drawn once a frame instead of twice.
- New switch: BATTLEFIELD, "Fast line of sight". Off brings back the old, slower way.

## v1.0-karolcha.4
- Landing, climbing and descending helicopters show a circle instead of a line to a stray point.
- New defaults: orders of all units always on, the bell and binoculars go out after one alert, larger status tiles, a denser and fainter line of sight grid, no minimap compass.
- [GUIDE.md](GUIDE.md) explains every feature. Screenshots in the README.

## v1.0-karolcha.3
- A red square around the enemies your selected units are firing at.
- Order lines stay readable from a high camera, have no gaps with many units, and follow the road on long drives.
- Banners stand one under the other, each kind for its own time.
- Options page with larger text, scrolling and sliders.

## v1.0-karolcha.2
- First published release. [CHANGES.md](CHANGES.md) lists what the edition adds to the original.
