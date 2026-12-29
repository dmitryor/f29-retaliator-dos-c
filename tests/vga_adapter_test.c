// vga_adapter_test.c: Checks the model of an EGA/VGA adapter (vga_adapter.c)
// that the drawing tests rely on.
//
// Conformance to the documented behaviour of the adapter, and independent of
// this port: nothing here calls code from src/. Expected values come from the
// IBM VGA register reference as restated by FreeVGA (vga/graphreg.htm,
// vga/vgamem.htm) and from Abrash's Graphics Programming Black Book, chapters
// 25 to 27.

#include <stdio.h>
#include <string.h>

#include "golden_canvas.h"
#include "vga_adapter.h"

static unsigned failures;

#define CHECK(condition)                                                   \
  do {                                                                     \
    if (!(condition)) {                                                    \
      printf("vga adapter test failure at line %u\n", (unsigned)__LINE__); \
      ++failures;                                                          \
    }                                                                      \
  } while (0)

static void SetGraphics(uint8_t index, uint8_t value) {
  VgaPortWriteWord(VGA_GRAPHICS_PORT,
                   (uint16_t)((uint16_t)index | ((uint16_t)value << 8)));
}

static void SetSequencer(uint8_t index, uint8_t value) {
  VgaPortWriteWord(VGA_SEQUENCER_PORT,
                   (uint16_t)((uint16_t)index | ((uint16_t)value << 8)));
}

// The plainest state: a byte that is written goes to all four planes as it is.
static void BeginDirect(void) {
  VgaReset();
  SetGraphics(VGA_GC_MODE, 0x00);
  SetGraphics(VGA_GC_ENABLE_SET_RESET, 0x00);
  SetGraphics(VGA_GC_BIT_MASK, 0xff);
  SetGraphics(VGA_GC_DATA_ROTATE, 0x00);
  SetSequencer(VGA_SEQ_MAP_MASK, 0x0f);
}

static void TestDirectWriteReachesEveryPlane(void) {
  BeginDirect();
  VgaMemWrite(0, 0xa5);

  // Write mode 0 without Set/Reset: the byte itself, in each plane that the Map
  // Mask enables.
  CHECK(VgaPlanes[0][0] == 0xa5);
  CHECK(VgaPlanes[1][0] == 0xa5);
  CHECK(VgaPlanes[2][0] == 0xa5);
  CHECK(VgaPlanes[3][0] == 0xa5);
}

static void TestMapMaskSelectsPlanes(void) {
  BeginDirect();
  SetSequencer(VGA_SEQ_MAP_MASK, 0x05);
  VgaMemWrite(0, 0xff);

  CHECK(VgaPlanes[0][0] == 0xff);
  CHECK(VgaPlanes[1][0] == 0x00);
  CHECK(VgaPlanes[2][0] == 0xff);
  CHECK(VgaPlanes[3][0] == 0x00);
  // Planes 0 and 2 set is colour 5.
  CHECK(VgaPixel(0, 0) == 5);
}

static void TestSetResetSuppliesColor(void) {
  BeginDirect();
  SetGraphics(VGA_GC_ENABLE_SET_RESET, 0x0f);
  SetGraphics(VGA_GC_SET_RESET, 0x09);
  // The byte written makes no difference now: the colour comes from Set/Reset.
  VgaMemWrite(0, 0xf0);

  CHECK(VgaPlanes[0][0] == 0xff);
  CHECK(VgaPlanes[1][0] == 0x00);
  CHECK(VgaPlanes[2][0] == 0x00);
  CHECK(VgaPlanes[3][0] == 0xff);
  CHECK(VgaPixel(0, 0) == 9);
  CHECK(VgaPixel(7, 0) == 9);
}

static void TestPartialEnableSetResetMixesSources(void) {
  BeginDirect();
  // Planes 0 and 1 take Set/Reset; planes 2 and 3 take the host byte.
  SetGraphics(VGA_GC_ENABLE_SET_RESET, 0x03);
  SetGraphics(VGA_GC_SET_RESET, 0x01);
  VgaMemWrite(0, 0x3c);

  CHECK(VgaPlanes[0][0] == 0xff);
  CHECK(VgaPlanes[1][0] == 0x00);
  CHECK(VgaPlanes[2][0] == 0x3c);
  CHECK(VgaPlanes[3][0] == 0x3c);
}

static void TestBitMaskBlendsAgainstLatch(void) {
  uint8_t plane;

  BeginDirect();
  for (plane = 0; plane < VGA_PLANE_COUNT; ++plane) {
    VgaPlanes[plane][0] = 0xff;
  }
  // Only a read loads the latches, from which the masked pixels are taken.
  (void)VgaMemRead(0);
  SetGraphics(VGA_GC_BIT_MASK, 0x0f);
  VgaMemWrite(0, 0x00);

  // The pixels in the mask are new, the others come from the latch.
  CHECK(VgaPlanes[0][0] == 0xf0);
  CHECK(VgaPlanes[3][0] == 0xf0);
}

