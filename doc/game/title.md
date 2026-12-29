# Title sequence

This document describes the pictures shown between the start of the program and the main menu: the
publisher's logo, the title, the credits, and two pictures that lead into the game. The original is
`main.inc` `007e..01d8`, with two helpers of `frontend.inc` (`e43d..e45a`).

## Picture sequence

| Picture | Resource | Palette | Where | Wait |
|---|---:|---:|---|---:|
| Ocean's logo | 0 | 2 | 240x76 at (40, 70) | 2.5 s |
| title | 1 | 3 | full screen | 7.5 s |
| credits: three texts of resource 3 over the cockpit | 2, 3 | 13 | full screen; the texts 208x60 at (56, 41), 304x21 at (8, 136), 240x22 at (40, 167) | 10 s |
| the cockpit alone | 2 | 13 | full screen | 5 s |
| Cheyenne Mountain | 4 | 4 | full screen | 10 s |
| Tactical Air Command | 5 | 7 | full screen | 10 s |

The palettes are entries of `PaletteTableBase` in `palettes.inc`. The waits are counted in game
ticks, 100 a second.

The title, the credits and the cockpit repeat until a key or a joystick button is pressed
(`@@AttractLoop`, `00eb..01b0`). A press goes on to the last two pictures, each of which another
press cuts short. In the first round a press on the title only ends its wait, and the credits still
follow (`FirstPassLatch`, `00f8`), because that round also loads the fonts and the sprites.

The music's volume goes up a step with each of the last two pictures (`01bd`, `01cc`).

## Constraints

- **The pictures are unpacked into the read buffer,** and drawn from there. The credits stay in Seg3
  from the first round on, at the place where a flight's objects will be ([`memory.md`](memory.md)).
- **The handling of a failed load changes during the sequence.** Until the last two pictures it ends
  the program. From there on the program asks for the disk and tries again (`01b7`).
- **The cache is turned on and off here** ([`resources.md`](resources.md), "Cache").

## In this port

`RunBootTitleSequence` in `src/a_main.c` shows the pictures. `LoadResidentArt` loads the fonts and
the sprites in the first round, and `ShutdownAndExit` ends the program after a failed load.

The pictures are unpacked into Seg2, which later holds the menu's background and the flight's
models. A copy may read a little past the end of a short picture, so the port clears `ff00h` bytes
of Seg2 before it unpacks each one. It reads the credits again in each round, from the cache
([`memory-model.md`](../port/memory-model.md)).

### Running the title sequence

`wmake title-run` shows the title alone, with the original installation as a read-only drive `R:`.
In the game's own directory, `RETALC /T` does the same, and `RETALC /T R:` reads the files from
another place. `/S` skips the title.

After the last picture the program ends. The DOS prompt should take input at once, in the text mode
it had: then the keyboard, the timer and the video mode were put back.

### Tests

`wmake title-smoke` runs `tests/main_test.c` in DOSBox-X with the original files, once as a VGA and
once as an EGA. Its keyboard ends the waits at once. It covers a full round, a press in the second
round, and a press on the first title after which the credits still come. It draws nothing, so it
does not check the pictures.

No picture has been compared with one captured from the original; that comparison is still made
visually (D009 in [`design.md`](../port/design.md)). To make one, run both programs with the same
VGA settings and compare each picture, its place, its colours, and what a key does. Do not add
captures of the original to the repository. Hashes of whole pictures were removed, because they came
from the port itself.
