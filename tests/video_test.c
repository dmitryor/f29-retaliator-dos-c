// video_test.c: The display (v_video.c, i_video.c): the pages, pictures and
// sprites in their planes, clipping, and the red or dark tint under strong G.
//
// It draws into the model of the adapter (vga_adapter.c). Expected values come
// from the original's instructions, in display.inc unless said otherwise.

#include "v_video.h"

#include <stdio.h>

#include "fake_display_hardware.h"
#include "r_local.h"
#include "v_palette.h"
#include "i_video.h"
#include "vga_adapter.h"

static unsigned failures;

#define CHECK(condition)                                             \
  do {                                                               \
    if (!(condition)) {                                              \
      printf("video test failure at line %u\n", (unsigned)__LINE__); \
      ++failures;                                                    \
    }                                                                \
  } while (0)

// After the setup the rows and the three pages are where they should be.
// Conformance oracle: SetupVideoAndBuildScanlineTable (6388..64e8) and its
// three DrawPageState records.
static void CheckRecoveredDisplayState(void) {
  FakeDisplayReset();
  CHECK(SetupVideoAndBuildScanlineTable(kVideoModeVga) == kDisplayOk);
  CHECK(FakeDisplayVideoMode == 0x0d);
  CHECK(FakeDisplayConfigureCalls == 1);
  CHECK(FakeDisplayAttribute0 == 0);
  CHECK(FakeDisplayAttribute15 == 0x0f);
  CHECK(g_display.RowOffsetTable[1] == 0x0140);
  CHECK(g_display.RowOffsetTable[199] == 0xf8c0);
  CHECK(g_display.DrawPageStateTable[0].draw_segment_high == 0xa0);
  CHECK(g_display.DrawPageStateTable[1].draw_segment_high == 0xa2);
  CHECK(g_display.DrawPageStateTable[2].draw_segment_high == 0xa4);
  CHECK(g_display.DrawPageStateTable[0].crtc_start_high == 0x00);
  CHECK(g_display.DrawPageStateTable[1].crtc_start_high == 0x20);
  CHECK(g_display.DrawPageStateTable[2].crtc_start_high == 0x40);
}

// One page is shown and the next is drawn on. Swapping goes back to draw on the
// page that is shown, and swapping again returns. Conformance oracle:
// FlipPageAndUpdatePalette (631b..6355) and SwapDrawPageWithSavedPage
// (62ff..6313).
static void CheckSwapDrawPageWithSavedPage(void) {
  static const uint8_t source[4] = {0x10, 0x20, 0x30, 0x40};

  FakeDisplayReset();
  CHECK(SetupVideoAndBuildScanlineTable(kVideoModeVga) == kDisplayOk);
  FlipPageAndUpdatePalette();
  CHECK(g_display.displayed_page == 0);
  CHECK(g_display.active_draw_page == 1);
  CHECK(g_display.saved_draw_page == 0);
  BlitPerPlane(source, 0, 0, 0, 1, 1);
  CHECK(FakeDisplayLastSegment == 0xa200);

  SwapDrawPageWithSavedPage();
  CHECK(g_display.displayed_page == 0);
  CHECK(g_display.active_draw_page == 0);
  CHECK(g_display.saved_draw_page == 1);
  BlitPerPlane(source, 0, 0, 0, 1, 1);
  CHECK(FakeDisplayLastSegment == 0xa000);

  SwapDrawPageWithSavedPage();
  CHECK(g_display.active_draw_page == 1);
  CHECK(g_display.saved_draw_page == 0);
  BlitPerPlane(source, 0, 0, 0, 1, 1);
  CHECK(FakeDisplayLastSegment == 0xa200);
}

