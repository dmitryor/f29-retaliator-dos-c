// video_smoke.c: The drawing routines on a display adapter (i_video.c): the
// bytes in its four planes are read back after spans, lines, points, letters
// and pictures were drawn.
//
// The other tests draw into a model of the adapter, and this one checks the
// production code on the emulator's. `wmake smoke` runs it on VGA, and `wmake
// video-smoke-ega` on EGA. Expected bytes come from the original's instructions
// and never from pictures the port drew.

#include <conio.h>
#include <stdio.h>
#include <string.h>

#include "i_dos.h"
#include "i_video.h"
#include "v_video.h"
#include "r_local.h"

// Reads a register and leaves the selected index as it was, so that looking at
// a mistake cannot repair it.
static uint8_t ReadIndexed(uint16_t port, uint8_t index) {
  uint8_t selected = inp(port);
  uint8_t value;

  outp(port, index);
  value = inp(port + 1);
  outp(port, selected);
  return value;
}

// The registers of an EGA can be written but not read. There the test cannot
// see what a routine left in them, and only checks what was drawn.
static int RegistersCanBeRead(void) {
  return g_platform.VideoDetectResult != kVideoModeEga;
}

// The index that should now be selected in the graphics controller, for
// CheckBytes to put back on an EGA.
static uint8_t expected_index;

// The state that every drawing routine must find and leave: `selected` is the
// index left in the graphics controller.
static int CheckAmbient(uint8_t selected) {
  expected_index = selected;
  if (!RegistersCanBeRead()) {
    return 1;
  }
  return inp(0x3ce) == selected && ReadIndexed(0x3ce, 5) == 0x08 &&
         ReadIndexed(0x3ce, 1) == 0x0f && ReadIndexed(0x3ce, 7) == 0 &&
         ReadIndexed(0x3ce, 3) == 0 && ReadIndexed(0x3c4, 2) == 0x0f;
}

// Compares bytes in all four planes. It puts the registers it needs back, so
// that the next drawing routine cannot profit from them.
static int CheckBytes(uint16_t offset, const uint8_t *expected,
                      uint16_t count) {
  uint8_t selected = expected_index;
  uint8_t mode = 0x08;
  uint8_t read_plane = 0;
  uint16_t plane;
  uint16_t byte;
  int equal = 1;

  if (RegistersCanBeRead()) {
    selected = inp(0x3ce);
    mode = ReadIndexed(0x3ce, 5);
    read_plane = ReadIndexed(0x3ce, 4);
  }

  for (plane = 0; plane < DISPLAY_PLANE_COUNT; ++plane) {
    DisplayHwSelectReadPlane(plane);
    for (byte = 0; byte < count; ++byte) {
      if (DisplayHwReadByte(0xa000, offset + byte) !=
          expected[plane * count + byte]) {
        equal = 0;
      }
    }
  }
  outpw(0x3ce, ((uint16_t)read_plane << 8) | 4);
  outpw(0x3ce, ((uint16_t)mode << 8) | 5);
  outp(0x3ce, selected);
  return equal;
}

// The same for a pattern of pixels in one colour.
static int CheckColorBytes(uint16_t offset, const uint8_t *mask, uint16_t count,
                           uint8_t color) {
  uint8_t expected[4 * 41];
  uint16_t plane;
  uint16_t byte;

  for (plane = 0; plane < DISPLAY_PLANE_COUNT; ++plane) {
    for (byte = 0; byte < count; ++byte) {
      expected[plane * count + byte] =
          (color & (1u << plane)) != 0 ? mask[byte] : 0;
    }
  }
  return CheckBytes(offset, expected, count);
}

#define CHECK_PROTOCOL(condition)                                             \
  do {                                                                        \
    if (!(condition)) {                                                       \
      printf("video fill protocol failure at line %u\n", (unsigned)__LINE__); \
      return 0;                                                               \
    }                                                                         \
  } while (0)

