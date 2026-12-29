// fake_display_hardware.c: Stands in for i_video.c in the drawing tests, and
// draws into the model of the adapter (vga_adapter.c).
//
// The routines that fill rows use the same loop as the production code, through
// v_span.h. The others are written again here, so correct pixels in the model
// do not prove that the production ones are correct. video_smoke.c checks
// those, as far as it goes, on an adapter.

#include "fake_display_hardware.h"

#include <i86.h>
#include <string.h>

#include "i_dos.h"
#include "i_video.h"
#include "v_palette.h"

#include "vga_adapter.h"

uint8_t FakeDisplayMaskedCalls;
uint16_t FakeDisplayMaskedOffset;
uint8_t FakeDisplayMaskedValues[5];
uint8_t FakeDisplayConfigureCalls;
uint8_t FakeDisplayAttribute0;
uint8_t FakeDisplayAttribute15;
uint16_t FakeDisplayLastSegment;
uint8_t FakeDisplayVideoMode;

// No BIOS here either: the mode is only noted.
void PlatformSetVideoMode(uint8_t mode) {
  FakeDisplayVideoMode = mode;
}

#define GRAPHICS_PORT VGA_GRAPHICS_PORT
#define SEQUENCER_PORT VGA_SEQUENCER_PORT
#define CRTC_PORT VGA_CRTC_PORT
#define ATTRIBUTE_PORT VGA_ATTRIBUTE_PORT
#define STATUS_PORT VGA_STATUS_PORT

static void WriteIndexed(uint16_t port, uint8_t index, uint8_t value) {
  VgaPortWriteWord(port, (uint16_t)((uint16_t)index | ((uint16_t)value << 8)));
}

void FakeDisplayReset(void) {
  VgaReset();
  // Some tests plot points without setting a colour first, so index 8 is
  // selected here. After the real setup it is 5, and video_smoke.c checks that
  // the game selects 8 by itself.
  VgaPortWrite(GRAPHICS_PORT, 8);
  FakeDisplayMaskedCalls = 0;
  FakeDisplayMaskedOffset = 0;
  memset(FakeDisplayMaskedValues, 0, sizeof(FakeDisplayMaskedValues));
  FakeDisplayConfigureCalls = 0;
  FakeDisplayAttribute0 = 0;
  FakeDisplayAttribute15 = 0;
  FakeDisplayLastSegment = 0;
}

uint8_t FakeDisplayPixel(uint16_t x, uint16_t y) {
  return VgaPixel(x, y);
}