// In a picture every second group of 8 pixels has its four planes in reverse
// order. Taking them all in the same order gives wrong colours. Conformance
// oracle: Blit (65a0..6603).
static void CheckAlternatingPlaneOrder(void) {
  static const uint8_t source[8] = {
      0x10, 0x20, 0x30, 0x40, 0x11, 0x21, 0x31, 0x41};
  uint16_t offset = 2 * DISPLAY_ROW_BYTES + 1;

  FakeDisplayReset();
  Blit(source, 0, 2, 8, 2, 1);
  CHECK(FakeDisplayPlanes[0][offset] == 0x10);
  CHECK(FakeDisplayPlanes[1][offset] == 0x20);
  CHECK(FakeDisplayPlanes[2][offset] == 0x30);
  CHECK(FakeDisplayPlanes[3][offset] == 0x40);
  CHECK(FakeDisplayPlanes[0][offset + 1] == 0x41);
  CHECK(FakeDisplayPlanes[1][offset + 1] == 0x31);
  CHECK(FakeDisplayPlanes[2][offset + 1] == 0x21);
  CHECK(FakeDisplayPlanes[3][offset + 1] == 0x11);
  CHECK(FakeDisplayLastSegment == 0xa000);
}

// Other pictures have their planes in the plain order. Conformance oracle:
// BlitPerPlane (6659..666d).
static void CheckSequentialPlaneOrder(void) {
  static const uint8_t source[8] = {
      0x10, 0x20, 0x30, 0x40, 0x11, 0x21, 0x31, 0x41};
  uint16_t offset = 3 * DISPLAY_ROW_BYTES + 1;
  uint8_t plane;

  FakeDisplayReset();
  BlitPerPlane(source, 0, 3, 8, 2, 1);
  for (plane = 0; plane < DISPLAY_PLANE_COUNT; ++plane) {
    CHECK(FakeDisplayPlanes[plane][offset] == (uint8_t)(0x10 + plane * 0x10));
    CHECK(FakeDisplayPlanes[plane][offset + 1] ==
          (uint8_t)(0x11 + plane * 0x10));
  }
}

// Clearing the page clears all of it, whatever mask the letter before it left.
// Conformance oracle: 61f0..61f8.
static void CheckFullClearRestoresBitMask(void) {
  static const uint8_t source[2] = {0x01, 0x00};
  uint8_t plane;

  FakeDisplayReset();
  for (plane = 0; plane < DISPLAY_PLANE_COUNT; ++plane) {
    FakeDisplayPlanes[plane][0] = 0xff;
  }
  BlitStencil(source, 0, 0, 0, 1, 1, 0, 0, 0);
  CHECK(FakeDisplayBitMask == 0);
  ClearDrawPage();
  for (plane = 0; plane < DISPLAY_PLANE_COUNT; ++plane) {
    CHECK(FakeDisplayPlanes[plane][0] == 0);
  }
}

// A stencil has two layers, each drawn in a colour, and a third colour where
// both are set. Conformance oracle: BlitStencil (6808..6818).
static void CheckMaskedWordOrder(void) {
  static const uint8_t source[2] = {0xf0, 0x3c};

  FakeDisplayMaskedCalls = 0;
  BlitStencil(source, 0, 4, 16, 1, 1, 1, 2, 4);
  CHECK(FakeDisplayMaskedCalls == 1);
  CHECK(FakeDisplayMaskedOffset == 4 * DISPLAY_ROW_BYTES + 2);
  CHECK(FakeDisplayMaskedValues[0] == 0xf0);
  CHECK(FakeDisplayMaskedValues[1] == 1);
  CHECK(FakeDisplayMaskedValues[2] == 0x3c);
  CHECK(FakeDisplayMaskedValues[3] == 2);
  CHECK(FakeDisplayMaskedValues[4] == 4);
  CHECK(FakeDisplayLastSegment == 0xa000);
}

