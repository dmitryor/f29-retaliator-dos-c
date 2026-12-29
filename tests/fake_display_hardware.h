// fake_display_hardware.h: Stands in for i_video.c in the drawing tests. What
// is drawn goes to the model of the adapter (vga_adapter.h).

#ifndef RETAL_FAKE_DISPLAY_HARDWARE_H
#define RETAL_FAKE_DISPLAY_HARDWARE_H

#include <stdint.h>

#include "vga_adapter.h"

#define FAKE_DISPLAY_PLANE_SIZE VGA_PLANE_SIZE

// The planes of the model, for tests that fill or check them directly.
#define FakeDisplayPlanes VgaPlanes

// Two registers of the model: the write mode (index 5, bits 0 and 1) and the
// Bit Mask (index 8).
#define FakeDisplayWriteMode ((uint8_t)(VgaGraphicsRegister(VGA_GC_MODE) & 3))
#define FakeDisplayBitMask VgaGraphicsRegister(VGA_GC_BIT_MASK)

// What DisplayHwMaskedRow, the setup and the last drawing routine were given,
// and how often the first two were called.
extern uint8_t FakeDisplayMaskedCalls;
extern uint16_t FakeDisplayMaskedOffset;
extern uint8_t FakeDisplayMaskedValues[5];
extern uint8_t FakeDisplayConfigureCalls;
extern uint8_t FakeDisplayAttribute0;
extern uint8_t FakeDisplayAttribute15;
extern uint16_t FakeDisplayLastSegment;
// The mode of the last PlatformSetVideoMode call.
extern uint8_t FakeDisplayVideoMode;

void FakeDisplayReset(void);
uint8_t FakeDisplayPixel(uint16_t x, uint16_t y);

#endif  // RETAL_FAKE_DISPLAY_HARDWARE_H
