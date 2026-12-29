// v_pablit.h: Draws the moving map in the right MFD, which can start at any
// pixel (DisplayHwPositionAdjustedSpriteWindow in i_video.h).
//
// A byte on the screen usually shows the end of one group of the map and the
// start of the next. For each such byte this takes some bits from the one
// group and the rest from the other, two planes at a time. The bits are then
// all there, but in the wrong place. The adapter puts that right: it turns
// every byte to the right as it is written (its Data Rotate register).
//
// All four planes of a byte are written before the next byte. Going through a
// row once for each plane needs fewer port writes, but took 2.05 times as long
// as the original when measured in DOSBox at 3000 cycles. It was not tried on
// a real machine, where port writes are slower.
//
// This is code, not an ordinary header. i_video.c includes it for the real
// adapter, and tests/fake_display_hardware.c for the tests' model of one, so
// that both run the same code (D017). The file that includes it defines these
// first, and also WriteIndexed(port, index, value), GRAPHICS_PORT and
// SEQUENCER_PORT:
//
//   PaCursor                       a pointer to a byte on the screen; ++ moves
//                                  it 8 pixels to the right
//   PA_ENTER(segment)              tells the model which page is drawn on
//   PA_CURSOR_AT(segment, offset)  a cursor at that byte
//   PA_STORE(cursor, value)        writes a byte
//   PA_LATCH(cursor)               reads a byte to fill the latches
//   PA_OUT(port, value)            writes a byte to a port
//
// It may also define PA_FULL_COLUMNS(column, source, columns, mask16), to run
// something faster than PaFullColumnsC. i_video.c does, so the game runs its
// PaFullColumnsAsm, while the tests' model runs the C. Change both together.
//
// The original has one copy of this code for a map cut off on the left
// (@@LeftClipped) and one for a map whose left edge shows (@@WholeLeftEdge).
// (BlitImageInWindow, display.inc 5f0f.)

#ifndef RETAL_V_PABLIT_H
#define RETAL_V_PABLIT_H

#include "i_video.h"
#include "v_video.h"

// Bytes in a row of the map: 144 pixels are 18 groups of four planes.
#define PA_MAP_ROW_BYTES 72

// The four bytes of a group, one for each plane, also as two words. pair[0] has
// planes 0 and 1.
typedef union PaPlanePair {
  uint16_t pair[2];
  uint8_t plane[4];
} PaPlanePair;

#ifndef PA_FULL_COLUMNS
// Draws `columns` whole bytes of a row, at least one. Each takes the bits of
// `mask16` from one group and the rest from the group after it. `source` is the
// first of the two for the first byte.
//
// All the pixels of the bytes change, so what is on the screen is not read.
static void PaFullColumnsC(PaCursor column, const uint8_t __far *source,
                           uint8_t columns, uint16_t mask16) {
  uint16_t previous_01 = *(const uint16_t __far *)source;
  uint16_t previous_23 = *(const uint16_t __far *)(source + 2);
  const uint8_t __far *group = source + DISPLAY_PLANE_COUNT;

  do {
    // This way of combining takes the bits of `mask16` from `previous` and
    // the others from `current`.
    uint16_t current_01 = *(const uint16_t __far *)group;
    uint16_t current_23 = *(const uint16_t __far *)(group + 2);
    PaPlanePair out;

    out.pair[0] = current_01 ^ ((current_01 ^ previous_01) & mask16);
    out.pair[1] = current_23 ^ ((current_23 ^ previous_23) & mask16);

    PA_OUT(SEQUENCER_PORT + 1, 1);
    PA_STORE(column, out.plane[0]);
    PA_OUT(SEQUENCER_PORT + 1, 2);
    PA_STORE(column, out.plane[1]);
    PA_OUT(SEQUENCER_PORT + 1, 4);
    PA_STORE(column, out.plane[2]);
    PA_OUT(SEQUENCER_PORT + 1, 8);
    PA_STORE(column, out.plane[3]);
    previous_01 = current_01;
    previous_23 = current_23;
    group += DISPLAY_PLANE_COUNT;
    ++column;
  } while (--columns != 0);
}

#define PA_FULL_COLUMNS PaFullColumnsC
#endif

// Draws the byte at the left or right edge of the map, where only the pixels of
// `bit_mask` change. They all come from one group.
//
// The four bytes are read before the first write, and the planes are written
// out one by one, to keep this fast. As a loop it came to about 50
// instructions, where the original has 14.
static void PaGatedColumn(PaCursor cursor, const uint8_t __far *group,
                          uint8_t bit_mask) {
  PaPlanePair bytes;

  bytes.pair[0] = *(const uint16_t __far *)group;
  bytes.pair[1] = *(const uint16_t __far *)(group + 2);

  PA_OUT(GRAPHICS_PORT + 1, bit_mask);
  PA_LATCH(cursor);
  PA_OUT(SEQUENCER_PORT + 1, 1);
  PA_STORE(cursor, bytes.plane[0]);
  PA_OUT(SEQUENCER_PORT + 1, 2);
  PA_STORE(cursor, bytes.plane[1]);
  PA_OUT(SEQUENCER_PORT + 1, 4);
  PA_STORE(cursor, bytes.plane[2]);
  PA_OUT(SEQUENCER_PORT + 1, 8);
  PA_STORE(cursor, bytes.plane[3]);
}

void DisplayHwPositionAdjustedSpriteWindow(const PositionAdjustedBlit *blit) {
  const uint8_t __far *source = blit->source;
  uint16_t segment = blit->segment;
  uint16_t offset = blit->offset;
  uint8_t columns = blit->columns;
  uint8_t rows = blit->rows;
  uint8_t mask = blit->mask;
  uint8_t first_column_mask = blit->first_column_mask;
  uint8_t trailing_mask = blit->trailing_mask;
  // The same mask for both planes in a word.
  uint16_t mask16 = mask | ((uint16_t)mask << 8);
  // If the map's left edge shows, the first byte is drawn on its own.
  uint8_t start = first_column_mask != 0 ? 1 : 0;
  uint8_t full_columns;

  if (columns == 0 || rows == 0) {
    return;
  }
  full_columns = columns - start;

  PA_ENTER(segment);
  // Set the turn, and select the bit mask and the plane mask for the writes
  // below.
  WriteIndexed(GRAPHICS_PORT, 3, blit->rotate);
  PA_OUT(GRAPHICS_PORT, 8);
  PA_OUT(SEQUENCER_PORT, 2);

  do {
    if (start != 0) {
      // The map's left edge.
      PaGatedColumn(PA_CURSOR_AT(segment, offset), source, first_column_mask);
    }
    PA_OUT(GRAPHICS_PORT + 1, 0xff);
    if (full_columns != 0) {
      PA_FULL_COLUMNS(PA_CURSOR_AT(segment, (uint16_t)(offset + start)), source,
                      full_columns, mask16);
    }
    if (trailing_mask != 0) {
      // The map's right edge.
      PaGatedColumn(PA_CURSOR_AT(segment, (uint16_t)(offset + columns)),
                    source + (uint16_t)columns * DISPLAY_PLANE_COUNT,
                    trailing_mask);
    }
    source += PA_MAP_ROW_BYTES;
    offset += DISPLAY_ROW_BYTES;
  } while (--rows != 0);

  // Turn bytes no longer. The bit mask stays as the last byte needed it, as in
  // the original. All other drawing sets it before it writes.
  WriteIndexed(GRAPHICS_PORT, 3, 0);
}

#endif  // RETAL_V_PABLIT_H
