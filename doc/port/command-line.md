# Command line

This document describes the options of `RETALC.EXE` and of the profile images, and the flights that
the tests and profiles start with them.

## Options

`ParseProgramOptions` in `src/a_main.c` reads the command line. An option's letter may be small or
large. Anything that is not an option, unknown ones included, is taken as the directory of the
game's files.

| Option | What it does |
|---|---|
| `/S` | no title; starts at the menu |
| `/T` | the title only |
| `/M` | sets the machine up, puts it back and ends: no title, no menu, no sound driver |
| `/Z` | Zulu Alert |
| `/1` | Zulu Alert, one frame |
| `/C` | Zulu Alert, one frame with the cannon fired, an explosion and the missile camera chosen, for `wmake flight-smoke` |
| `/N` | the port's own: no collisions, no missile hits, no crash or bad landing ([`collision.md`](../game/collision.md), D015) |

`/P` and `/A` also start Zulu Alert, and do no more than that in the game. In the profile images
(`RETAL_PROFILE_OUTPUT`) they and three more have a meaning. A count of frames may follow as in
`/P:100`; without it there are 600.

| Option | What it does in a profile image |
|---|---|
| `/P` | flies the arc below for the Open Watcom sampler, `wsample` |
| `/A` | flies the same arc and shows it |
| `/G` | runs the real game loop, starting from the arc's bank and pitch |
| `/L` | the same with the timer installed, and reports the interrupts it counted |
| `/X` | turns the grid of dots on, as the X key does |

These images also take `-` for `/`, because `wsample` would take a `/` word for part of the
program's path.

## Starting a flight at once

`/Z` starts a Zulu Alert ([`zulu-alert.md`](../game/zulu-alert.md)).

```bash
wmake flight-run
```

This builds the game and runs `RETALC.EXE /Z` in DOSBox-X, in the directory with the original's
files. [`dosbox-x.md`](dosbox-x.md) says how to name that directory. In the original's own
directory, `RETALC /Z` does the same.

There is no menu and no debriefing. The flight is in theatre 0, Arizona, in the F-22 and at rank 1,
and the program ends with it. Esc twice ejects, and once more ends the flight. Arizona has 467
objects and clouds of its own, so the scene has 490 Entities.

## Fixed flight arc

The profiled flight is a fixed one, so that two builds draw the same frames: banked 45 degrees to
the left, the nose about 5.6 degrees down, five ticks a frame, and no input. `/P` installs no
interrupt routines, since the sampler needs the timer, and does not turn pages, since that would add
the wait for the screen to the numbers.

`wmake flight-arc-run` shows the same arc with `/A:600`. F1 to F12 change the view and Esc stops it.

## Smoke test

`wmake flight-smoke` runs `/C` against the original files and passes when the program ends with
status 0. So the resources load, the fighters are placed, and one frame with an explosion is drawn
without a fault. It does not look at the picture.
