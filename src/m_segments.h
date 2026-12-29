// m_segments.h: The regions. Ordinary variables share one segment of 64 KiB,
// which is far too small for the game's pictures and models. They are in
// eight more areas of memory, the regions, which DOS provides together with
// the program:
//
//   Seg2      models; before a flight, pictures of the title and the menus
//   Seg3      the objects of a flight and working space of the renderer;
//             before a flight, full-screen pictures
//   Seg4      art of the instrument panels and the cockpit displays; the
//             page frame of the menus
//   Seg5      fonts and lettering
//   Seg6      cockpit and weapon sprites
//   Seg7      maps of the theatre
//   Seg8      the sound driver
//   CSCRATCH  the packed bytes of a file while it is loaded, and the pilot
//             log while it is read
//
// A pointer into a region is 16 bits, an offset, and the region's segment is
// part of its type (`__based`). This header has the segment and the size of
// each region, and a function for each that makes a far pointer.
// doc/game/memory.md says what is in a region when, doc/port/memory-model.md
// how the linker places the regions, and doc/port/pointer-kinds.md which kind
// of pointer to use.
#ifndef RETAL_M_SEGMENTS_H
#define RETAL_M_SEGMENTS_H

#include <dos.h>
#include <stdint.h>

// RETAL_SEGn_SEGMENT and RETAL_SCRATCH_SEGMENT go inside `__based(...)`. In
// the game each is the name of a segment. The tests
// (RETAL_TEST_DYNAMIC_SEGMENTS) have no regions of their own, so there each
// is a variable with the segment of some memory that the test has allocated.
// Declare pointers the same way for both.
//
// Offset 0 is the first byte of a region and in use. A based pointer that
// points nowhere is _NULLOFF (0xffff), never 0.
#if defined(RETAL_TEST_DYNAMIC_SEGMENTS)

extern __segment g_seg2_segment;
extern __segment g_seg3_segment;
extern __segment g_seg4_segment;
extern __segment g_seg5_segment;
extern __segment g_seg6_segment;
extern __segment g_seg7_segment;
extern __segment g_seg8_segment;
extern __segment g_scratch_segment;

#define RETAL_SEG2_SEGMENT g_seg2_segment
#define RETAL_SEG3_SEGMENT g_seg3_segment
#define RETAL_SEG4_SEGMENT g_seg4_segment
#define RETAL_SEG5_SEGMENT g_seg5_segment
#define RETAL_SEG6_SEGMENT g_seg6_segment
#define RETAL_SEG7_SEGMENT g_seg7_segment
#define RETAL_SEG8_SEGMENT g_seg8_segment
#define RETAL_SCRATCH_SEGMENT g_scratch_segment

// The memory that a test provides for each region, or null.
typedef struct SegmentBindings {
  uint8_t __far *seg2;
  uint8_t __far *seg3;
  uint8_t __far *seg4;
  uint8_t __far *seg5;
  uint8_t __far *seg6;
  uint8_t __far *seg7;
  uint8_t __far *seg8;
  uint8_t __far *scratch;
} SegmentBindings;

enum {
  // Allocate this much more than a region's size, for AlignParagraph.
  kSegmentBindAlignBytes = 16
};

// Returns the first address from `pointer` on that has offset 0, as every
// region must start at offset 0 of its segment. Bind that address, but free
// the one that was allocated.
static __inline uint8_t __far *AlignParagraph(uint8_t __far *pointer) {
  uint32_t linear = ((uint32_t)FP_SEG(pointer) << 4) + FP_OFF(pointer);

  return (uint8_t __far *)MK_FP((uint16_t)((linear + 15) >> 4), 0);
}

// Makes `region` one of the regions and leaves the others alone.
static __inline void BindOneSegment(__segment *slot, uint8_t __far *region) {
  *slot = FP_SEG(region);
}

// Sets all regions at once. One that is null in `bindings` is then without
// memory and must not be used.
static __inline void BindSegments(const SegmentBindings *bindings) {
  BindOneSegment(&g_seg2_segment, bindings->seg2);
  BindOneSegment(&g_seg3_segment, bindings->seg3);
  BindOneSegment(&g_seg4_segment, bindings->seg4);
  BindOneSegment(&g_seg5_segment, bindings->seg5);
  BindOneSegment(&g_seg6_segment, bindings->seg6);
  BindOneSegment(&g_seg7_segment, bindings->seg7);
  BindOneSegment(&g_seg8_segment, bindings->seg8);
  BindOneSegment(&g_scratch_segment, bindings->scratch);
}

#else

#define RETAL_SEG2_SEGMENT __segname("SEG2")
#define RETAL_SEG3_SEGMENT __segname("SEG3")
#define RETAL_SEG4_SEGMENT __segname("SEG4")
#define RETAL_SEG5_SEGMENT __segname("SEG5")
#define RETAL_SEG6_SEGMENT __segname("SEG6")
#define RETAL_SEG7_SEGMENT __segname("SEG7")
#define RETAL_SEG8_SEGMENT __segname("SEG8")
#define RETAL_SCRATCH_SEGMENT __segname("CSCRATCH")

#endif

enum {
  // The sizes of the regions in bytes. src/i_arena.asm reserves the memory and
  // names the other places that have to change with a size.
  // The order of the regions is in tools/dos_arena.lnk.
  kSeg2Bytes = 0x10000UL,
  kSeg3Bytes = 0x10000UL,
  kSeg4Bytes = 0xf780,
  kSeg5Bytes = 0x2ee0,
  kSeg6Bytes = 0x9240,
  kSeg7Bytes = 0x8c80,
  kSeg8Bytes = 0x1ea0,
  kScratchBytes = 0x10000UL,

  // Where the list of what stands where in the theatre is loaded in Seg3. It
  // is needed only until the flight has started.
  kTheatreInstanceStreamBufferOffset = 0xea20
};

// Defines `function_name(offset)`, which returns a far pointer to `offset` in
// a region. The return statement does the conversion. Do not write a cast
// there: a cast from a based to a far pointer takes the segment from DS
// instead of the region.
#define DEFINE_DOS_ARENA_VIEW(function_name, segment_base)        \
  typedef uint8_t __based(segment_base) * function_name##Ptr;     \
  static __inline uint8_t __far *function_name(uint16_t offset) { \
    function_name##Ptr pointer = (function_name##Ptr)offset;      \
    return pointer;                                               \
  }

DEFINE_DOS_ARENA_VIEW(Seg2Far, RETAL_SEG2_SEGMENT)
DEFINE_DOS_ARENA_VIEW(Seg3Far, RETAL_SEG3_SEGMENT)
DEFINE_DOS_ARENA_VIEW(Seg4Far, RETAL_SEG4_SEGMENT)
DEFINE_DOS_ARENA_VIEW(Seg5Far, RETAL_SEG5_SEGMENT)
DEFINE_DOS_ARENA_VIEW(Seg6Far, RETAL_SEG6_SEGMENT)
DEFINE_DOS_ARENA_VIEW(Seg7Far, RETAL_SEG7_SEGMENT)
DEFINE_DOS_ARENA_VIEW(Seg8Far, RETAL_SEG8_SEGMENT)
DEFINE_DOS_ARENA_VIEW(ScratchFar, RETAL_SCRATCH_SEGMENT)

#undef DEFINE_DOS_ARENA_VIEW

#endif  // RETAL_M_SEGMENTS_H