void DisplayHwConfigureEgaVga(const uint8_t *attributes) {
  static const uint8_t sequencer_values[5] = {0x03, 0x0b, 0x0f, 0x00, 0x06};
  static const uint8_t controller_values[9] = {
      0x00, 0x0f, 0x05, 0x00, 0x00, 0x08, 0x05, 0x00, 0xff};
  uint8_t index;

  ++FakeDisplayConfigureCalls;
  FakeDisplayAttribute0 = attributes[0];
  FakeDisplayAttribute15 = attributes[15];

  DisplayHwWaitForVBlank();
  for (index = 0; index < 20; ++index) {
    VgaPortWrite(ATTRIBUTE_PORT, index);
    VgaPortWrite(ATTRIBUTE_PORT, attributes[index]);
  }
  VgaPortWrite(ATTRIBUTE_PORT, 0x20);
  (void)VgaPortRead(STATUS_PORT);

  VgaPortWrite(SEQUENCER_PORT, 0x00);
  VgaPortWrite(SEQUENCER_PORT + 1, 0x01);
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

// The model has one page, and the three draw pages (0xa000, 0xa200, 0xa400) all
// lead to it. A segment in between, as the HUD without a panel uses it, still
// finds its own rows there.
static uint16_t PageOffset(uint16_t segment, uint16_t offset) {
  return (uint16_t)(offset + ((segment & 0x01ffu) << 4));
}

void DisplayHwSelectWritePlane(uint16_t plane) {
  WriteIndexed(SEQUENCER_PORT, 2, (uint8_t)(1 << plane));
}

void DisplayHwSelectReadPlane(uint16_t plane) {
  WriteIndexed(GRAPHICS_PORT, 5, 0x00);
  WriteIndexed(GRAPHICS_PORT, 4, plane);
}

void DisplayHwWriteByte(uint16_t segment, uint16_t offset, uint16_t value) {
  FakeDisplayLastSegment = segment;
  offset = PageOffset(segment, offset);
  VgaMemWrite(offset, value);
}

void DisplayHwWritePlaneRows(uint16_t segment, uint16_t offset,
                             const uint8_t *rows, uint16_t stride,
                             uint16_t count) {
  uint16_t plane;
  uint16_t index;

  FakeDisplayLastSegment = segment;
  offset = PageOffset(segment, offset);
  for (plane = 0; plane < 4; ++plane) {
    WriteIndexed(SEQUENCER_PORT, 2, (uint8_t)(1 << plane));
    for (index = 0; index < count; ++index) {
      VgaMemWrite(offset + index, rows[index]);
    }
    rows += stride;
  }
}

uint8_t DisplayHwReadByte(uint16_t segment, uint16_t offset) {
  FakeDisplayLastSegment = segment;
  offset = PageOffset(segment, offset);
  return VgaMemRead(offset);
}

void DisplayHwBeginUnmasked(void) {
  WriteIndexed(GRAPHICS_PORT, 5, 0x08);
  WriteIndexed(GRAPHICS_PORT, 1, 0x00);
  WriteIndexed(GRAPHICS_PORT, 8, 0xff);
}

void DisplayHwEndUnmasked(void) {
  WriteIndexed(SEQUENCER_PORT, 2, 0x0f);
  WriteIndexed(GRAPHICS_PORT, 1, 0x0f);
}

void DisplayHwBeginMasked(void) {
  WriteIndexed(GRAPHICS_PORT, 5, 0x0a);
  VgaPortWrite(GRAPHICS_PORT, 8);
}

uint16_t DisplayHwIncrementColumn(uint16_t segment, uint16_t offset,
                                  uint16_t mask, uint16_t count,
                                  uint16_t step) {
  uint16_t page = PageOffset(segment, 0);

  FakeDisplayLastSegment = segment;
  if (count == 0) {
    return offset;
  }
  VgaPortWrite(GRAPHICS_PORT + 1, mask);
  do {
    // `inc byte ptr es:[bx]` reads, which loads the latches, and writes back.
    uint8_t value = VgaMemRead((uint16_t)(page + offset));

    VgaMemWrite((uint16_t)(page + offset), (uint8_t)(value + 1));
    offset += step;
  } while (--count != 0);
  return offset;
}

static void MaskedStep(uint16_t offset, uint8_t mask, uint8_t color) {
  uint8_t value;

  VgaPortWrite(GRAPHICS_PORT + 1, mask);
  value = VgaMemRead(offset);
  VgaMemWrite(offset, (uint8_t)(value & color));
}

static void MaskedWrite(uint16_t segment, uint16_t offset, uint16_t mask0,
                        uint16_t color0, uint8_t mask1, uint16_t color1,
                        uint16_t color2) {
  FakeDisplayLastSegment = segment;
  offset = PageOffset(segment, offset);
  ++FakeDisplayMaskedCalls;
  FakeDisplayMaskedOffset = offset;
  FakeDisplayMaskedValues[0] = mask0;
  FakeDisplayMaskedValues[1] = color0;
  FakeDisplayMaskedValues[2] = mask1;
  FakeDisplayMaskedValues[3] = color1;
  FakeDisplayMaskedValues[4] = color2;

  MaskedStep(offset, mask0, color0);
  MaskedStep(offset, mask1, color1);
  MaskedStep(offset, (uint8_t)(mask0 & mask1), color2);
}

// One masked write for each group. The last one is noted for the tests.
void DisplayHwMaskedRow(uint16_t segment, uint16_t offset,
                        const uint8_t __far *masks, uint16_t groups,
                        uint16_t color0, uint16_t color1, uint16_t color2) {
  for (; groups != 0; --groups) {
    MaskedWrite(segment, offset, masks[0], color0, masks[1], color1, color2);
    ++offset;
    masks += 2;
  }
}

void DisplayHwColorWrite(uint16_t segment, uint16_t offset, uint8_t mask,
                         uint8_t color) {
  FakeDisplayLastSegment = segment;
  offset = PageOffset(segment, offset);
  MaskedStep(offset, mask, color);
}

void DisplayHwGlyphRows(uint16_t segment, uint16_t offset, const uint8_t *rows,
                        uint16_t nibble) {
  uint16_t count = 5;

  FakeDisplayLastSegment = segment;
  offset = PageOffset(segment, offset);
  for (; count != 0; --count) {
    uint8_t mask = (uint8_t)(*rows++ & nibble);
    uint8_t read;

    VgaPortWrite(GRAPHICS_PORT + 1, mask);
    read = VgaMemRead(offset);
    VgaMemWrite(offset, (uint8_t)(read & mask));
    offset += 40;
  }
}

void DisplayHwBeginSpriteColumns(void) {
  VgaPortWrite(GRAPHICS_PORT, 8);
  VgaPortWrite(SEQUENCER_PORT, 2);
}

// The caller has selected index 8 and the Map Mask, so only values are written
// here. The read is just for the latches, which keep the pixels outside the
// mask (display.inc 66d5..66f1).
void DisplayHwSpriteColumn(uint16_t segment, uint16_t offset, uint8_t mask,
                           const uint8_t *planes) {
  uint8_t plane;

  FakeDisplayLastSegment = segment;
  offset = PageOffset(segment, offset);
  VgaPortWrite(GRAPHICS_PORT + 1, mask);
  (void)VgaMemRead(offset);
  for (plane = 0; plane < VGA_PLANE_COUNT; ++plane) {
    VgaPortWrite(SEQUENCER_PORT + 1, (uint8_t)(1u << plane));
    VgaMemWrite(offset, planes[plane]);
  }
}

// The routine that draws a window comes from src/v_pablit.h, as in the
// production code. These macros only lead its reads and writes to the model.
typedef uint16_t PaCursor;

#define PA_ENTER(segment) (FakeDisplayLastSegment = (segment))
#define PA_CURSOR_AT(segment, offset) ((void)(segment), (uint16_t)(offset))
#define PA_STORE(cursor, value) VgaMemWrite((cursor), (uint8_t)value)
#define PA_LATCH(cursor) ((void)VgaMemRead(cursor))
#define PA_OUT(port, value) VgaPortWrite((port), (value))

#include "v_pablit.h"

// The first store also loads the latches for the three that follow, as in the
// original (display.inc 673f..676c).
void DisplayHwEvenSpriteRow(uint16_t segment, uint16_t offset,
                            const uint8_t *cells, uint16_t groups) {
  FakeDisplayLastSegment = segment;
  offset = PageOffset(segment, offset);
  while (groups != 0) {
    uint8_t value;

    VgaPortWrite(GRAPHICS_PORT + 1, cells[0]);
    if ((groups & 1) == 0) {
      VgaPortWrite(SEQUENCER_PORT + 1, 1);
      value = VgaMemRead(offset);
      VgaMemWrite(offset, (uint8_t)(value & cells[1]));
      VgaPortWrite(SEQUENCER_PORT + 1, 2);
      VgaMemWrite(offset, cells[2]);
      VgaPortWrite(SEQUENCER_PORT + 1, 4);
      VgaMemWrite(offset, cells[3]);
      VgaPortWrite(SEQUENCER_PORT + 1, 8);
      VgaMemWrite(offset, cells[4]);
    } else {
      VgaPortWrite(SEQUENCER_PORT + 1, 8);
      value = VgaMemRead(offset);
      VgaMemWrite(offset, (uint8_t)(value & cells[1]));
      VgaPortWrite(SEQUENCER_PORT + 1, 4);
      VgaMemWrite(offset, cells[2]);
      VgaPortWrite(SEQUENCER_PORT + 1, 2);
      VgaMemWrite(offset, cells[3]);
      VgaPortWrite(SEQUENCER_PORT + 1, 1);
      VgaMemWrite(offset, cells[4]);
    }
    ++offset;
    cells += 5;
    --groups;
  }
}

void DisplayHwInitializeColorRamp(uint16_t segment) {
  uint8_t color;

  FakeDisplayLastSegment = segment;
  VgaPortWrite(GRAPHICS_PORT, 5);
  VgaPortWrite(GRAPHICS_PORT + 1, 0x0a);
  VgaPortWrite(GRAPHICS_PORT, 8);
  VgaPortWrite(GRAPHICS_PORT + 1, 0xff);
  for (color = 0; color < 16; ++color) {
    VgaMemWrite(PageOffset(segment, (uint16_t)(kColorRampOffset + color)),
                color);
  }
}

void DisplayHwColorWriteRun(uint16_t segment, uint16_t offset, uint16_t count,
                            uint16_t mask, uint16_t color) {
  FakeDisplayLastSegment = segment;
  offset = PageOffset(segment, offset);
  if (count == 0) {
    return;
  }
  VgaPortWrite(GRAPHICS_PORT + 1, mask);
  if (mask == 0xff) {
    // Whole bytes, written without reading.
    do {
      VgaMemWrite(offset++, color);
    } while (--count != 0);
    return;
  }
  do {
    uint8_t value = VgaMemRead(offset);

    VgaMemWrite(offset, (uint8_t)(value & color));
    ++offset;
  } while (--count != 0);
}

// Stands for the production code's _fmemset.
static void SpanFill(uint16_t at, uint8_t color, uint16_t count) {
  for (; count != 0; --count) {
    VgaMemWrite(at++, color);
  }
}

#define RETAL_SPAN_POINTER uint16_t
#define RETAL_SPAN_ADDRESS(segment, offset) \
  (FakeDisplayLastSegment = (segment), PageOffset(segment, offset))
#define RETAL_SPAN_INDEX(index, value) WriteIndexed(GRAPHICS_PORT, index, value)
#define RETAL_SPAN_SELECT_MASK() VgaPortWrite(GRAPHICS_PORT, 8)
#define RETAL_SPAN_MASK(mask) VgaPortWrite(GRAPHICS_PORT + 1, mask)
#define RETAL_SPAN_AND(at, color) VgaMemWrite((at), VgaMemRead(at) & (color))
#define RETAL_SPAN_LATCH(segment, offset) \
  VgaMemRead(PageOffset(segment, offset))
#define RETAL_SPAN_FILL(at, color, count) SpanFill(at, color, count)
#include "v_span.h"

void DisplayHwEndMasked(void) {
  WriteIndexed(GRAPHICS_PORT, 5, 0x08);
}

void DisplayHwSetDisplayStart(uint16_t high) {
  WriteIndexed(CRTC_PORT, 0x0c, high);
}

void DisplayHwWaitForVBlank(void) {
  while ((VgaPortRead(STATUS_PORT) & 8) != 0) {
  }
  while ((VgaPortRead(STATUS_PORT) & 8) == 0) {
  }
}

void DisplayHwUploadPalette(uint8_t video_mode,
                            const PalettePreset __far *palette) {
  (void)video_mode;
  (void)palette;
}