static void TestWriteModeTwoExpandsNibble(void) {
  BeginDirect();
  SetGraphics(VGA_GC_MODE, 0x02);
  VgaMemWrite(0, 0x06);

  // Colour 6 is planes 1 and 2.
  CHECK(VgaPlanes[0][0] == 0x00);
  CHECK(VgaPlanes[1][0] == 0xff);
  CHECK(VgaPlanes[2][0] == 0xff);
  CHECK(VgaPlanes[3][0] == 0x00);
  CHECK(VgaPixel(3, 0) == 6);
}

static void TestWriteModeOneCopiesLatch(void) {
  BeginDirect();
  VgaPlanes[0][0] = 0x12;
  VgaPlanes[1][0] = 0x34;
  VgaPlanes[2][0] = 0x56;
  VgaPlanes[3][0] = 0x78;
  (void)VgaMemRead(0);

  SetGraphics(VGA_GC_MODE, 0x01);
  // Write mode 1 ignores the byte written.
  VgaMemWrite(1, 0x00);

  CHECK(VgaPlanes[0][1] == 0x12);
  CHECK(VgaPlanes[1][1] == 0x34);
  CHECK(VgaPlanes[2][1] == 0x56);
  CHECK(VgaPlanes[3][1] == 0x78);
}

static void TestWriteModeThreeMasksWithHostByte(void) {
  BeginDirect();
  (void)VgaMemRead(0);
  SetGraphics(VGA_GC_MODE, 0x03);
  SetGraphics(VGA_GC_SET_RESET, 0x0f);
  SetGraphics(VGA_GC_BIT_MASK, 0xff);
  // In write mode 3 the byte written narrows the mask, and the colour is always
  // Set/Reset.
  VgaMemWrite(0, 0x81);

  CHECK(VgaPlanes[0][0] == 0x81);
  CHECK(VgaPlanes[3][0] == 0x81);
  CHECK(VgaPixel(0, 0) == 0x0f);
  CHECK(VgaPixel(1, 0) == 0);
  CHECK(VgaPixel(7, 0) == 0x0f);
}

static void TestLogicalOperations(void) {
  static const uint8_t kFunctions[3] = {0x08, 0x10, 0x18};
  static const uint8_t kExpected[3] = {0x0f & 0x3c, 0x0f | 0x3c, 0x0f ^ 0x3c};
  uint8_t index;

  for (index = 0; index < 3; ++index) {
    BeginDirect();
    VgaPlanes[0][0] = 0x3c;
    (void)VgaMemRead(0);
    SetGraphics(VGA_GC_DATA_ROTATE, kFunctions[index]);
    VgaMemWrite(0, 0x0f);
    CHECK(VgaPlanes[0][0] == kExpected[index]);
  }
}

static void TestDataRotate(void) {
  BeginDirect();
  SetGraphics(VGA_GC_DATA_ROTATE, 0x02);
  VgaMemWrite(0, 0x03);

  // A rotate count of 2 rotates the host byte right.
  CHECK(VgaPlanes[0][0] == 0xc0);
}

static void TestReadModeZeroSelectsPlane(void) {
  BeginDirect();
  VgaPlanes[0][0] = 0x11;
  VgaPlanes[1][0] = 0x22;
  VgaPlanes[2][0] = 0x33;
  VgaPlanes[3][0] = 0x44;

  SetGraphics(VGA_GC_MODE, 0x00);
  SetGraphics(VGA_GC_READ_MAP_SELECT, 2);
  CHECK(VgaMemRead(0) == 0x33);
  SetGraphics(VGA_GC_READ_MAP_SELECT, 3);
  CHECK(VgaMemRead(0) == 0x44);
}

static void TestReadModeOneColorCompare(void) {
  VgaReset();
  // After the display was set up, reads compare colours but look at no plane,
  // so that every read gives 0xff. The drawing routines rely on that.
  CHECK(VgaGraphicsRegister(VGA_GC_MODE) == 0x08);
  CHECK(VgaGraphicsRegister(VGA_GC_COLOR_DONT_CARE) == 0x00);
  VgaPlanes[0][0] = 0x5a;
  CHECK(VgaMemRead(0) == 0xff);

  // With planes 0 and 1 looked at, a bit is set only where both match.
  SetGraphics(VGA_GC_COLOR_DONT_CARE, 0x03);
  SetGraphics(VGA_GC_COLOR_COMPARE, 0x01);
  VgaPlanes[0][0] = 0xf0;
  VgaPlanes[1][0] = 0x0f;
  // Plane 0 must be 1 and plane 1 must be 0, which is so in the upper half
  // only.
  CHECK(VgaMemRead(0) == 0xf0);
}

