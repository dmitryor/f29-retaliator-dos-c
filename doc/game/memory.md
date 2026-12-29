# Memory

This document describes where the game keeps its code and data. The original is `Main` in `main.inc`
(`0002..001d`), `InitHardware` in `system.inc` (`d552..d58b`), and the segment table of
`data_cseg.inc` (`fc16..fc27`).

DOS gives the program one block of memory, and nothing is allocated after that. `Main` divides the
block. The segment table holds the size of each region, and `Main` replaces each size with the
region's segment, one after the other from the code segment up.

## Regions

| Region | Paragraphs | Bytes | Contents |
|---|---:|---:|---|
| code | `1000h` | 65,536 | the code, most tables and texts, and the variables |
| Seg2 | `1000h` | 65,536 | working space of the renderer, then the models or the menu's background |
| Seg3 | `1000h` | 65,536 | the stack and the objects of a flight |
| Seg4 | `0f78h` | 63,360 | the instrument panels, and pictures for the menus or the MFDs |
| Seg5 | `02eeh` | 12,000 | pictures of the menus and the panel, and two fonts |
| Seg6 | `0924h` | 37,440 | the sprites |
| Seg7 | `08c8h` | 35,968 | the map of the theatre |
| Seg8 | `01eah` | 7,840 | the sound driver |
| read buffer | `1000h` | 65,536 | packed data on its way in, and full-screen pictures |
| cache | the rest | | packed copies of resources ([`resources.md`](resources.md), "Cache") |

Seg5, Seg6 and Seg7 are used almost to the last byte. The sprites end at `923bh` of `9240h`, and a
map takes `2000h + 2880h + 0800h + 3c00h = 8c80h` bytes, which fills Seg7 exactly
(`DecodeTheatreMap`, `d525..d53c`).

## Constraints

- **A region's contents change with the phase of the game.** The table below says what is where.
- **The stack and the objects share a segment.** The stack grows down from `0c00h` in Seg3, and the
  player's Entity starts there. So `SS` always points to the objects, and the code reaches their
  fields through `BP` without a segment prefix.
- **Two-byte offsets link the objects and models.** The segment follows from the kind of thing that
  a link leads to.

## Contents by phase

The panels, the fonts and the sprites are loaded during the first round of the title and stay for
the rest of the run.

| Phase | Contents | Place | Original |
|---|---|---|---|
| always | the stack | `Seg3`, below `0c00h` | `main.inc` `0019..001d` |
| always | the working space of the renderer | `Seg2:0000..0a1f` | `render3d.inc` |
| always | the panels | `Seg4:0000` | `main.inc` `0105..0110` |
| always | the fonts and pictures of the panel and menus | `Seg5:0000..2ed5` | `main.inc` `0113..0122` |
| always | the sprites | `Seg6:0000..923a` | `main.inc` `0125..0137` |
| always | the sound driver | `Seg8` | `main.inc` `007e..00a1` |
| title | the credits | `Seg3:1006` | `main.inc` `0141..0147` |
| menus | the background | `Seg2:0a20` | `frontend.inc` `d67d..d687` |
| menus | the pictures of the two aircraft | `Seg4:c380` | `frontend.inc` `d68a..d697` |
| menus and flight | the theatre's map | `Seg7:0000..8c7f` | `frontend.inc` `dc89..dcb4` |
| flight | the pictures of the MFDs | `Seg4:c380` | `fly.inc` `ecd3..ecdd` |
| flight | the models | `Seg2`, from `0a20` | `fly.inc` `ecf4..ed8e`, `scene.inc` `4490..44f7` |
| flight | the player's Entity and others with a fixed place | `Seg3:0c00..1005` | `combat.inc` `38ae` |
| flight | the queue of area damage, one of these | `Seg3:0f8e..1005` | `combat.inc` `38f4..38fb`, `3fcc..4052` |
| flight | all other objects | `Seg3`, from `1006` | `objects.inc` `314e..338a` |
| loading a flight | the list of what stands where in the theatre | `Seg3:ea20` | `fly.inc` `ece7..ecee`; not needed once the fight starts |

## Buffer for packed data

`Main` leaves the end of the regions in `AX`. `InitHardware` stores that segment as the read
buffer's, adds `1000h` paragraphs, and records the result as the start of the cache (`d552..d56b`).
The program ends if there is no memory above that.

When a resource is not in the cache, `SetupResourceBuffers` sets `DS` to the read buffer and `SI` to
the negative of the packed length, so that DOS fills the top of the 64 KiB window (`d25d..d27f`,
`d311..d327`). If caching is on, the bytes are then copied to the cache (`d285..d2c0`).

## In this port

The port has the same seven data segments with the same sizes, so that an offset means the same in
both programs, and a region for the read buffer. It keeps its variables and its stack in a data
segment of its own. [`memory-model.md`](../port/memory-model.md) describes how the linker places the
regions, what the port keeps in other places, and the limits.
