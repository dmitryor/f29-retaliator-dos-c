// region_fixture.c: Gives the menu and title tests the game's memory regions.
// See region_fixture.h.

#include "region_fixture.h"

#include <dos.h>
#include <string.h>

#include "m_segments.h"

// From DOS and not from the heap, because the heap cannot give a whole 64 KiB:
// it needs room for a header in the same segment. A block from DOS also starts
// at a paragraph already.
static uint8_t __far *Region(uint32_t bytes) {
  unsigned segment;
  uint8_t __far *region;
  uint32_t offset;

  if (_dos_allocmem((unsigned)((bytes + 15) >> 4), &segment) != 0) {
    return 0;
  }
  region = MK_FP(segment, 0);
  // The menu reads some regions before it writes them, and DOS leaves in them
  // what the last program had there. So they are cleared, in two halves because
  // one _fmemset cannot take 64 KiB.
  for (offset = 0; offset < bytes; offset += 0x8000) {
    uint16_t chunk =
        (uint16_t)(bytes - offset < 0x8000 ? bytes - offset : 0x8000);

    _fmemset(region + offset, 0, chunk);
  }
  return region;
}

uint8_t RegionFixtureBind(void) {
  SegmentBindings bindings;

  bindings.seg2 = Region(kSeg2Bytes);
  bindings.seg3 = Region(kSeg3Bytes);
  bindings.seg4 = Region(kSeg4Bytes);
  bindings.seg5 = Region(kSeg5Bytes);
  bindings.seg6 = Region(kSeg6Bytes);
  bindings.seg7 = Region(kSeg7Bytes);
  bindings.seg8 = Region(kSeg8Bytes);
  bindings.scratch = Region(kScratchBytes);
  if (bindings.seg2 == 0 || bindings.seg3 == 0 || bindings.seg4 == 0 ||
      bindings.seg5 == 0 || bindings.seg6 == 0 || bindings.seg7 == 0 ||
      bindings.seg8 == 0 || bindings.scratch == 0) {
    return 0;
  }
  BindSegments(&bindings);
  return 1;
}