// All the routines that fill, one after another, as the game mixes them. Each
// must work with what the one before left in the registers.
//
// Assembly-derived conformance: rows are given from the bottom up, their right
// end is not drawn, and X = 0 is the top bit. An empty row still counts for the
// chessboard pattern (plot.inc 0cbc..0d25).
static int CheckFillProtocol(void) {
  static const int16_t endpoints[] = {1, 4, 0, 8, 3, 25, 8, 10, 4, 4};
  static const uint8_t half[5][4][4] = {
      {{0x70, 0, 0, 0}, {0x20, 0, 0, 0}, {0x50, 0, 0, 0}, {0, 0, 0, 0}},
      {{0xff, 0, 0, 0}, {0x55, 0, 0, 0}, {0xaa, 0, 0, 0}, {0, 0, 0, 0}},
      {{0x1f, 0xff, 0xff, 0x80}, {0x0a, 0xaa, 0xaa, 0x80},
       {0x15, 0x55, 0x55, 0}, {0, 0, 0, 0}},
      {{0, 0xc0, 0, 0}, {0, 0x40, 0, 0}, {0, 0x80, 0, 0}, {0, 0, 0, 0}},
      {{0, 0, 0, 0}, {0, 0, 0, 0}, {0, 0, 0, 0}, {0, 0, 0, 0}}};
  static const uint8_t solid[4] = {0x1f, 0xff, 0xff, 0x80};
  static const uint8_t glyph[] = {0xf0, 0xa0, 0x50, 0x10, 0xe0};
  static const uint8_t blank[] = {0, 0, 0, 0};
  static const uint8_t source[] = {0, 0, 0, 0, 0, 0, 0, 0};
  static const int16_t stipple[] = {0, 24, 0, 24};
  static const uint8_t half_stipple[] = {0x55, 0x55, 0x55, 0};
  static const uint8_t quarter_stipple[] = {0x55, 0x55, 0x55, 0};
  uint16_t row;
  uint16_t run;
  uint8_t mask[41];

  // Setting up the display leaves index 5 selected (InitDitherScratch, 6561).
  CHECK_PROTOCOL(CheckAmbient(5));
  ClearDrawPage();
  DisplayHwSetHalfStepColors(3, 5);
  DisplayHwHalfStepSpans(0xa000, endpoints, 5, 8 * DISPLAY_ROW_BYTES, 1);
  CHECK_PROTOCOL(CheckAmbient(5));
  for (row = 0; row < 5; ++row) {
    CHECK_PROTOCOL(
        CheckBytes((4 + row) * DISPLAY_ROW_BYTES, &half[row][0][0], 4));
  }
  // Setting a colour selects index 8, which the solid rows and the letters need
  // (c3bb).
  DisplayHwSetFillColor(0x0c);
  DisplayHwSolidSpans(0xa000, endpoints + 4, 1, 10 * DISPLAY_ROW_BYTES, 1);
  DisplayHwGlyphRows(0xa000, 12 * DISPLAY_ROW_BYTES, glyph, 0xf0);
  CHECK_PROTOCOL(CheckAmbient(8));
  CHECK_PROTOCOL(CheckColorBytes(10 * DISPLAY_ROW_BYTES, solid, 4, 0x0c));
  for (row = 0; row < 5; ++row) {
    CHECK_PROTOCOL(
        CheckColorBytes((12 + row) * DISPLAY_ROW_BYTES, glyph + row, 1, 0x0c));
  }

  // The two patterns: every other pixel, changing places from row to row, and
  // the same but only on every other row (0dd8, 0e1e).
  DisplayHwSetFillColor(0x0f);
  DisplayHwStippleHalfSpans(0xa000, stipple, 2, 21 * DISPLAY_ROW_BYTES, 0);
  CHECK_PROTOCOL(
      CheckColorBytes(21 * DISPLAY_ROW_BYTES, half_stipple, 4, 0x0f));
  mask[0] = mask[1] = mask[2] = 0xaa;
  mask[3] = 0;
  CHECK_PROTOCOL(CheckColorBytes(20 * DISPLAY_ROW_BYTES, mask, 4, 0x0f));
  DisplayHwStippleQuarterSpans(0xa000, stipple, 2, 25 * DISPLAY_ROW_BYTES, 0);
  CHECK_PROTOCOL(
      CheckColorBytes(25 * DISPLAY_ROW_BYTES, quarter_stipple, 4, 0x0f));
  CHECK_PROTOCOL(CheckColorBytes(24 * DISPLAY_ROW_BYTES, blank, 4, 0x0f));

  // Level lines around 256 pixels, where a counter of one byte would overflow
  // (DrawLine, 09cc..0a0c).
  for (run = 255; run <= 257; ++run) {
    uint16_t byte;
    uint16_t y = 30 + run - 255;

    memset(mask, 0, sizeof(mask));
    for (byte = 0; byte < (run >> 3); ++byte) {
      mask[byte] = 0xff;
    }
    if ((run & 7) != 0) {
      mask[run >> 3] = (uint8_t)(0xff << (8 - (run & 7)));
    }
    DisplayHwLineRun(0xa000, y * DISPLAY_ROW_BYTES, 0, run);
    CHECK_PROTOCOL(CheckColorBytes(y * DISPLAY_ROW_BYTES, mask, 41, 0x0f));
  }
  memset(mask, 0xff, 40);
  mask[40] = 0;
  DisplayHwLineRun(0xa000, 34 * DISPLAY_ROW_BYTES, 0, 320);
  CHECK_PROTOCOL(CheckColorBytes(34 * DISPLAY_ROW_BYTES, mask, 41, 0x0f));
  // Upright pieces of a steep line are drawn in the colour that was set (0a51).
  (void)DisplayHwIncrementColumn(0xa000, 36 * DISPLAY_ROW_BYTES, 0x40, 3, 40);
  mask[0] = 0x40;
  for (row = 36; row < 39; ++row) {
    CHECK_PROTOCOL(CheckColorBytes(row * DISPLAY_ROW_BYTES, mask, 1, 0x0f));
  }

  // A picture leaves other registers behind, and the next colour sets index 8
  // again (Blit 65ff, c3bb).
  Blit(source, 0, 40, 0, 2, 1);
  CHECK_PROTOCOL(CheckAmbient(1));
  DisplayHwSetFillColor(5);
  DisplayHwLineRun(0xa000, 41 * DISPLAY_ROW_BYTES, 7, 2);
  CHECK_PROTOCOL(CheckAmbient(8));
  mask[0] = 1;
  mask[1] = 0x80;
  CHECK_PROTOCOL(CheckColorBytes(41 * DISPLAY_ROW_BYTES, mask, 2, 5));

  // A point of 2x2 pixels at X = 7 takes the last two pixels of its byte, one
  // further to the left than asked. At X = 8 it takes the first two of the next
  // (DrawDoublePixel, 029f).
  PlanarBegin(319, 199);
  DrawDoublePixel(7, 44, 9);
  DrawDoublePixel(8, 46, 9);
  for (row = 44; row <= 47; ++row) {
    mask[0] = row < 46 ? 3 : 0;
    mask[1] = row < 46 ? 0 : 0xc0;
    CHECK_PROTOCOL(CheckColorBytes(row * DISPLAY_ROW_BYTES, mask, 2, 9));
  }
  CHECK_PROTOCOL(CheckAmbient(8));
  return 1;
}

