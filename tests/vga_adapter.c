// vga_adapter.c: A model of the EGA/VGA adapter for the test programs. See
// vga_adapter.h for what it is for.
//
// The write and read paths are a restatement of QEMU's VGA device model:
//
//   QEMU VGA Emulator.
//   Copyright (c) 2003 Fabrice Bellard
//
//   Permission is hereby granted, free of charge, to any person obtaining a
//   copy of this software and associated documentation files (the "Software"),
//   to deal in the Software without restriction, including without limitation
//   the rights to use, copy, modify, merge, publish, distribute, sublicense,
//   and/or sell copies of the Software, and to permit persons to whom the
//   Software is furnished to do so, subject to the following conditions:
//
//   The above copyright notice and this permission notice shall be included in
//   all copies or substantial portions of the Software.
//
//   THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
//   IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
//   FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL
//   THE AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
//   LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING
//   FROM, OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER
//   DEALINGS IN THE SOFTWARE.
//
// QEMU keeps the four planes in one 32-bit word for each address and works on
// all of them at once. Here each plane is an array of bytes, so that a test can
// look at one directly, and each step is done plane by plane. The order of the
// steps is QEMU's: rotate, choose between the byte and Set/Reset, combine with
// the latch, apply the Bit Mask, and enable planes by the Map Mask.
//
// Left out, because the port never uses them: chain-4 addressing, odd/even
// mode, word and doubleword addressing, the memory map and bank offset, and
// everything behind the attribute controller and the DAC.

#include "vga_adapter.h"

#include <stdio.h>
#include <string.h>

uint8_t __far VgaPlanes[VGA_PLANE_COUNT][VGA_PLANE_SIZE];

#define VGA_VIOLATION_CAPACITY 8

typedef struct VgaViolationRecord {
  uint8_t code;
  uint16_t offset;
  uint8_t detail;
  const char *label;
} VgaViolationRecord;

static uint8_t graphics[VGA_GC_COUNT];
static uint8_t sequencer[VGA_SEQ_COUNT];
static uint8_t latch[VGA_PLANE_COUNT];
static uint8_t graphics_index;
static uint8_t sequencer_index;
static uint8_t graphics_index_selected;
static uint8_t sequencer_index_selected;
static uint8_t latch_loaded;
static uint8_t checks_enabled;
static uint8_t status_toggle;
static uint8_t attribute_flip_flop;
static uint8_t attribute_index;

static VgaViolationRecord violations[VGA_VIOLATION_CAPACITY];
static uint16_t violation_count;

// Spreads one bit of a colour over the eight pixels of its plane.
static uint8_t Expand(uint8_t nibble, uint8_t plane) {
  return (uint8_t)(((nibble >> plane) & 1) != 0 ? 0xff : 0x00);
}

static uint8_t Rotate(uint8_t value, uint8_t count) {
  if (count == 0) {
    return value;
  }
  return (uint8_t)((value >> count) | (value << (8 - count)));
}

static void Record(uint8_t code, uint16_t offset, uint8_t detail,
                   const char *label) {
  VgaViolationRecord *record;

  if (violation_count >= VGA_VIOLATION_CAPACITY) {
    ++violation_count;
    return;
  }
  record = &violations[violation_count];
  record->code = code;
  record->offset = offset;
  record->detail = detail;
  record->label = label;
  ++violation_count;
}