// Sprites with an even number of groups also have every second group in
// reverse. Each group is a mask and four planes. Conformance oracle:
// BlitSpriteEvenWidth (673f..676c).
static void CheckEvenWidthSpritePlaneOrder(void) {
  static const uint8_t source[10] = {
      0xff, 0x0f, 0x10, 0x20, 0x30,
      0xff, 0xf0, 0x11, 0x21, 0x31};
  uint16_t offset = 2 * DISPLAY_ROW_BYTES + 1;
  uint8_t plane;

  FakeDisplayReset();
  for (plane = 0; plane < DISPLAY_PLANE_COUNT; ++plane) {
    FakeDisplayPlanes[plane][offset] = 0xaa;
    FakeDisplayPlanes[plane][offset + 1] = 0xaa;
  }
  DisplayHwSelectReadPlane(0);
  BlitInlineSpritePlanar(source, 0, 2, 8, 2, 1);
  // The first plane's byte is combined with what is read from the screen by
  // AND. In the display's usual state that read gives 0xff everywhere, so the
  // byte arrives unchanged. Which plane is selected for reading does not matter
  // (6729..672f, 6743).
  CHECK(FakeDisplayPlanes[0][offset] == 0x0f);
  CHECK(FakeDisplayPlanes[1][offset] == 0x10);
  CHECK(FakeDisplayPlanes[2][offset] == 0x20);
  CHECK(FakeDisplayPlanes[3][offset] == 0x30);
  CHECK(FakeDisplayPlanes[3][offset + 1] == 0xf0);
  CHECK(FakeDisplayPlanes[2][offset + 1] == 0x11);
  CHECK(FakeDisplayPlanes[1][offset + 1] == 0x21);
  CHECK(FakeDisplayPlanes[0][offset + 1] == 0x31);
}

// A sprite with an odd number of groups goes to another routine, and there too
// the pixels its mask leaves out stay as they were (6695, 6680).
static void CheckSpriteBlitterDispatch(void) {
  static const uint8_t source[5] = {0x0f, 0x00, 0xff, 0xff, 0xff};
  uint16_t offset = 2 * DISPLAY_ROW_BYTES + 1;
  uint8_t plane;

  FakeDisplayReset();
  for (plane = 0; plane < DISPLAY_PLANE_COUNT; ++plane) {
    FakeDisplayPlanes[plane][offset] = 0xc3;
  }
  DisplayHwSelectReadPlane(0);
  BlitInlineSpritePlanar(source, 0, 2, 8, 1, 1);
  // All four planes copied, each with 0xc3's upper half left.
  CHECK(FakeDisplayPlanes[0][offset] == 0xc0);
  CHECK(FakeDisplayPlanes[1][offset] == 0xcf);
}

// An explosion's picture can be centred on any pixel, and is cut at the edge of
// the screen. Conformance oracle: BlitSpriteCentered and ClipBlitToViewport
// (5d04..60c8).
static void CheckCentredSpriteShiftAndClip(void) {
  static const uint8_t source[20] = {
      0x81, 0x80, 0x01, 0x00, 0x00,
      0x08, 0x00, 0x00, 0x08, 0x00};

  FakeDisplayReset();
  BlitSpriteCentered(source, 0, 1, 11, 4, 1, 319, 200);
  CHECK(FakeDisplayPixel(7, 0) == 1);
  CHECK(FakeDisplayPixel(14, 0) == 2);
  CHECK(FakeDisplayPixel(11, 1) == 4);
  CHECK(FakeDisplayPixel(6, 0) == 0);
  CHECK(FakeDisplayPixel(15, 0) == 0);

  // Half of a sprite 8 pixels wide is past the left edge. The original does not
  // count the group across the edge and draws nothing (60a4..60b3).
  FakeDisplayReset();
  BlitSpriteCentered(source, 0, 1, 0, 4, 1, 319, 200);
  CHECK(FakeDisplayPixel(0, 1) == 0);

  // The same place with a sprite 16 pixels wide: the right half is drawn.
  FakeDisplayReset();
  BlitSpriteCentered(source, 0, 1, 0, 8, 1, 319, 200);
  CHECK(FakeDisplayPixel(4, 0) == 4);
  CHECK(FakeDisplayPixel(0, 0) == 0);
}

static void FillUntintedPreset(PalettePreset *preset) {
  uint8_t index;

  for (index = 0; index < kPaletteColorCount; ++index) {
    preset->rgb.colors[index].r = 0;
    preset->rgb.colors[index].g = 0;
    preset->rgb.colors[index].b = 0;
    preset->attr.regs[index] = (uint8_t)(0xa0 + index);
  }
  preset->rgb.colors[1].r = 0x4f;
  preset->rgb.colors[1].g = 0x4f;
  preset->rgb.colors[1].b = 0x4f;
  preset->rgb.colors[15].r = 0x01;
  preset->rgb.colors[15].g = 0x01;
  preset->rgb.colors[15].b = 0x01;
}

