# MFD map window blitter

This document describes the routine that copies the part of the theatre map shown on the right MFD.
The map can start at any pixel, and it is not aligned by shifting bytes in the CPU: the video
adapter does the shift.

The original is `BlitImageInWindow` (`display.inc` `5ee5..6065`), called by `DrawMfdMapPlain`
(`cockpit.inc` `b8eb..b99f`). [`display.md`](display.md) describes the rest of the display.

## Constraints

An error in this technique can appear at some positions of the map only. So a change has to be
tested at every alignment, from 0 to 7 pixels, and with the map cut off on the left, on neither side
and on the right. These rules are easy to break:

1. **The adapter's rotate count has three bits, and the mask that goes with it does not.** At a
   shift of 0 the count is 0, but the mask is `0xff` and not 0. With 0 the map is drawn one group
   too far.
2. **A row reads one group more than it draws whole bytes.** The memory behind the map's last group
   must therefore be readable, although nothing of it is shown.
3. **The byte at the map's right edge is drawn only if that edge is inside the window.** To leave it
   out always, or to draw it always, is right for most positions and wrong for the others.
4. **A row can consist of one partial byte only.** The loop for whole bytes must not run then.
5. **The Bit Mask register is left as the last byte needed it.** All other drawing sets the register
   before it writes.

## Drawn content

The theatre map is a picture of 144x144 pixels at offset `2000h` of `Seg7`. A row has 18 groups of
eight pixels, and a group has four bytes, one for each bit plane, so that a row is 72 bytes long.
The display shows 64x52 pixels of it at `(224, 146)`, with the aircraft always in the middle.

The map moves one pixel for every 512 world units, so its left edge rarely falls on a byte of the
screen. Most bytes on the screen then show the end of one group and the start of the next, shifted
by the same number of pixels in all four planes.

The display's left edge is between 24 pixels to the left of the map and 103 pixels inside it:

| Left edge of the display | What is drawn | Share of the positions |
|---|---|---:|
| to the left of the map | blank columns, one partial byte, then whole bytes | 18.8% |
| 0 to 80 pixels inside the map | eight whole bytes | 63.3% |
| more than 80 pixels inside the map | whole bytes, then one partial byte where the map ends | 18.0% |

The rows and columns that the map does not reach are blanked first (`ClearMfdMapMargins`).

## Shifting in the adapter

The graphics controller of an EGA or VGA has a Data Rotate register. Every byte that the CPU writes
is rotated to the right by that count, 0 to 7, before it reaches the screen. Bits that leave the
byte on the right enter it again on the left.

A rotation alone is not a shift, since the bits that enter must come from the neighbouring group. So
the routine first combines two groups, `previous` and `current`:

```
combined = (previous & mask) | (current & ~mask)
```

The mask selects the low bits of `previous` that the rotation then moves to the top of the byte. The
same expression can be written with two exclusive-or operations and one AND:

```
combined = current ^ ((current ^ previous) & mask)
```

This form needs no complement of the mask, and with the mask in both halves of a word it combines
two planes at once.

**Example.** The display starts at a pixel whose number has the remainder 3 when divided by 8. Three
pixels of `previous` lie to the left of the display and five inside it, so the mask is `0x1f` and
the rotate count 5. With `previous` = `0xd2` and `current` = `0x63`:

| Step | Value | Binary |
|---|---|---|
| the five low bits of `previous` | `0x12` | `10010` |
| the three high bits of `current` | `0x60` | `011` |
| combined | `0x72` | `01110010` |
| rotated right by 5, as it appears on the screen | `0x93` | `10010011` |

The result has the five pixels of `previous` first and the three of `current` after them.

If the display starts to the left of the map, the first group is only rotated, and the Bit Mask
register protects the pixels in front of it.

## Registers

| Register | Value | Purpose |
|---|---|---|
| Enable Set/Reset | 0 while drawing, `0fh` afterwards | colours come from the CPU's bytes |
| Data Rotate | the shift, set once for the whole window | shifts every byte that is written |
| Bit Mask | `ffh` for whole bytes, a part of it at an edge | selects the pixels that change |
| Map Mask | 1, 2, 4 and 8 for each byte | selects the plane that is written |

A partial byte also needs the adapter's latches, which supply the pixels that the Bit Mask protects.
They are loaded by reading the byte on the screen. A whole byte replaces all its pixels, and needs
no such read.

All four planes of a byte are written before the next byte.

## In this port

The code is `DisplayHwPositionAdjustedSpriteWindow` in `src/v_pablit.h`. `DrawMfdMapWindow` in
`src/cockpit.c` works out what to copy, and `PaFullColumnsAsm` in `src/i_video.c` is the inner loop
in assembly.

The original has two copies of the loop, one for each way in which the left edge can fall, and
patches counts, masks and a jump into its own instructions before it runs them. The port has one
loop and takes these values from a record, `PositionAdjustedBlit` in `src/i_video.h`. For each row
it draws

1. the partial byte at the map's left edge, if `first_column_mask` is not 0;
2. the whole bytes, if there are any;
3. the partial byte at the map's right edge, if `trailing_mask` is not 0.

**One source, two uses.** `src/v_pablit.h` is included by `src/i_video.c` for the real adapter and
by `tests/fake_display_hardware.c` for a model of one. A few macros, listed at its head, stand for
the writes to ports and video memory. The program and the tests therefore run the same C code.

**The inner loop in assembly.** The whole bytes are drawn by `PaFullColumnsAsm`. It needs a pointer
to the map, a pointer to the screen, the last two words, the mask, and a count at the same time. The
original has them all in registers. The compiler keeps `DS` on the data segment and has only `ES`
left for two far pointers, so it reloads `ES` and saves values on the stack for every byte. The same
loop in C is `PaFullColumnsC`. The tests and `wmake DISPLAY_PRIMITIVES=c` use that one, and the two
have to be changed together. While the assembly loop runs, `DS` points to the map, and it reads its
one variable through `SS`, which is the data segment.

**Order of the planes.** To complete a row in one plane first would need fewer writes to the Map
Mask register, but only one plane could then be combined at a time, and the routine became slower.

**The partial bytes in C.** `PaGatedColumn` reads the four planes before the first write and has no
loop. The compiler can then keep the pointer to the screen in its registers.

### Tests

`tests/cockpit_test.c` compares the display with pictures at several positions, on the model of the
adapter ([`render-testing.md`](../port/render-testing.md)). That covers everything except the loop
in assembly. The loop was checked on an emulated VGA at 40 positions, with every alignment in each
of the cases above, in all four planes and in the column behind the window.
