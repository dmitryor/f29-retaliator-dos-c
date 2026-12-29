// vga_adapter.h: A model of the EGA/VGA adapter for the test programs, for the
// 16-colour modes that the game uses.
//
// The tests draw into it through ports and memory, just as the program does on
// a machine. A routine that sets the wrong register, sets them in the wrong
// order, or leaves something behind for the next one therefore shows up as
// wrong pixels.
//
// Derived from QEMU's VGA device (hw/display/vga.c, Copyright (c) 2003 Fabrice
// Bellard, MIT licence, see the notice in vga_adapter.c). vga_adapter.c says
// what was left out.

#ifndef RETAL_VGA_ADAPTER_H
#define RETAL_VGA_ADAPTER_H

#include <stdint.h>

#define VGA_PLANE_COUNT 4
// One page of 320x200, with the ramp of colours for mixed fills at 0x1fb0.
#define VGA_PLANE_SIZE 0x1fd0
#define VGA_ROW_BYTES 40

#define VGA_SEQUENCER_PORT 0x03c4
#define VGA_GRAPHICS_PORT 0x03ce
#define VGA_CRTC_PORT 0x03d4
#define VGA_ATTRIBUTE_PORT 0x03c0
#define VGA_DAC_WRITE_INDEX_PORT 0x03c8
#define VGA_DAC_DATA_PORT 0x03c9
#define VGA_STATUS_PORT 0x03da

// Graphics Controller indices, named as in the IBM VGA reference.
#define VGA_GC_SET_RESET 0
#define VGA_GC_ENABLE_SET_RESET 1
#define VGA_GC_COLOR_COMPARE 2
#define VGA_GC_DATA_ROTATE 3
#define VGA_GC_READ_MAP_SELECT 4
#define VGA_GC_MODE 5
#define VGA_GC_MISCELLANEOUS 6
#define VGA_GC_COLOR_DONT_CARE 7
#define VGA_GC_BIT_MASK 8
#define VGA_GC_COUNT 9

#define VGA_SEQ_MAP_MASK 2
#define VGA_SEQ_COUNT 5

// What a drawing routine finds and has to leave, as DisplayHwConfigureEgaVga
// (i_video.c) sets it up.
#define VGA_IDLE_BIT_MASK 0xff
#define VGA_IDLE_MAP_MASK 0x0f
#define VGA_IDLE_ENABLE_SET_RESET 0x0f

typedef enum VgaViolation {
  kVgaViolationNone = 0,
  // A write used the latches before any read had loaded them.
  kVgaViolationUnloadedLatch,
  // A write with no plane enabled, which does nothing. Most likely the choice
  // of planes was forgotten.
  kVgaViolationNoPlanesEnabled,
  // A value was written before an index was selected, so it went to whatever
  // register was selected by chance.
  kVgaViolationDataBeforeIndex,
  // What VgaCheckIdle reports: something left behind.
  kVgaViolationBitMaskLeftPartial,
  kVgaViolationWriteModeLeftSet,
  kVgaViolationMapMaskLeftNarrow,
  kVgaViolationSetResetLeftDisabled,
  kVgaViolationDataRotateLeftSet
} VgaViolation;

// Far, because at 32 KiB they would leave too little near memory for the game's
// own data.
extern uint8_t __far VgaPlanes[VGA_PLANE_COUNT][VGA_PLANE_SIZE];

// Clears the planes and the reports, and sets the registers as after a mode
// change.
void VgaReset(void);

// Ports. The word form writes an index and its value at once, as `outpw(port,
// index | value << 8)` does.
void VgaPortWrite(uint16_t port, uint8_t value);
void VgaPortWriteWord(uint16_t port, uint16_t value);
uint8_t VgaPortRead(uint16_t port);

// Display memory. A read loads the latches in either read mode.
void VgaMemWrite(uint16_t offset, uint8_t value);
uint8_t VgaMemRead(uint16_t offset);

// The colour of a pixel, 0 to 15, before the palette.
uint8_t VgaPixel(uint16_t x, uint16_t y);

// The registers, for tests that check them directly.
uint8_t VgaGraphicsRegister(uint8_t index);
uint8_t VgaSequencerRegister(uint8_t index);
uint8_t VgaGraphicsIndex(void);
uint8_t VgaSequencerIndex(void);

// Switches the reports of mistakes off and on, for tests that make some on
// purpose. They are on after a reset.
void VgaSetChecksEnabled(uint8_t enabled);

// Reports what a drawing routine that has just finished left behind. Only the
// pointer to `label` is kept, so pass a string literal.
void VgaCheckIdle(const char *label);

uint16_t VgaViolationCount(void);
// The text of report `index`, or NULL if there is none. It is valid until the
// next call.
const char *VgaViolationText(uint16_t index);
void VgaClearViolations(void);

#endif  // RETAL_VGA_ADAPTER_H
