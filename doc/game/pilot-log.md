# Pilot log and pilot selection

`RETAL.LOG` holds all data that the game keeps between two runs: six pilots, the table of Top Guns,
the missions that each pilot has completed, the weapons last chosen, the controls and the
head-to-head settings. This document describes the file, its loading and saving, and the page where
a pilot is chosen. The original is `frontend.inc` (`d803..dc01`, `e19f..e3ba`, `e828..e921`),
`session.inc` for the log a new game starts with, and `comms.inc` for its check sum.

`src/c_pilot.h` has the layout of the file.

## Constraints

- **The log is 779 bytes, and its layout is fixed.** Some of its regions overlap.
- **A file may be longer, and the original runs the rest.** It jumps into the bytes after the log,
  if there are any (`RunLogFileExtension`, `dbfc`). This allows a file to run arbitrary code. The
  port omits it; see "In this port".
- **A bad file changes nothing.** The log is read into a buffer and taken over only when it is long
  enough and its check sum is right. Otherwise the built-in log stays in use.
- **The flight changes the log too.** The I key flips the HUD's colour between white and black, X
  the grid of dots, and a mouse or joystick button pressed with Alt takes a new key (`session.inc`
  `e9ef..e9f9`). These are bytes of the log itself, so the next save keeps them.

## Loading and saving

`RETAL.LOG` is looked for in the current directory first and then in the game's (`db1c..db3a`). With
neither, or as soon as a problem with the disk stops it from being opened, the game asks for the
disk; Esc there plays with the built-in log (`session.inc` `e996..ec9f`): no pilots but six missing
in action, and the original's names in the Top Guns.

Saving works out the check sum and writes 779 bytes over the start of the log it finds, in the same
order. With neither, the game asks for the right disk once and then creates one, in `\RETAL` if
there is such a directory and in the current one if not (`d872..d9ba`). The message on the screen
distinguishes the reasons for a failed save: the disk is full, write protected, or missing. DOS's
critical error handler is replaced for this (`d3be..d3e4`) from the start of the program, so a disk
problem while a resource is read ends up at the game's own request for the disk too. Until the first
round of the title pages is complete, however, a failed read ends the program.

The check sum is a CRC of 16 bits (`CalculateCRC16`, `cfb3..cfdd`), which head to head's packets use
too. The first two bytes start a 16-bit state, the polynomial is `1021h`, and 16 zero bits end it.
The stored value is the result rotated right by one and combined with `484bh` by exclusive or.

## Pilots

- A name has at most 12 capital letters, and the last one has bit 7 set.
- A new pilot starts with service 8, survival 6, a score of 0, a war outcome of 7 in every theatre,
  and no completed missions.
- Completed missions are kept a byte a mission and a bit a pilot. While a pilot is in use, the
  working copy marks a completed mission with bit 7 instead.
- A score is 24 bits long. It wraps.
- The aircraft, 0 for the F-22 and 4 for the F-29, is not part of a pilot's record.
- The Top Guns are sorted by score, highest first. The rank shown there is the one that the caller
  hands over in `active_rank`, not the record's own.

On the page a pilot is chosen with previous and next, or by typing a name. A new name enrolls, if
one of the six places is free. Retiring and promoting ask first, and Esc goes back to the pilot
before.

## In this port

`src/c_pilot.c` works on the log in memory, `src/i_pilot.c` reads and writes the file, and
`src/f_pilot.c` with `src/f_menu.c` draws the page where a pilot is chosen. `CalculateCRC16` is in
`src/m_math.c`.

- **The files are interchangeable.** The original can read what the port writes, and the port what
  the original wrote. `PilotLogImage` is a plain array with named offsets into it (`src/c_pilot.h`),
  because regions overlap, and an edit leaves every byte alone that it does not know.
- **Bytes after the log are never run.** The port omits the original's jump deliberately. It reports
  the extra bytes, ignores them, and keeps them when it saves.

### Tests

- `tests/pilot_test.c`: a known check sum, a new pilot's fields, the clearing of that pilot's
  missions, and the order of scores above 16 bits.
- `tests/pilot_dos_test.c`: the file as written, and extra bytes that survive a save.
- `tests/armament_test.c`: the 89 bytes of weapons at the log's start, and the loading rules.
- Compile-time checks in `src/c_pilot.c` hold the sizes and offsets: 43 bytes a pilot, 17 a Top Gun,
  the ten of them ending where the pilots begin.

The page and the changes to the log were checked against the assembly. The file has not been
compared with one that the original wrote in the same session.