void VgaReset(void) {
  _fmemset(VgaPlanes, 0, sizeof(VgaPlanes));
  memset(graphics, 0, sizeof(graphics));
  memset(sequencer, 0, sizeof(sequencer));
  memset(latch, 0, sizeof(latch));

  // The state that DisplayHwConfigureEgaVga leaves: write mode 0, read mode 1,
  // all planes written, the colour from Set/Reset, and all pixels in the mask.
  graphics[VGA_GC_ENABLE_SET_RESET] = 0x0f;
  graphics[VGA_GC_COLOR_COMPARE] = 0x05;
  graphics[VGA_GC_MODE] = 0x08;
  graphics[VGA_GC_MISCELLANEOUS] = 0x05;
  graphics[VGA_GC_BIT_MASK] = 0xff;
  sequencer[VGA_SEQ_MAP_MASK] = 0x0f;

  graphics_index = 0;
  sequencer_index = 0;
  graphics_index_selected = 0;
  sequencer_index_selected = 0;
  latch_loaded = 0;
  checks_enabled = 1;
  status_toggle = 0;
  attribute_flip_flop = 0;
  attribute_index = 0;
  violation_count = 0;
}

void VgaSetChecksEnabled(uint8_t enabled) {
  checks_enabled = enabled;
}

static void WriteGraphicsData(uint8_t value) {
  if (checks_enabled && !graphics_index_selected) {
    Record(kVgaViolationDataBeforeIndex, VGA_GRAPHICS_PORT + 1, value, NULL);
  }
  if (graphics_index < VGA_GC_COUNT) {
    graphics[graphics_index] = value;
  }
}

static void WriteSequencerData(uint8_t value) {
  if (checks_enabled && !sequencer_index_selected) {
    Record(kVgaViolationDataBeforeIndex, VGA_SEQUENCER_PORT + 1, value, NULL);
  }
  if (sequencer_index < VGA_SEQ_COUNT) {
    sequencer[sequencer_index] = value;
  }
}

void VgaPortWrite(uint16_t port, uint8_t value) {
  switch (port) {
    case VGA_GRAPHICS_PORT:
      graphics_index = value;
      graphics_index_selected = 1;
      break;
    case VGA_GRAPHICS_PORT + 1:
      WriteGraphicsData(value);
      break;
    case VGA_SEQUENCER_PORT:
      sequencer_index = value;
      sequencer_index_selected = 1;
      break;
    case VGA_SEQUENCER_PORT + 1:
      WriteSequencerData(value);
      break;
    case VGA_ATTRIBUTE_PORT:
      // Index and data go through the same port, in turns. The palette does not
      // change the planes, so only whose turn it is matters.
      if (attribute_flip_flop == 0) {
        attribute_index = value;
      }
      attribute_flip_flop = (uint8_t)(attribute_flip_flop ^ 1);
      break;
    default:
      // The other registers do not change what is in the planes.
      break;
  }
}

void VgaPortWriteWord(uint16_t port, uint16_t value) {
  VgaPortWrite(port, (uint8_t)value);
  VgaPortWrite((uint16_t)(port + 1), (uint8_t)(value >> 8));
}

uint8_t VgaPortRead(uint16_t port) {
  if (port == VGA_STATUS_PORT) {
    // As on the hardware, reading the status makes the attribute port expect an
    // index. Bit 3 changes with every read, so that a wait for the retrace
    // ends.
    attribute_flip_flop = 0;
    status_toggle = (uint8_t)(status_toggle ^ 8);
    return status_toggle;
  }
  if (port == VGA_GRAPHICS_PORT + 1 && graphics_index < VGA_GC_COUNT) {
    return graphics[graphics_index];
  }
  if (port == VGA_SEQUENCER_PORT + 1 && sequencer_index < VGA_SEQ_COUNT) {
    return sequencer[sequencer_index];
  }
  return 0;
}

uint8_t VgaGraphicsRegister(uint8_t index) {
  return index < VGA_GC_COUNT ? graphics[index] : 0;
}

uint8_t VgaSequencerRegister(uint8_t index) {
  return index < VGA_SEQ_COUNT ? sequencer[index] : 0;
}

uint8_t VgaGraphicsIndex(void) {
  return graphics_index;
}

uint8_t VgaSequencerIndex(void) {
  return sequencer_index;
}

