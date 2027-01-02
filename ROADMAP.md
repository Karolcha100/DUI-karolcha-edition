# Future plans

Ideas for the Karolcha edition that are not done yet. None of this is promised, and the order may change. Comments are welcome in the [issues](https://github.com/Karolcha100/DUI-karolcha-edition/issues).

## Next version: v1.0-karolcha.13
Written and being tried out in matches, not released yet.

**A RANGES tab** in the options, for the rings around a unit:
- width and colour of weapon ranges, optics, stealth, front armor and the spotting range
- size of the names on the rings, and how much they grow when you zoom out
- width, colour and size of the yellow double ring around the unit whose line of sight is shown
- width and colour of the red square around targets

Until you change something, everything looks as before.

**Smoother movement:**
- the red square goes along with its target instead of jumping five times a second
- the rings around a plane move with it instead of jumping

**Fixed:** with many helicopters on the move, their lines in the air flickered while the camera moved.

**Still to do before the release:** check all of this in matches, and take pictures of the new tab.

## Smooth line of sight
Hidden ground is drawn as a grid now, and its edge follows the grid's squares. The goal is one continuous surface with a smooth edge, which also follows a moving unit more fluently.

**How it could work.** Dostoyevskiy's suggestion: keep a copy of the world (heights, woods, buildings) from the start of the match and calculate on separate threads. The game would then only be asked about what changes, such as smoke.

**To find out first:**
- how much memory the copy takes, and how long it takes to make when a match loads
- how much processor time the threads need, also on older computers
- whether the results still match the game's own, as the current ones are checked to do

**So far:** it works (`[los] mode=smooth`) and is being tried out in matches. The copy covers 17.6 × 17.6 km and is made in under two seconds; everything together takes about 100 MB. In matches 0.4% of points differed from the game. Squads in buildings have it too.

**A choice of modes**, so that nobody has to pay for what their computer cannot give:

| Mode | What it does |
|---|---|
| Off | No line of sight tool |
| Exact | Every point asked of the game, as in the original. Slow to fill in |
| Fast | The current grid |
| Smooth | The new one |
