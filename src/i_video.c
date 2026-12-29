// i_video.c: The display adapter: everything that writes to its ports and to
// video memory. i_video.h explains the adapter, and what state each function
// expects it in.
//
// Two parts are in files of their own, v_span.h for spans and v_pablit.h for
// the moving map, because the tests run those on their model of the adapter
// too (D017).

#include "i_video.h"

#include <conio.h>
#include <i86.h>
#include <string.h>

#include "v_palette.h"

// The adapter's ports. The sequencer, the graphics controller and the CRT
// controller have many registers behind two ports: the first takes the number
// of a register, and the next one its value.
#define ATTRIBUTE_PORT 0x03c0  // takes number and value in turn
#define SEQUENCER_PORT 0x03c4
#define DAC_WRITE_INDEX_PORT 0x03c8  // VGA palette: the first colour to set
#define DAC_DATA_PORT 0x03c9         // VGA palette: red, green, blue in turn
#define GRAPHICS_PORT 0x03ce
#define CRTC_PORT 0x03d4
// Bit 3 is set during vertical retrace. After a read, ATTRIBUTE_PORT takes a
// number next.
#define STATUS_PORT 0x03da

// 1, the default, uses inline assembly for the innermost loops. Building with
// DISPLAY_PRIMITIVES=c sets it to 0, for the same in C.
#ifndef RETAL_DISPLAY_ASM
#define RETAL_DISPLAY_ASM 1
#endif

#if RETAL_DISPLAY_ASM

// Draws one group of a sprite, as DisplayHwSpriteColumn below does in C. It is
// assembly because the read that fills the latches has no use for the byte,
// and the compiler drops such a read. (BlitInlineSpritePlanar, display.inc
// 66d5.)
extern void SpriteColumnPlanar(uint16_t segment, uint16_t offset, uint8_t mask,
                               const uint8_t *planes);
#pragma aux SpriteColumnPlanar =   \
    "mov  es, ax"                  \
    "mov  dx, 03cfh"               \
    "mov  al, bl"                  \
    "out  dx, al"                  \
    "mov  dl, 0c5h"                \
    "mov  ah, 1"                   \
    "mov  al, es:[di]"             \
    "mov  al, ah"                  \
    "out  dx, al"                  \
    "movsb"                        \
    "dec  di"                      \
    "inc  ax"                      \
    "out  dx, al"                  \
    "movsb"                        \
    "dec  di"                      \
    "shl  al, 1"                   \
    "out  dx, al"                  \
    "movsb"                        \
    "dec  di"                      \
    "shl  al, 1"                   \
    "out  dx, al"                  \
    "movsb"                        \
    parm [ax] [di] [bl] [si]       \
    modify [ax bx dx si di es];

// Reads one byte of video memory only to fill the latches.
extern void LoadEgaLatchesAt(uint16_t segment, uint16_t offset);
#pragma aux LoadEgaLatchesAt =  \
    "mov  es, ax"               \
    "mov  al, es:[bx]"          \
    parm [ax] [bx]              \
    modify [ax es];

#endif

// The C code puts what it reads to fill the latches here. If it did not use the
// byte, the compiler would drop the read, volatile or not, and the pixels
// outside the bit mask would come out wrong.
static volatile uint8_t g_latch_seed;

static __inline volatile uint8_t __far *VideoByte(uint16_t segment,
                                                  uint16_t offset) {
  return (volatile uint8_t __far *)MK_FP(segment, offset);
}

// Sets register `index` behind `port`, and leaves it selected. The one word
// goes to both ports, the number to the first and the value to the next.
static __inline void WriteIndexed(uint16_t port, uint8_t index, uint8_t value) {
  (void)outpw(port, (uint16_t)index | ((uint16_t)value << 8));
}