uint8_t VgaMemRead(uint16_t offset) {
  uint8_t plane;
  uint8_t result;

  if (offset >= VGA_PLANE_SIZE) {
    return 0xff;
  }

  // Every read loads all four latches, in either read mode. The original reads
  // just for that before a masked write.
  for (plane = 0; plane < VGA_PLANE_COUNT; ++plane) {
    latch[plane] = VgaPlanes[plane][offset];
  }
  latch_loaded = 1;

  if ((graphics[VGA_GC_MODE] & 0x08) == 0) {
    // Read mode 0: the plane selected by Read Map Select.
    return VgaPlanes[graphics[VGA_GC_READ_MAP_SELECT] & 3][offset];
  }

  // Read mode 1: a bit is set where all the planes looked at match Color
  // Compare. If none is looked at, the read gives 0xff, and the masked writes
  // rely on that.
  result = 0xff;
  for (plane = 0; plane < VGA_PLANE_COUNT; ++plane) {
    if ((graphics[VGA_GC_COLOR_DONT_CARE] & (1u << plane)) != 0) {
      uint8_t expected = Expand(graphics[VGA_GC_COLOR_COMPARE], plane);

      result &= (uint8_t) ~(latch[plane] ^ expected);
    }
  }
  return result;
}

void VgaMemWrite(uint16_t offset, uint8_t value) {
  uint8_t write_mode;
  uint8_t function;
  uint8_t bit_mask;
  uint8_t rotated;
  uint8_t map_mask;
  uint8_t plane;
  uint8_t consults_latch;

  if (offset >= VGA_PLANE_SIZE) {
    return;
  }

  write_mode = (uint8_t)(graphics[VGA_GC_MODE] & 3);
  function = (uint8_t)((graphics[VGA_GC_DATA_ROTATE] >> 3) & 3);
  bit_mask = graphics[VGA_GC_BIT_MASK];
  rotated = Rotate(value, (uint8_t)(graphics[VGA_GC_DATA_ROTATE] & 7));
  map_mask = (uint8_t)(sequencer[VGA_SEQ_MAP_MASK] & 0x0f);

  if (write_mode == 3) {
    // Write mode 3: the byte narrows the mask, and the colour is always
    // Set/Reset.
    bit_mask = (uint8_t)(bit_mask & rotated);
  }

  consults_latch =
      (uint8_t)(write_mode == 1 || function != 0 || bit_mask != 0xff);

  if (checks_enabled) {
    if (map_mask == 0) {
      Record(kVgaViolationNoPlanesEnabled, offset, value, NULL);
    }
    if (consults_latch && !latch_loaded) {
      Record(kVgaViolationUnloadedLatch, offset, value, NULL);
    }
  }

  for (plane = 0; plane < VGA_PLANE_COUNT; ++plane) {
    uint8_t source;

    if ((map_mask & (1u << plane)) == 0) {
      continue;
    }

    switch (write_mode) {
      case 1:
        // The latch goes straight to memory. Only the Map Mask counts.
        VgaPlanes[plane][offset] = latch[plane];
        continue;
      case 2:
        source = Expand((uint8_t)(value & 0x0f), plane);
        break;
      case 3:
        source = Expand(graphics[VGA_GC_SET_RESET], plane);
        break;
      default:
        source = (graphics[VGA_GC_ENABLE_SET_RESET] & (1u << plane)) != 0
                     ? Expand(graphics[VGA_GC_SET_RESET], plane)
                     : rotated;
        break;
    }

    switch (function) {
      case 1:
        source = (uint8_t)(source & latch[plane]);
        break;
      case 2:
        source = (uint8_t)(source | latch[plane]);
        break;
      case 3:
        source = (uint8_t)(source ^ latch[plane]);
        break;
      default:
        break;
    }

    VgaPlanes[plane][offset] =
        (uint8_t)((source & bit_mask) | (latch[plane] & (uint8_t)~bit_mask));
  }
}