// Strong G tints the picture: red for negative G, dark for positive. The tint
// is worked out only when it changes.
//
// Conformance oracle: FlipPageWithGStrainTint (flight.inc 57d2..5808). The low
// byte of the strain is the direction, 1 or 0xff, and the high byte its
// strength. At strength 1, red gets +2 and green and blue -2, or all three -2.
static void CheckVgaGStrainBlend(void) {
  static PalettePreset untinted;

  FillUntintedPreset(&untinted);
  FakeDisplayReset();
  CHECK(SetupVideoAndBuildScanlineTable(kVideoModeVga) == kDisplayOk);
  // The original starts as if 0x0101 were already set (4ea9). Going to 0 first
  // makes the next one count.
  DisplayUpdatePaletteEffect(&untinted, 0);
  CHECK(g_display.live_palette.rgb.colors[1].r == 0x4f);
  DisplayUpdatePaletteEffect(&untinted, 0x0101);
  CHECK(g_display.palette_pending == 1);
  CHECK(g_display.live_palette.rgb.colors[1].r == 0x51);
  CHECK(g_display.live_palette.rgb.colors[1].g == 0x4d);
  CHECK(g_display.live_palette.rgb.colors[1].b == 0x4d);

  g_display.palette_pending = 0;
  DisplayUpdatePaletteEffect(&untinted, 0x0101);
  CHECK(g_display.palette_pending == 0);

  DisplayUpdatePaletteEffect(&untinted, 0x01ff);
  CHECK(g_display.live_palette.rgb.colors[1].r == 0x4d);
  CHECK(g_display.live_palette.rgb.colors[1].g == 0x4d);
  CHECK(g_display.live_palette.rgb.colors[1].b == 0x4d);
  CHECK(g_display.live_palette.rgb.colors[15].r == 0);
  CHECK(g_display.live_palette.rgb.colors[15].g == 0);
  CHECK(g_display.live_palette.rgb.colors[15].b == 0);
}

// Rows filled with two colours like a chessboard, through the production code's
// own loop. The rows are given from the bottom up. The empty one counts for the
// pattern, one ends inside a byte, one at its end, and one has whole bytes in
// the middle.
//
// Conformance: DrawHLinePlanarHalfStep (plot.inc 0cbc..0d25).
static void CheckSharedSpanWalk(void) {
  static const int16_t endpoints[] = {1, 4, 0, 8, 3, 25, 8, 10, 4, 4};
  uint16_t x;
  uint16_t y;

  FakeDisplayReset();
  CHECK(SetupVideoAndBuildScanlineTable(kVideoModeVga) == kDisplayOk);
  ClearDrawPage();
  DisplayHwSetHalfStepColors(3, 5);
  DisplayHwHalfStepSpans(0xa000, endpoints, 5, 8 * DISPLAY_ROW_BYTES, 1);
  for (y = 4; y <= 8; ++y) {
    uint16_t index = (y - 4) * 2;
    for (x = 0; x < 32; ++x) {
      uint8_t expected = 0;
      if (x >= endpoints[index] && x < endpoints[index + 1]) {
        // The first colour is on the even X in the bottom row, on the odd X one
        // row up.
        expected = ((x + 8 - y) & 1) == 0 ? 3 : 5;
      }
      CHECK(FakeDisplayPixel(x, y) == expected);
    }
  }
  // The last mask written is that of the second colour in the top row, X = 1
  // and X = 3. The routine leaves it set (0ccc..0cf4).
  CHECK(VgaGraphicsRegister(VGA_GC_BIT_MASK) == 0x50);
  CHECK(VgaGraphicsRegister(VGA_GC_MODE) == 0x08);
}

int main(void) {
  CheckRecoveredDisplayState();
  CheckAlternatingPlaneOrder();
  CheckSequentialPlaneOrder();
  CheckFullClearRestoresBitMask();
  CheckMaskedWordOrder();
  CheckEvenWidthSpritePlaneOrder();
  CheckSpriteBlitterDispatch();
  CheckCentredSpriteShiftAndClip();
  CheckSwapDrawPageWithSavedPage();
  CheckVgaGStrainBlend();
  CheckSharedSpanWalk();

  if (failures != 0) {
    printf("retal-c video tests: %u failure(s)\n", failures);
    return 1;
  }
  puts("retal-c video tests passed");
  return 0;
}