void DisplayHwConfigureEgaVga(const uint8_t *attributes) {
  static const uint8_t sequencer_values[5] = {
      0x03,   // running
      0x0b,   // 8 pixels to a byte, each shown twice as wide
      0x0f,   // Map Mask: all planes
      0x00,   // no character set
      0x06};  // four planes at the same addresses
  // The fill state (i_video.h).
  static const uint8_t controller_values[9] = {
      0x00,   // fill colour 0
      0x0f,   // Set/Reset on for all planes
      0x05,   // the colour to compare with, not used
      0x00,   // Data Rotate 0
      0x00,   // the plane to read in read mode 0
      0x08,   // write mode 0, read mode 1
      0x05,   // graphics, with video memory at segment 0xa000
      0x00,   // Colour Don't Care 0
      0xff};  // Bit Mask: all pixels
  uint16_t index;

  DisplayHwWaitForVBlank();
  for (index = 0; index < 20; ++index) {
    outp(ATTRIBUTE_PORT, index);
    outp(ATTRIBUTE_PORT, attributes[index]);
  }
  // The picture is off while the palette registers are set. This number turns
  // it on again.
  outp(ATTRIBUTE_PORT, 0x20);
  inp(STATUS_PORT);

  // Hold the sequencer in reset while its registers change.
  outp(SEQUENCER_PORT, 0x00);
  outp(SEQUENCER_PORT + 1, 0x01);
  for (index = 4;; --index) {
    WriteIndexed(SEQUENCER_PORT, index, sequencer_values[index]);
    if (index == 0) {
      break;
    }
  }
  for (index = 8;; --index) {
    WriteIndexed(GRAPHICS_PORT, index, controller_values[index]);
    if (index == 0) {
      break;
    }
  }
}

void DisplayHwSelectWritePlane(uint16_t plane) {
  WriteIndexed(SEQUENCER_PORT, 2, 1 << plane);
}

void DisplayHwSelectReadPlane(uint16_t plane) {
  WriteIndexed(GRAPHICS_PORT, 5, 0x00);
  WriteIndexed(GRAPHICS_PORT, 4, plane);
}

void DisplayHwWriteByte(uint16_t segment, uint16_t offset, uint16_t value) {
  *VideoByte(segment, offset) = value;
}

void DisplayHwWritePlaneRows(uint16_t segment, uint16_t offset,
                             const uint8_t *rows, uint16_t stride,
                             uint16_t count) {
  uint8_t __far *target = (uint8_t __far *)VideoByte(segment, offset);

  WriteIndexed(SEQUENCER_PORT, 2, 0x01);
  _fmemcpy(target, rows, count);
  WriteIndexed(SEQUENCER_PORT, 2, 0x02);
  _fmemcpy(target, rows + stride, count);
  WriteIndexed(SEQUENCER_PORT, 2, 0x04);
  _fmemcpy(target, rows + 2 * stride, count);
  WriteIndexed(SEQUENCER_PORT, 2, 0x08);
  _fmemcpy(target, rows + 3 * stride, count);
}

uint8_t DisplayHwReadByte(uint16_t segment, uint16_t offset) {
  return *VideoByte(segment, offset);
}

void DisplayHwBeginUnmasked(void) {
  WriteIndexed(GRAPHICS_PORT, 5, 0x08);  // write mode 0
  WriteIndexed(GRAPHICS_PORT, 1, 0x00);  // Set/Reset off
  WriteIndexed(GRAPHICS_PORT, 8, 0xff);  // Bit Mask: all pixels
}

void DisplayHwEndUnmasked(void) {
  WriteIndexed(SEQUENCER_PORT, 2, 0x0f);  // Map Mask: all planes
  WriteIndexed(GRAPHICS_PORT, 1, 0x0f);   // Set/Reset on
}

void DisplayHwBeginMasked(void) {
  WriteIndexed(GRAPHICS_PORT, 5, 0x0a);  // write mode 2, read mode 1
  outp(GRAPHICS_PORT, 8);
}

// (DrawLine, plot.inc 0a51.)
uint16_t DisplayHwIncrementColumn(uint16_t segment, uint16_t offset,
                                  uint16_t mask, uint16_t count,
                                  uint16_t step) {
  volatile uint8_t __far *pixel;

  if (count == 0) {
    return offset;
  }
  outp(GRAPHICS_PORT + 1, mask);
  // Adding 1 to a byte is one instruction that reads it, which fills the
  // latches, and writes it back, which draws. In the fill state the value
  // written does not matter.
  pixel = VideoByte(segment, offset);
  do {
    ++*pixel;
    pixel += step;
  } while (--count != 0);
  return FP_OFF(pixel);
}

