# Future plans

Ideas for the Karolcha edition that are not done yet. None of this is promised, and the order may change. Comments are welcome in the [issues](https://github.com/Karolcha100/DUI-karolcha-edition/issues).

## Smooth line of sight
Hidden ground is drawn as a grid now, and its edge follows the grid's squares. The goal is one continuous surface with a smooth edge, which also follows a moving unit more fluently.

**How it could work.** Dostoyevskiy's suggestion: keep a copy of the world (heights, woods, buildings) from the start of the match and calculate on separate threads. The game would then only be asked about what changes, such as smoke.

**To find out first:**
- how much memory the copy takes, and how long it takes to make when a match loads
- how much processor time the threads need, also on older computers
- whether the results still match the game's own, as the current ones are checked to do

**So far:** the copy exists and takes about 11 MB for a map of 10 × 10 km. Outside the game, a full circle of 3500 m takes about 10 ms on one thread, and 0.4% of its points differ from whole rays. Next come the same measurements in a real match, then the drawing.

**A choice of modes**, so that nobody has to pay for what their computer cannot give:

| Mode | What it does |
|---|---|
| Off | No line of sight tool |
| Exact | Every point asked of the game, as in the original. Slow to fill in |
| Fast | The current grid |
| Smooth | The new one |