static void TestReadLoadsLatchesInEitherReadMode(void) {
  BeginDirect();
  VgaPlanes[1][4] = 0x7e;
  SetGraphics(VGA_GC_MODE, 0x08);
  SetGraphics(VGA_GC_READ_MAP_SELECT, 0);
  // The read gives a comparison, but the latches are loaded all the same.
  (void)VgaMemRead(4);
  SetGraphics(VGA_GC_MODE, 0x01);
  VgaMemWrite(5, 0x00);
  CHECK(VgaPlanes[1][5] == 0x7e);
}

static void TestUnloadedLatchIsReported(void) {
  BeginDirect();
  VgaClearViolations();
  SetGraphics(VGA_GC_BIT_MASK, 0x0f);
  VgaMemWrite(0, 0xff);
  CHECK(VgaViolationCount() == 1);

  // Without the mistake, no report.
  BeginDirect();
  VgaClearViolations();
  (void)VgaMemRead(0);
  SetGraphics(VGA_GC_BIT_MASK, 0x0f);
  VgaMemWrite(0, 0xff);
  CHECK(VgaViolationCount() == 0);
}

static void TestNoPlanesEnabledIsReported(void) {
  BeginDirect();
  VgaClearViolations();
  SetSequencer(VGA_SEQ_MAP_MASK, 0x00);
  VgaMemWrite(0, 0xff);
  CHECK(VgaViolationCount() == 1);
  CHECK(VgaPlanes[0][0] == 0);
}

static void TestDataBeforeIndexIsReported(void) {
  VgaReset();
  VgaClearViolations();
  // A value written before any index was selected.
  VgaPortWrite(VGA_GRAPHICS_PORT + 1, 0x0f);
  CHECK(VgaViolationCount() == 1);
}

static void TestIdleStateChecks(void) {
  VgaReset();
  VgaClearViolations();
  VgaCheckIdle("ambient");
  CHECK(VgaViolationCount() == 0);

  SetGraphics(VGA_GC_BIT_MASK, 0x0f);
  VgaCheckIdle("left a partial bit mask");
  CHECK(VgaViolationCount() == 1);

  VgaReset();
  VgaClearViolations();
  SetGraphics(VGA_GC_MODE, 0x0a);
  VgaCheckIdle("left write mode 2 armed");
  CHECK(VgaViolationCount() == 1);

  VgaReset();
  VgaClearViolations();
  SetSequencer(VGA_SEQ_MAP_MASK, 0x01);
  VgaCheckIdle("left one plane selected");
  CHECK(VgaViolationCount() == 1);

  VgaReset();
  VgaClearViolations();
  SetGraphics(VGA_GC_ENABLE_SET_RESET, 0x00);
  VgaCheckIdle("left set/reset disabled");
  CHECK(VgaViolationCount() == 1);
}

static void TestChecksCanBeSuspended(void) {
  BeginDirect();
  VgaClearViolations();
  VgaSetChecksEnabled(0);
  SetSequencer(VGA_SEQ_MAP_MASK, 0x00);
  VgaMemWrite(0, 0xff);
  CHECK(VgaViolationCount() == 0);
  VgaSetChecksEnabled(1);
}

static void TestGoldenCanvas(void) {
  static const char *const kExpected[] = {
    "FFFF....",
    "........",
    NULL
  };
  static const char *const kWildcards[] = {
    "FFFF????",
    "????????",
    NULL
  };
  static const char *const kWrong[] = {
    "FFFFFFFF",
    "........",
    NULL
  };

  BeginDirect();
  SetGraphics(VGA_GC_BIT_MASK, 0xf0);
  (void)VgaMemRead(0);
  SetGraphics(VGA_GC_MODE, 0x02);
  VgaMemWrite(0, 0x0f);

  CHECK(GoldenCanvasCheck("half byte", 0, 0, kExpected) == 1);
  CHECK(GoldenCanvasCheck("half byte with wildcards", 0, 0, kWildcards) == 1);
  printf("--- the following mismatch report is expected ---\n");
  CHECK(GoldenCanvasCheck("deliberate mismatch", 0, 0, kWrong) == 0);
  printf("--- end of expected mismatch report ---\n");
}

int main(void) {
  TestDirectWriteReachesEveryPlane();
  TestMapMaskSelectsPlanes();
  TestSetResetSuppliesColor();
  TestPartialEnableSetResetMixesSources();
  TestBitMaskBlendsAgainstLatch();
  TestWriteModeTwoExpandsNibble();
  TestWriteModeOneCopiesLatch();
  TestWriteModeThreeMasksWithHostByte();
  TestLogicalOperations();
  TestDataRotate();
  TestReadModeZeroSelectsPlane();
  TestReadModeOneColorCompare();
  TestReadLoadsLatchesInEitherReadMode();
  TestUnloadedLatchIsReported();
  TestNoPlanesEnabledIsReported();
  TestDataBeforeIndexIsReported();
  TestIdleStateChecks();
  TestChecksCanBeSuspended();
  TestGoldenCanvas();

  if (failures != 0) {
    printf("retal-c vga adapter tests failed: %u\n", failures);
    return 1;
  }
  printf("retal-c vga adapter tests passed\n");
  return 0;
}