// Draws the pixels of `mask` in one byte in `color`. The AND reads the byte,
// which fills the latches. What it reads is always 0xff (read mode 1), so it
// writes `color` as it is.
static __inline void MaskedStep(volatile uint8_t __far *destination,
                                uint16_t mask, uint16_t color) {
  outp(GRAPHICS_PORT + 1, mask);
  *destination &= color;
}

void DisplayHwMaskedRow(uint16_t segment, uint16_t offset,
                        const uint8_t __far *masks, uint16_t groups,
                        uint16_t color0, uint16_t color1, uint16_t color2) {
  volatile uint8_t __far *destination = VideoByte(segment, offset);
  // Bytes, so that they need no conversion in the loop.
  uint8_t value0 = (uint8_t)color0;
  uint8_t value1 = (uint8_t)color1;
  uint8_t value2 = (uint8_t)color2;

  for (; groups != 0; --groups) {
    uint8_t mask0 = masks[0];
    uint8_t mask1 = masks[1];

    outp(GRAPHICS_PORT + 1, mask0);
    *destination &= value0;
    outp(GRAPHICS_PORT + 1, mask1);
    *destination &= value1;
    outp(GRAPHICS_PORT + 1, mask0 & mask1);
    *destination &= value2;
    ++destination;
    masks += 2;
  }
}

// (BlitGlyph, texteng.inc 592a.)
void DisplayHwGlyphRows(uint16_t segment, uint16_t offset, const uint8_t *rows,
                        uint16_t nibble) {
  volatile uint8_t __far *destination = VideoByte(segment, offset);
  uint8_t keep = (uint8_t)nibble;
  uint8_t mask;

  mask = (uint8_t)(rows[0] & keep);
  outp(GRAPHICS_PORT + 1, mask);
  destination[0] &= mask;
  mask = (uint8_t)(rows[1] & keep);
  outp(GRAPHICS_PORT + 1, mask);
  destination[40] &= mask;
  mask = (uint8_t)(rows[2] & keep);
  outp(GRAPHICS_PORT + 1, mask);
  destination[80] &= mask;
  mask = (uint8_t)(rows[3] & keep);
  outp(GRAPHICS_PORT + 1, mask);
  destination[120] &= mask;
  mask = (uint8_t)(rows[4] & keep);
  outp(GRAPHICS_PORT + 1, mask);
  destination[160] &= mask;
}

void DisplayHwColorWrite(uint16_t segment, uint16_t offset, uint8_t mask,
                         uint8_t color) {
  MaskedStep(VideoByte(segment, offset), mask, color);
}

void DisplayHwBeginSpriteColumns(void) {
  outp(GRAPHICS_PORT, 8);
  outp(SEQUENCER_PORT, 2);
}

void DisplayHwSpriteColumn(uint16_t segment, uint16_t offset, uint8_t mask,
                           const uint8_t *planes) {
#if RETAL_DISPLAY_ASM
  SpriteColumnPlanar(segment, offset, mask, planes);
#else
  volatile uint8_t __far *target = VideoByte(segment, offset);
  uint8_t plane;

  outp(GRAPHICS_PORT + 1, mask);
  g_latch_seed = *target;
  for (plane = 0; plane < 4; ++plane) {
    outp(SEQUENCER_PORT + 1, (uint8_t)(1u << plane));
    *target = planes[plane];
  }
#endif
}

// This shifts each byte itself, where the window blit below has the adapter do
// it. Even in assembly that took 1.55 times as long as the original.
void DisplayHwPositionAdjustedSpriteSpan(uint16_t segment, uint16_t offset,
                                         const uint8_t __far *source,
                                         uint8_t groups, uint16_t shift) {
  uint8_t planes[4];

  if (shift == 0) {
    while (groups != 0) {
      planes[0] = source[0];
      planes[1] = source[1];
      planes[2] = source[2];
      planes[3] = source[3];
#if RETAL_DISPLAY_ASM
      SpriteColumnPlanar(segment, offset, 0xff, planes);
#else
      DisplayHwSpriteColumn(segment, offset, 0xff, planes);
#endif
      source += 4;
      ++offset;
      --groups;
    }
    return;
  }
  while (groups != 0) {
    uint16_t next_shift = (uint8_t)(8 - shift);

    planes[0] = ((uint16_t)source[0] << shift) | (source[4] >> next_shift);
    planes[1] = ((uint16_t)source[1] << shift) | (source[5] >> next_shift);
    planes[2] = ((uint16_t)source[2] << shift) | (source[6] >> next_shift);
    planes[3] = ((uint16_t)source[3] << shift) | (source[7] >> next_shift);
#if RETAL_DISPLAY_ASM
    SpriteColumnPlanar(segment, offset, 0xff, planes);
#else
    DisplayHwSpriteColumn(segment, offset, 0xff, planes);
#endif
    source += 4;
    ++offset;
    --groups;
  }
}

