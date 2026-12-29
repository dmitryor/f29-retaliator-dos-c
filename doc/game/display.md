# Display

This document describes the display layer: 320x200 pixels in 16 colours, four bit planes, and three
pages used in turn. The original is `display.inc`, with the shapes of `plot.inc` and the setup bytes
of `data_cseg.inc`.

[`mfd-window-blit.md`](mfd-window-blit.md) describes the copy of the map, which can start at any
pixel. `src/v_video.h` describes the layouts of the art, and `src/v_palette.h` the palettes.

## Constraints

- **The adapter is a state machine that callers share.** Drawing starts and ends in one agreed
  state: write mode 0, all planes writable, Bit Mask `ffh`, no rotation. The window blit is the one
  exception, on purpose.
- **Some reads are required although their value is discarded.** Reading a byte of video memory
  loads the adapter's latches, which supply the pixels that the Bit Mask protects.
- **The rectangular copies and the plot programs do not clip.** They trust their caller, and off the
  screen they write elsewhere. `BlitSpriteCentered`, pixels, circles, polygons and a model's lines
  do clip.
- **There is no copy of the screen in memory.** What is drawn goes to video memory at once.

## Modes

`SetupVideoAndBuildScanlineTable` (`6388..64e8`) takes the adapter that was detected at the start: 4
for a Tandy, 5 for an EGA or 6 for a VGA. These are the game's own numbers and not BIOS modes. With
less than a Tandy the program does not start.

On an EGA or VGA it enters BIOS mode `0dh`. On a Tandy it enters mode 9, writes jumps to a second
set of drawing routines into the first, and leaves two pages instead of three. This document
describes the EGA and VGA only.

The registers are set from `VgaSequencerProgram` (`fbf0`), `VgaControllerProgram` (`fbf6`) and
`VgaPaletteAndAttributes` (`fc00`):

| Ports | What |
|---|---|
| `3c4h`, `3c5h` | Sequencer |
| `3ceh`, `3cfh` | Graphics Controller |
| `3d4h`, `3d5h` | CRTC |
| `3c0h`, `3dah` | Attribute Controller, status |
| `3c7h..3c9h` | VGA palette |

## Rows and pages

`RowOffsetTable` has the first pixel of each of the 200 rows, 320 (`0140h`) apart. The byte that
holds a pixel is `(table[y] + x) >> 3`, 40 bytes to a row. Code that wants to draw somewhere else
can point rows of the table there for a while, as the MFDs' horizon does.

Each page has a record of 11 bytes, from `fc29`:

| Page | Mask | Segment | CRTC start, high byte |
|---:|---:|---:|---:|
| 0 | 1 | `a000` | `00` |
| 1 | 2 | `a200` | `20` |
| 2 | 4 | `a400` | `40` |

The rest of the record remembers what the cockpit last drew on that page
([`cockpit-rendering.md`](cockpit-rendering.md)).

Everything draws on one page at a time. `FlipPageAndUpdatePalette` (`631b`) shows it, moves drawing
on to the next of the three, and sends a palette that is waiting. So two flips show pages 0 and 1
and leave page 2 for drawing. The flip waits for the vertical retrace when the frame was short or a
palette is waiting, since the palette is sent only then. `ClearAllVideoPages` clears and shows all
three, which restores the order of the pages.

## Copies

Widths are in groups of 8 pixels.

| Function | Original | Source data |
|---|---|---|
| `Blit`, `BlitFullScreen` | `65a0`, `6597` | 4 bytes a group, one a plane, in the order 0 1 2 3, then 3 2 1 0 in every second group |
| `BlitPerPlane` | `6627` | 4 bytes a group, always 0 1 2 3 |
| `BlitInlineSpritePlanar`, `BlitSpriteEvenWidth` | `6680`, `6703` | 5 bytes a group: a mask, then the planes |
| `BlitStencil` | `67d1` | 2 mask bytes a group; where both are set is a third mask, so three colours |
| `BlitSpriteCentered` | `5d04..60c8` | the same 5 bytes, at any pixel and clipped to the viewport; the explosions need it |

The alternating plane order undoes what `DecodePlanesForBlit` did as the art was unpacked
([`resources.md`](resources.md)).

## Palettes

A palette (`PalettePreset` in `src/v_palette.h`) is 48 bytes of VGA colours followed by 16 EGA
attribute bytes. `SelectPalette` (`6a47`) picks one of a table, and the next flip sends it
(`UploadPalettePreset`, `62ac`, into `LoadAttributeController`, `626d..62d7`).

Strain in a hard turn tints the picture towards black or red: `DisplayUpdatePaletteEffect`
(`flight.inc` `575d..5851`).

## In this port

`src/v_video.c` holds the pages, the palette, the copies, the sprites and the lines, circles and
polygons. `src/i_video.c` alone touches the adapter: it owns the ports above, and the `A000:`,
`A200:` and `A400:` windows of video memory.

- **Adapters.** The platform probe finds `kVideoModeTandy`, `kVideoModeEga` or `kVideoModeVga`.
  Anything below an EGA is refused. A flight needs a VGA; an EGA is enough for the title (D018 in
  [`design.md`](../port/design.md)).
- **Mode.** It is entered through `PlatformSetVideoMode`, so that the startup mode comes back on
  every way out.
- **Records.** A page's record is a `DrawPageState`, and the page in use is `active_draw_page`.
  Compile-time checks hold the sizes and offsets of the palettes' records in `src/v_palette.h`.
- **The agreed state of the adapter** is tested by `VgaCheckIdle` in `tests/vga_adapter.c`.
  [`render-testing.md`](../port/render-testing.md) describes how drawing is tested without an
  adapter.

### Assembly and C forms

`src/i_video.c` has two forms of its innermost loops. The normal build (`DISPLAY_PRIMITIVES=asm`)
carries the original's instructions as Open Watcom inline code. `wmake DISPLAY_PRIMITIVES=c` builds
the same routines in C, for finding a fault in the inline code or moving to another compiler. The
two must behave alike.

The assembly form exists for the reads whose value is discarded, at `display.inc` `66db` and
`plot.inc` `0cfd`: the next instruction overwrites the value that was read. At `-otexan` the
compiler drops such a read even through a volatile pointer, and every protected pixel then comes
from stale latches. The C form stores the value into a volatile object, which costs a store that the
original does not make.

### Tests and evidence

- `VIDTEST.EXE` (`tests/video_test.c`) checks the rows and page records, the plane orders and the
  masks on a model of the adapter. `src/v_video.c` is the real code in it.
- `wmake smoke` runs `VIDSMOKE.EXE` in DOSBox-X with a VGA. It writes the bytes
  `10 20 30 40 11 21 31 41` as two groups and reads back `10/41`, `20/31`, `30/21` and `40/11` from
  planes 0 to 3. `wmake video-smoke-ega` does the same with `machine=ega`.
- `wmake video-run` and `wmake video-run-ega` show the same test card, with a partial and a masked
  rectangle, until a key is pressed. Both should look alike.

The control flow and the setup bytes were checked against the reconstructed assembly and the
original image. No picture of this layer alone has been compared with the original program running,
and the inspection of the test card is a manual check.
