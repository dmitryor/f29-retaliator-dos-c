// inert_display_hardware.c: Stands in for i_video.c and draws nothing, so that
// the menu and title tests run fast. Tests that look at pixels use
// fake_display_hardware.c.
#include <stdint.h>

#include "i_video.h"
#include "v_palette.h"

uint8_t MenuFlowDisplayConfigured;

void DisplayHwConfigureEgaVga(const uint8_t *attributes) {
  (void)attributes;
  MenuFlowDisplayConfigured = 1;
}

void DisplayHwSelectWritePlane(uint16_t plane) {
  (void)plane;
}

void DisplayHwSelectReadPlane(uint16_t plane) {
  (void)plane;
}

void DisplayHwWriteByte(uint16_t segment, uint16_t offset, uint16_t value) {
  (void)segment;
  (void)offset;
  (void)value;
}

void DisplayHwWritePlaneRows(uint16_t segment, uint16_t offset,
                             const uint8_t *rows, uint16_t stride,
                             uint16_t count) {
  (void)segment;
  (void)offset;
  (void)rows;
  (void)stride;
  (void)count;
}

uint8_t DisplayHwReadByte(uint16_t segment, uint16_t offset) {
  (void)segment;
  (void)offset;
  return 0;
}

void DisplayHwBeginUnmasked(void) {
}

void DisplayHwEndUnmasked(void) {
}

void DisplayHwBeginMasked(void) {
}

uint16_t DisplayHwIncrementColumn(uint16_t segment, uint16_t offset,
                                  uint16_t mask, uint16_t count,
                                  uint16_t step) {
  (void)segment;
  (void)mask;
  return offset + count * step;
}

void DisplayHwMaskedRow(uint16_t segment, uint16_t offset,
                        const uint8_t __far *masks, uint16_t groups,
                        uint16_t color0, uint16_t color1, uint16_t color2) {
  (void)segment;
  (void)offset;
  (void)masks;
  (void)groups;
  (void)color0;
  (void)color1;
  (void)color2;
}

void DisplayHwGlyphRows(uint16_t segment, uint16_t offset, const uint8_t *rows,
                        uint16_t nibble) {
  (void)segment;
  (void)offset;
  (void)rows;
  (void)nibble;
}

void DisplayHwColorWrite(uint16_t segment, uint16_t offset, uint8_t mask,
                         uint8_t color) {
  (void)segment;
  (void)offset;
  (void)mask;
  (void)color;
}

void DisplayHwBeginSpriteColumns(void) {
}

void DisplayHwSpriteColumn(uint16_t segment, uint16_t offset, uint8_t mask,
                           const uint8_t *planes) {
  (void)segment;
  (void)offset;
  (void)mask;
  (void)planes;
}

void DisplayHwEvenSpriteRow(uint16_t segment, uint16_t offset,
                            const uint8_t *cells, uint16_t groups) {
  (void)segment;
  (void)offset;
  (void)cells;
  (void)groups;
}

void DisplayHwInitializeColorRamp(uint16_t segment) {
  (void)segment;
}

void DisplayHwColorWriteRun(uint16_t segment, uint16_t offset, uint16_t count,
                            uint16_t mask, uint16_t color) {
  (void)segment;
  (void)offset;
  (void)count;
  (void)mask;
  (void)color;
}

void DisplayHwSetFillColor(uint8_t color) {
  (void)color;
}

void DisplayHwSelectBitMask(void) {
}

void DisplayHwClearRows(uint16_t segment, uint16_t offset, uint16_t width,
                        uint16_t rows) {
  (void)segment;
  (void)offset;
  (void)width;
  (void)rows;
}

void DisplayHwPlotPixel(uint16_t segment, uint16_t offset, uint8_t mask,
                        uint8_t color) {
  (void)segment;
  (void)offset;
  (void)mask;
  (void)color;
}

void DisplayHwPlotPixelPair(uint16_t segment, uint16_t offset, uint8_t mask,
                            uint8_t color) {
  (void)segment;
  (void)offset;
  (void)mask;
  (void)color;
}

void DisplayHwLineRun(uint16_t segment, uint16_t offset, uint16_t first_bit,
                      uint16_t run) {
  (void)segment;
  (void)offset;
  (void)first_bit;
  (void)run;
}

void DisplayHwSolidSpans(uint16_t segment, const int16_t *endpoints,
                         uint16_t count, uint16_t row_offset,
                         uint16_t odd_below) {
  (void)odd_below;
  (void)segment;
  (void)endpoints;
  (void)count;
  (void)row_offset;
}

void DisplayHwSetHalfStepColors(uint8_t color_a, uint8_t color_b) {
  (void)color_a;
  (void)color_b;
}

void DisplayHwHalfStepSpans(uint16_t segment, const int16_t *endpoints,
                            uint16_t count, uint16_t row_offset,
                            uint16_t odd_below) {
  (void)segment;
  (void)endpoints;
  (void)count;
  (void)row_offset;
  (void)odd_below;
}

void DisplayHwStippleHalfSpans(uint16_t segment, const int16_t *endpoints,
                               uint16_t count, uint16_t row_offset,
                               uint16_t odd_below) {
  (void)segment;
  (void)endpoints;
  (void)count;
  (void)row_offset;
  (void)odd_below;
}

void DisplayHwStippleQuarterSpans(uint16_t segment, const int16_t *endpoints,
                                  uint16_t count, uint16_t row_offset,
                                  uint16_t odd_below) {
  (void)segment;
  (void)endpoints;
  (void)count;
  (void)row_offset;
  (void)odd_below;
}

void DisplayHwEndMasked(void) {
}

void DisplayHwSetDisplayStart(uint16_t high) {
  (void)high;
}

void DisplayHwWaitForVBlank(void) {
}

void DisplayHwUploadPalette(uint8_t video_mode,
                            const PalettePreset __far *palette) {
  (void)video_mode;
  (void)palette;
}