// What v_pablit.h needs to draw on the real adapter.
typedef volatile uint8_t __far *PaCursor;

#define PA_ENTER(segment) ((void)0)
#define PA_CURSOR_AT(segment, offset) VideoByte((segment), (offset))
#define PA_STORE(cursor, value) (*(cursor) = (uint8_t)(value))
#define PA_LATCH(cursor) (g_latch_seed = *(cursor))
#define PA_OUT(port, value) ((void)outp((port), (value)))

#if RETAL_DISPLAY_ASM
// The mask for PaFullColumnsAsm, which has no register free for it. Since there
// is only one, nothing that draws may run from an interrupt handler.
static uint16_t PaRowMask;

// PaFullColumnsC of v_pablit.h in assembly. That one explains it. Change both
// together, since the tests' model of the adapter runs the C. (display.inc
// 5f8a.)
extern void PaFullColumnsAsm(uint16_t segment, uint16_t offset,
                             uint16_t source_seg, uint16_t source_off,
                             uint16_t columns);
#pragma aux PaFullColumnsAsm = \
    "push ds"                  \
    "push bp"                  \
    "mov  es, ax"              \
    "mov  ds, dx"              \
    "lodsw"                    \
    "mov  bx, ax"              \
    "lodsw"                    \
    "mov  bp, ax"              \
    "mov  dx, 03c5h"           \
    "PaFullCol:"               \
    "mov  al, 1"               \
    "out  dx, al"              \
    "lodsw"                    \
    "xchg ax, bx"              \
    "xor  ax, bx"              \
    "and  ax, word ptr ss:PaRowMask" \
    "xor  ax, bx"              \
    "mov  byte ptr es:[di], al" \
    "mov  al, 2"               \
    "out  dx, al"              \
    "mov  byte ptr es:[di], ah" \
    "shl  al, 1"               \
    "out  dx, al"              \
    "lodsw"                    \
    "xchg ax, bp"              \
    "xor  ax, bp"              \
    "and  ax, word ptr ss:PaRowMask" \
    "xor  ax, bp"              \
    "stosb"                    \
    "dec  di"                  \
    "mov  al, 8"               \
    "out  dx, al"              \
    "mov  al, ah"              \
    "stosb"                    \
    "loop PaFullCol"           \
    "pop  bp"                  \
    "pop  ds"                  \
    parm [ax] [di] [dx] [si] [cx] \
    modify [ax bx cx dx si di es];

// The count is made a word because LOOP counts all of CX.
#define PA_FULL_COLUMNS(column, source, columns, mask16)            \
  (PaRowMask = (mask16),                                            \
   PaFullColumnsAsm(FP_SEG(column), FP_OFF(column), FP_SEG(source), \
                    FP_OFF(source), (uint16_t)(columns)))
#endif

#include "v_pablit.h"

// The AND of the first plane also fills the latches for the other three.
// (BlitSpriteEvenWidth, display.inc 673f.)
void DisplayHwEvenSpriteRow(uint16_t segment, uint16_t offset,
                            const uint8_t *cells, uint16_t groups) {
  volatile uint8_t __far *target = VideoByte(segment, offset);

  while (groups != 0) {
    outp(GRAPHICS_PORT + 1, cells[0]);
    if ((groups & 1) == 0) {
      outp(SEQUENCER_PORT + 1, 1);
      *target = *target & cells[1];
      outp(SEQUENCER_PORT + 1, 2);
      *target = cells[2];
      outp(SEQUENCER_PORT + 1, 4);
      *target = cells[3];
      outp(SEQUENCER_PORT + 1, 8);
      *target = cells[4];
    } else {
      outp(SEQUENCER_PORT + 1, 8);
      *target = *target & cells[1];
      outp(SEQUENCER_PORT + 1, 4);
      *target = cells[2];
      outp(SEQUENCER_PORT + 1, 2);
      *target = cells[3];
      outp(SEQUENCER_PORT + 1, 1);
      *target = cells[4];
    }
    ++target;
    cells += 5;
    --groups;
  }
}