// Runs the checks. The picture of two groups is the one in video_test.c: here
// it must also arrive in the right planes of a display adapter.
//
// Conformance plus hardware-boundary check. Oracle: Blit (display.inc
// 65a0..6603).
int main(int argc, char **argv) {
  static const uint8_t source[8] = {
      0x10, 0x20, 0x30, 0x40, 0x11, 0x21, 0x31, 0x41};
  static const uint8_t expected[DISPLAY_PLANE_COUNT][2] = {
      {0x10, 0x41}, {0x20, 0x31}, {0x30, 0x21}, {0x40, 0x11}};
  static const uint8_t planar_expected[DISPLAY_PLANE_COUNT][2] = {
      {0x10, 0x11}, {0x20, 0x21}, {0x30, 0x31}, {0x40, 0x41}};
  static const uint8_t masked_source[2] = {0x01, 0x00};
  uint16_t offset;
  uint8_t plane;
  int result;

  result = PlatformInitialize();
  if (result != kPlatformOk) {
    PlatformRestore();
    return result;
  }
  if (SetupVideoAndBuildScanlineTable((uint8_t)g_platform.VideoDetectResult) !=
      kDisplayOk) {
    result = 10;
    goto cleanup;
  }

  if (!CheckFillProtocol()) {
    result = 18;
    goto cleanup;
  }

  // Every page has a ramp of the colours 0 to 15 behind its last row, which the
  // mixed colours need. Conformance oracle: InitDitherScratch (display.inc
  // 6506..6516).
  for (plane = 0; plane < DISPLAY_PLANE_COUNT; ++plane) {
    uint16_t segment;

    DisplayHwSelectReadPlane(plane);
    for (segment = 0xa000; segment <= 0xa400; segment += 0x0200) {
      if (DisplayHwReadByte(segment, 0x1fb3) !=
              ((3 & (1u << plane)) != 0 ? 0xff : 0) ||
          DisplayHwReadByte(segment, 0x1fbc) !=
              ((0x0c & (1u << plane)) != 0 ? 0xff : 0)) {
        result = 13;
        goto cleanup;
      }
    }
  }

  ClearDrawPage();
  Blit(source, 0, 2, 8, 2, 1);
  offset = 2 * DISPLAY_ROW_BYTES + 1;
  for (plane = 0; plane < DISPLAY_PLANE_COUNT; ++plane) {
    DisplayHwSelectReadPlane(plane);
    if (DisplayHwReadByte(0xa000, offset) != expected[plane][0] ||
        DisplayHwReadByte(0xa000, offset + 1) != expected[plane][1]) {
      result = 12;
      goto cleanup;
    }
  }
  BlitPerPlane(source, 0, 3, 8, 2, 1);
  offset = 3 * DISPLAY_ROW_BYTES + 1;
  for (plane = 0; plane < DISPLAY_PLANE_COUNT; ++plane) {
    DisplayHwSelectReadPlane(plane);
    if (DisplayHwReadByte(0xa000, offset) != planar_expected[plane][0] ||
        DisplayHwReadByte(0xa000, offset + 1) != planar_expected[plane][1]) {
      result = 15;
      goto cleanup;
    }
  }
  BlitStencil(masked_source, 0, 0, 0, 1, 1, 0, 0, 0);
  ClearDrawPage();
  for (plane = 0; plane < DISPLAY_PLANE_COUNT; ++plane) {
    DisplayHwSelectReadPlane(plane);
    if (DisplayHwReadByte(0xa000, 0) != 0) {
      result = 17;
      goto cleanup;
    }
  }
  if (argc == 2 && strcmp(argv[1], "HOLD") == 0) {
    getch();
  }
  result = 0;

cleanup:
  PlatformRestore();
  if (!PlatformEnvironmentIsRestored()) {
    return kPlatformRestoreFailed;
  }
  if (result == 0) {
    puts("retal-c video smoke passed");
  }
  return result;
}