uint8_t VgaPixel(uint16_t x, uint16_t y) {
  uint16_t offset = (uint16_t)(y * VGA_ROW_BYTES + x / 8);
  uint8_t mask = (uint8_t)(0x80u >> (x & 7));
  uint8_t color = 0;
  uint8_t plane;

  if (offset >= VGA_PLANE_SIZE) {
    return 0;
  }
  for (plane = 0; plane < VGA_PLANE_COUNT; ++plane) {
    if ((VgaPlanes[plane][offset] & mask) != 0) {
      color |= (uint8_t)(1u << plane);
    }
  }
  return color;
}

void VgaCheckIdle(const char *label) {
  if (!checks_enabled) {
    return;
  }
  if (graphics[VGA_GC_BIT_MASK] != VGA_IDLE_BIT_MASK) {
    Record(kVgaViolationBitMaskLeftPartial, 0, graphics[VGA_GC_BIT_MASK],
           label);
  }
  if ((graphics[VGA_GC_MODE] & 3) != 0) {
    Record(kVgaViolationWriteModeLeftSet, 0, graphics[VGA_GC_MODE], label);
  }
  if ((sequencer[VGA_SEQ_MAP_MASK] & 0x0f) != VGA_IDLE_MAP_MASK) {
    Record(kVgaViolationMapMaskLeftNarrow, 0, sequencer[VGA_SEQ_MAP_MASK],
           label);
  }
  if (graphics[VGA_GC_ENABLE_SET_RESET] != VGA_IDLE_ENABLE_SET_RESET) {
    Record(kVgaViolationSetResetLeftDisabled, 0,
           graphics[VGA_GC_ENABLE_SET_RESET], label);
  }
  if (graphics[VGA_GC_DATA_ROTATE] != 0) {
    Record(kVgaViolationDataRotateLeftSet, 0, graphics[VGA_GC_DATA_ROTATE],
           label);
  }
}

uint16_t VgaViolationCount(void) {
  return violation_count;
}

void VgaClearViolations(void) {
  violation_count = 0;
}

const char *VgaViolationText(uint16_t index) {
  static char text[120];
  const VgaViolationRecord *record;
  const char *label;

  if (index >= violation_count || index >= VGA_VIOLATION_CAPACITY) {
    return NULL;
  }
  record = &violations[index];
  label = record->label != NULL ? record->label : "";

  switch (record->code) {
    case kVgaViolationUnloadedLatch:
      sprintf(text,
              "write at 0x%04x consults the latches before any read loaded "
              "them",
              record->offset);
      break;
    case kVgaViolationNoPlanesEnabled:
      sprintf(text, "write at 0x%04x discarded: Map Mask enables no plane",
              record->offset);
      break;
    case kVgaViolationDataBeforeIndex:
      sprintf(text,
              "data 0x%02x written to port 0x%04x before an index was "
              "selected",
              record->detail, record->offset);
      break;
    case kVgaViolationBitMaskLeftPartial:
      sprintf(text, "%s left Bit Mask at 0x%02x, expected 0xff", label,
              record->detail);
      break;
    case kVgaViolationWriteModeLeftSet:
      sprintf(text, "%s left GC Mode at 0x%02x, expected write mode 0", label,
              record->detail);
      break;
    case kVgaViolationMapMaskLeftNarrow:
      sprintf(text, "%s left Map Mask at 0x%02x, expected 0x0f", label,
              record->detail);
      break;
    case kVgaViolationSetResetLeftDisabled:
      sprintf(text, "%s left Enable Set/Reset at 0x%02x, expected 0x0f", label,
              record->detail);
      break;
    case kVgaViolationDataRotateLeftSet:
      sprintf(text, "%s left Data Rotate/Function at 0x%02x, expected 0x00",
              label, record->detail);
      break;
    default:
      sprintf(text, "unknown violation %u", (unsigned)record->code);
      break;
  }
  return text;
}