// asm: InitDitherScratch 64e9..6518
// The half step of v_span.h reads the ramp.
void DisplayHwInitializeColorRamp(uint16_t segment) {
  uint8_t color;

  outp(GRAPHICS_PORT, 5);
  outp(GRAPHICS_PORT + 1, 0x0a);
  outp(GRAPHICS_PORT, 8);
  outp(GRAPHICS_PORT + 1, 0xff);
  for (color = 0; color < 16; ++color) {
    *VideoByte(segment, kColorRampOffset + color) = color;
  }
}

// If the mask has all pixels, nothing needs to be read first, and the run is
// one fast fill.
void DisplayHwColorWriteRun(uint16_t segment, uint16_t offset, uint16_t count,
                            uint16_t mask, uint16_t color) {
  volatile uint8_t __far *destination = VideoByte(segment, offset);

  if (count == 0) {
    return;
  }
  outp(GRAPHICS_PORT + 1, mask);
  if (mask == 0xff) {
    _fmemset((void __far *)destination, color, count);
    return;
  }
  do {
    *destination &= color;
    ++destination;
  } while (--count != 0);
}

// What v_span.h needs to draw on the real adapter.
#define RETAL_SPAN_POINTER volatile uint8_t __far *
#define RETAL_SPAN_ADDRESS(segment, offset) VideoByte(segment, offset)
#define RETAL_SPAN_INDEX(index, value) WriteIndexed(GRAPHICS_PORT, index, value)
#define RETAL_SPAN_SELECT_MASK() outp(GRAPHICS_PORT, 8)
#define RETAL_SPAN_MASK(mask) outp(GRAPHICS_PORT + 1, mask)
#define RETAL_SPAN_AND(at, color) (*(at) &= (color))
#define RETAL_SPAN_FILL(at, color, count) \
  _fmemset((void __far *)(at), (color), (count))
#if RETAL_DISPLAY_ASM
#define RETAL_SPAN_LATCH(segment, offset) LoadEgaLatchesAt(segment, offset)
#else
#define RETAL_SPAN_LATCH(segment, offset) \
  (g_latch_seed = *VideoByte(segment, offset))
#endif
#include "v_span.h"

void DisplayHwEndMasked(void) {
  WriteIndexed(GRAPHICS_PORT, 5, 0x08);
}

void DisplayHwSetDisplayStart(uint16_t high) {
  WriteIndexed(CRTC_PORT, 0x0c, high);
}

// If a retrace is going on, this waits for it to end first.
void DisplayHwWaitForVBlank(void) {
  while ((inp(STATUS_PORT) & 0x08) != 0) {
  }
  while ((inp(STATUS_PORT) & 0x08) == 0) {
  }
}

void DisplayHwUploadPalette(uint8_t video_mode,
                            const PalettePreset __far *palette) {
  const uint8_t __far *stream;
  uint16_t index;

  if (video_mode == kVideoModeVga) {
    // The adapter takes components of 6 bits, and the preset has 8.
    stream = (const uint8_t __far *)&palette->rgb;
    outp(DAC_WRITE_INDEX_PORT, 0);
    for (index = 0; index < sizeof(PaletteRgbBlock); ++index) {
      outp(DAC_DATA_PORT, stream[index] >> 2);
    }
    return;
  }

  // With 200 rows, an EGA has its brighter colours 8..15 at 0x10..0x17.
  inp(STATUS_PORT);
  for (index = 0; index < kPaletteColorCount; ++index) {
    uint8_t value = palette->attr.regs[index];
    outp(ATTRIBUTE_PORT, index);
    if (value >= 8) {
      value += 8;
    }
    outp(ATTRIBUTE_PORT, value);
  }
  outp(ATTRIBUTE_PORT, 0x20);
}
