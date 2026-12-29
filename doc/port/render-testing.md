# Render testing

The tests of the renderer and the cockpit run without a video card. They link a model of the
adapter, `tests/vga_adapter.c`, in place of `src/i_video.c`, and compare what ends up in its four
planes with pictures written as text. This document describes the model and the pictures.

Constraints on new drawing tests:

- A picture that was copied from the port's own output proves nothing. "Adding or changing one" says
  what may be used.
- Test more than one position. A blit that is right at one bit offset can be wrong at the next.
- The inline assembly of `src/i_video.c` is not in these tests.

## Purpose

A test could replace the drawing functions of `src/i_video.c` with simple ones that set pixels. Such
a test would agree with every misreading of the original that the two versions share, and it would
not see how the adapter is programmed. Whole classes of error would pass:

- the wrong register, or the right registers in the wrong order;
- a register that is left changed, so that a function spoils the one that is called after it and not
  its own drawing;
- the use of the adapter's latches when nothing has loaded them;
- a read in the wrong read mode.

So the tests model the adapter itself, in `tests/vga_adapter.c`, and the drawing functions run
against it.

## The adapter model

`tests/vga_adapter.c` implements the EGA/VGA planar write and read paths:
the four latches, Set/Reset and Enable Set/Reset, Data Rotate and the logical
operation, the Bit Mask, the Sequencer Map Mask, write modes 0-3 and read
modes 0-1.

It is derived from QEMU's `hw/display/vga.c` (`vga_mem_writeb` /
`vga_mem_readb`), which carries an MIT licence; the notice is at the top of
`vga_adapter.c`. QEMU keeps the four planes interleaved in one 32-bit
word and operates on them together through its `mask16[]` nibble-expansion
table. This model keeps four byte planes so a plane can be addressed directly,
so each stage is written as the equivalent per-plane byte operation. The stage
order is unchanged: rotate, set/reset select, logical operation against the
latch, bit mask against the latch, then Map Mask plane enable.

Deliberately omitted, because this port never programs it: chain-4 addressing,
host odd/even mode, the doubleword and word addressing modes, memory map
mode and bank offset, and everything behind the attribute controller and DAC.
Palette indirection is not modelled: `VgaPixel` composes the four planes into
a 0-15 value directly.

`tests/vga_adapter_test.c` checks the model against documented adapter
behaviour alone. It calls no `DisplayHw*` primitive and no `src/` code, so the
model can be trusted before the rendering tests rely on it. Expected values come
from the IBM VGA register reference as restated by FreeVGA
(`vga/graphreg.htm`, `vga/vgamem.htm`) and Abrash's *Graphics Programming Black
Book* chapters 25-27.

## Fake display hardware

Every function in `tests/fake_display_hardware.c` issues the same port and
display-memory accesses as its `src/i_video.c` counterpart. Nothing there
decides planar semantics; the model derives the result from the register state
those accesses program.

Most of the two sides have to be kept in step by hand, which is the weakness of
this arrangement: the fake repeats the accesses of `i_video.c`. The window blit
of the MFD map is the exception. Its body is in `src/v_pablit.h`, and both sides
include it. Four macros (`PaCursor`, `PA_STORE`, `PA_LATCH`, `PA_OUT`) stand for
the accesses, so that the tests can intercept them while the code of the DOS
program stays the same.

## State invariants

The model reports these, rather than silently tolerating them (the names start
with `kVgaViolation` in `tests/vga_adapter.h`):

| Violation | Meaning |
|---|---|
| `UnloadedLatch` | a write used the latches (partial Bit Mask, a logical operation, or write mode 1) before any read had loaded them |
| `NoPlanesEnabled` | a write was issued with Map Mask 0, so the store was discarded |
| `DataBeforeIndex` | a data-port write happened before any index was selected on that port |

`VgaCheckIdle(label)` additionally reports a primitive that returns with Bit
Mask not 0xff, a write mode still armed, Map Mask narrower than 0x0f, Enable
Set/Reset not 0x0f, or Data Rotate non-zero. Those are the values
`DisplayHwConfigureEgaVga` establishes and that every drawing primitive is
written against. It is called explicitly rather than automatically, because a
primitive may leave state armed part-way through a sequence: the sprite
blitters set Bit Mask and Map Mask once and then loop.

`UnloadedLatch` deliberately only fires when the latches were *never* loaded,
not when they were loaded from a different offset: a primitive may load them
once from the colour ramp and then write a whole run against them.

## Golden pictures

A planar defect is a shape: a span one byte too wide, a row on the wrong
plane, an endpoint on the wrong side of a byte boundary. Probing coordinates
reports such a defect as "pixel (12,10) was 0, expected 15", which says nothing
about the shape that was drawn instead.

`tests/golden_canvas.c` states a region as art:

```c
static const char *const kTriangle[] = {
  "...........FFFFFFFFFF...................",
  "...........FFFFFFFFF....................",
  NULL
};
CHECK_CANVAS("solid triangle", 0, 10, kTriangle);
```

`'.'` is colour 0, `'0'`-`'9'` and `'a'`-`'f'` are colour values, and `'?'`
matches any colour. A mismatch prints expected, actual and difference blocks
aligned under each other, so the error's shape is visible directly.

`GoldenCanvasDump(label, x, y, width, height)` prints a region in the same
notation, ready to paste into a test.

### Adding or changing one

Do not paste a picture in as an expectation because the code produced it. Such a
picture proves only that the code does what it does. A picture may be used if

- it was taken from the original program, or worked out from its assembly; or
- it satisfies every check that it replaces, point by point, and those checks
  came from the original.

The present pictures were made in the second way. Between the points that were
checked they only pin the drawing as it is: a change becomes visible and has to
be explained, but these pixels are no evidence of what the original draws.
