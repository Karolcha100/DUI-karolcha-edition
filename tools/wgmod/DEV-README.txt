Dostoyevsky UI, Karolcha edition: the DEV tab

Nothing here is needed to play. It is for finding out what is wrong, and for
measuring. To get the tab: options menu > DOSTOYEVSKY UI > START >
"Developer tab" (dui.ini: [dev] tab=1). Everything in it is off or on its
shipped setting until you change it, and RESET THIS TAB puts it back.

With the tab on, two settings under SIGHT go further than without it: "Drawing
range" under 3500 m ([los] range_m) and "Processor threads" over 1 ([los]
threads). Their rows are then red. Switching the tab off puts them back to
3500 m and 1.

None of it changes the battle itself, gives orders, or sends anything over the
network or the internet. As shipped, everything that collects information is
off, except the small log. All files it writes are beside WarGame3.exe, and stay
there until you delete them.


LOG

"Detail of dui.log"                                     [dev] log
  SMALL    (as shipped)
           - the mod's version, and each feature that was installed or could
             not be
           - settings you change in the menu, and their new values
           - once a match: the players' names with their team, and who
             surrendered; the match clock's kind; how long the copy of the map
             took
           - the first time something works or is missing, such as the line of
             sight tool's first picture
           - steps and results of the self-tests and the benchmark
           - faults, and features switched off because of them
  NORMAL   SMALL, and also:
           - every minute of a battle: frames a second, the average frame, the
             time the slowest 1% take, the longest one, and the mod's drawing
             on the ground. This does not need "Frame times on the screen"
           - with it, what the right HUD, the selection panel and the work on the
             game's own thread take
           - how long the unit panel, the labels, the order lines and your own
             drawing took, each every 10 to 30 seconds
           - while the smooth line of sight is open, every 10 seconds: how
             many pictures and sights were made, how long they took, and how
             many points differed from the game's own answer. In the mode GRID
             the same check after every 1000 points
           - your units' orders as numbers, planned routes and their length
           - your and your allies' artillery: each round's flight time and how
             far from the aim it goes
           Most of these stop after 12 to 60 lines in each run of the game.
  FULL     NORMAL, but frame rates every 10 seconds, and the lines about order
           lines, drawing and the smooth line of sight do not stop. The log
           grows by some hundred KB an hour.
  None of them has chat, or anything about the enemy that you could not see.
  Changes what is written from then on, not what is in the file already. The
  sync numbers and the line of sight timing below have switches of their own;
  SMALL leaves the timing out even when it is on.

"Largest size of dui.log"                               [dev] log_mb
  When the file reaches this size, one line says so and only faults are
  written after it. NO LIMIT is 0. Every start of the game begins a new
  dui.log and keeps the last one as dui-previous.log.


SYNC IN MULTIPLAYER

"Sync code on the screen"                               [dev] sync_code
  At the top of the battle's screen: the game time and a code of six digits
  and letters, a new one every 10 seconds of game time. It is made from the
  position, damage and suppression of all units of both sides. Two players
  who both have it on should see the same code at the same time. If the codes
  differ and stay different, the two games have gone apart.
  The code says nothing about the enemy: not how many units there are, nor
  where.
  Watch the replay right after a battle, without closing the game, and it
  also says whether the replay is the same as the battle was.
  In a match between Linux and Windows both computers had the same codes.
  Costs next to nothing.

"Sync numbers in the log"                               [debug] sync_log
  Writes the same check to dui.log as three numbers every 10 seconds of game
  time, for comparing two logs later.


PERFORMANCE

"Frame times on the screen"                             [dev] frames
  At the top of the battle's screen, new every second: frames a second, the
  average and the longest time of a frame, and how long the mod's drawing on
  the ground takes in each frame, in milliseconds. Only for the screen: the log
  has frame rates of its own from the detail NORMAL on.

"Line of sight timing in the log"                       [los] profile
  Writes a line to dui.log every second while the line of sight is worked out
  in the modes EXACT and GRID. SMOOTH writes its own line every 10 seconds
  whatever is set here. The measuring itself makes EXACT a little slower.

"Graphics benchmark"                                    a button
  During a battle against bots or a replay. Put the mouse on open ground,
  click the button, close the menu, and leave the camera and the mouse alone for 45 seconds.
  It goes through seven scenes: the mod's drawing off, everything on, the line
  of sight with the settings BEST, BALANCED and OLDER PC and in the mode GRID,
  and everything off again. In the line of sight scenes an imaginary observer
  goes round a square of 300 m from where the mouse was, so that each scene has the same work.
  For each you get frames a second, the average frame, the time that the
  slowest 1% of frames take, and the mod's own drawing. It is shown for a
  minute and written to dui.log. Your settings are put back afterwards.
  If all scenes give the same, a frame limit, vertical sync or the graphics
  card decides, and the mod costs you no frames. To see the difference
  anyway, switch vertical sync and frame limits off first.


TESTS

Only during a battle, best against bots. Click the button and close the menu.
Anything you have to do comes first, as a list on the screen where each line
says DONE once it is. After that the test runs by itself: leave mouse and
keyboard alone until it says FINISHED. It shows the time that is left. To start
without doing everything on the list, open the menu and click the button again.
Your settings are put back at the end, also when you open the menu or the battle
ends in the middle. The steps and what went wrong are on the screen and in dui.log.

"Self-test"                                             a button
  To do first: click Launch Battle, if the battle has not started. Have a few
  units on the map.
  Then, in a minute and a half: selects a few of your units, opens the line of
  sight and its layers, the ruler and the GROUPS tab, switches every switch off
  and on, and plays three sounds. Works in replays as well.

"Test everything"                                       a button
  To do first: click Launch Battle; have one unit of each kind your deck has on
  the map; then give four orders: move a ground unit, send a helicopter, let
  artillery fire at the ground, send a plane. Whether their lines and markers
  show is looked at while you do it. The mod gives no orders itself, so this
  part cannot run alone.
  Then, in some two and a half minutes: the same as the self-test, and also all three
  modes of the line of sight, the lists on the rail, drawing with undo and redo,
  and every setting at its lowest and its highest value. The screen flickers
  while it does. What you have drawn yourself stays; only strokes you had undone
  cannot be brought back.
  It cannot tell whether something looks right, only whether it is there.

"Units for "Test everything""                           lines to read
  For each kind: a unit of it in the deck you are playing, how many more kinds
  there are, and how many of yours are on the map. Supply means a truck or
  helicopter that carries it, not a FOB or a command unit. Only your own deck
  and units are read.


"Example deck with all of them"                         a button
  Copies the code of a US deck with every kind of unit the test wants to the
  clipboard, replacing what was there. In the game's armoury choose to import a deck and paste it
  with Ctrl+V. It becomes one more deck; yours stay as they are. The code:
  @AM+AicckBG0SAmJIlgxck+JPyoQkCJDCQUk4JfilEpKKyAs0


THIS COMPUTER

"Write dui-system.txt"                                  a button, two clicks
  WARNING: THIS COLLECTS INFORMATION ABOUT YOUR COMPUTER. It is written to the
  file dui-system.txt beside WarGame3.exe and sent nowhere. Read it before you
  give it to anyone.
  In it are: the mod's version; the processor's name and number of threads;
  the size of the memory and how much is free; the graphics card's name,
  memory and driver version; the size and rate of your screens; the version of
  Windows, and of Wine or Proton; which graphics libraries the game has loaded;
  how long the mod's drawing took in the last battle; and the mod's settings
  you have changed.
  Not in it: your name or the computer's, folders and files, network
  addresses, serial numbers and ids, and other programs.
