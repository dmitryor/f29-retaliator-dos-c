// resource_test.c: Unpacking the game's data (resource.c): runs of equal bytes,
// the order of the colour planes, and the tables that say where each resource
// is.
//
// Expected values come from the original's instructions and tables in
// system.inc. No file is read.

#include "resource.h"

#include <malloc.h>
#include <stdio.h>
#include <string.h>

#include "m_segments.h"
#include "i_dos.h"

static unsigned failures;

// Only a load uses this memory, and nothing is loaded here.
__segment g_scratch_segment;

#define CHECK(condition)                                                \
  do {                                                                  \
    if (!(condition)) {                                                 \
      printf("resource test failure at line %u\n", (unsigned)__LINE__); \
      ++failures;                                                       \
    }                                                                   \
  } while (0)

// Runs of equal bytes come out in the right length. A run is two longer than
// its count. A count with its top bit set repeats the last byte, and a count of
// 0 stands for the marker 0x26 itself. Conformance oracle: DecodeStream
// (d409..d439).
static void CheckRleInstructionOrder(void) {
  static const uint8_t encoded[] = {
      'A', 0x26, 0x01, 0x55, 0x26, 0x82, 0x26, 0x00};
  static const uint8_t expected[] = {
      'A', 0x55, 0x55, 0x55, 0x55, 0x55, 0x55, 0x55, 0x26};
  uint8_t decoded[sizeof(expected)];
  uint16_t decoded_length;

  DecodeResourceRuns(encoded, sizeof(encoded), decoded, &decoded_length);
  CHECK(decoded_length == sizeof(expected));
  CHECK(memcmp(decoded, expected, sizeof(expected)) == 0);
}

// In every eight bytes of a picture the last four are turned round, for the way
// VGA pictures are drawn. Conformance oracle: DecodePlanesForBlit (d448,
// d4d9..d4ef).
static void CheckVgaFourPlaneOrder(void) {
  static const uint8_t expected[16] = {
      0, 1, 2, 3, 7, 6, 5, 4, 8, 9, 10, 11, 15, 14, 13, 12};
  uint8_t bytes[16];
  uint16_t result_length;
  uint8_t index;

  for (index = 0; index < sizeof(bytes); ++index) {
    bytes[index] = index;
  }
  ResourceDecodeDispatch(1, bytes, 0, sizeof(bytes), &result_length);
  CHECK(result_length == sizeof(bytes));
  CHECK(memcmp(bytes, expected, sizeof(expected)) == 0);
}

// Cockpit sprites grow by a quarter: each group of four plane bytes gets a mask
// in front, which leaves out the pixels of colour 3. The place grows too, so a
// sprite loaded at an offset ends up at five quarters of that offset.
// Conformance oracle: DecodeSpriteMask (d4f2..d523).
static void CheckExpandingDecodeAnchor(void) {
  uint8_t segment[32];
  uint16_t image_end;
  uint8_t index;

  for (index = 0; index < sizeof(segment); ++index) {
    segment[index] = index;
  }
  // Eight bytes at offset 8 are two groups. They go to 10 (8 * 5 / 4) and end
  // at 20.
  ResourceDecodeDispatch(5, segment, 8, 8, &image_end);
  CHECK(image_end == 20);
  CHECK(segment[10] == (uint8_t)(~(8 & 9) | 10 | 11));
  CHECK(segment[11] == 8);
  CHECK(segment[14] == 11);
  CHECK(segment[15] == (uint8_t)(~(12 & 13) | 14 | 15));
  CHECK(segment[16] == 12);
  CHECK(segment[19] == 15);
  // The bytes just before and after are not touched.
  CHECK(segment[9] == 9);
  CHECK(segment[20] == 20);
}

// Two resources are found in the right file, at the right place and with the
// right length, one from each of the two tables. Conformance oracle:
// GetResourceDescriptor (d2f0..d310) and ResourceLocatorsBank0/1.
static void CheckDescriptorBanks(void) {
  ResourceDescriptor descriptor;

  GetResourceDescriptor(0x0001, &descriptor);
  CHECK(descriptor.file_id == 0);
  CHECK(descriptor.file_offset == 0x001be2UL);
  CHECK(descriptor.stored_length == 0x5314);
  CHECK(descriptor.decode_method == 1);

  GetResourceDescriptor(0x0200, &descriptor);
  CHECK(descriptor.file_id == 1);
  CHECK(descriptor.file_offset == 0);
  CHECK(descriptor.stored_length == 0x442c);
  CHECK(descriptor.decode_method == 6);
}

// A theatre's map fills 0x8c80 bytes, four parts of 0x2000, 0x2880, 0x0800 and
// 0x3c00. Conformance oracle: DecodeTheatreMap (d525..d53c).
static void CheckMultiPlaneExtent(void) {
  uint8_t __far *segment = _fmalloc(0x8c80);
  uint16_t image_end;

  CHECK(segment != 0);
  if (segment == 0) {
    return;
  }
  ResourceDecodeDispatch(6, segment, 0, 0x442c, &image_end);
  CHECK(image_end == 0x8c80);
  _ffree(segment);
}

// Only here so that the program links. How the port handles errors in reading
// is its own affair, and is not checked.
void FloppyMotorOff(void) {
}

uint8_t ResourceIoRead(uint8_t file_id, uint32_t offset, uint8_t __far *buffer,
                       uint16_t length) {
  (void)file_id;
  (void)offset;
  (void)buffer;
  (void)length;
  return 1;
}

// No memory for the resource cache, so a load would always read the file.
uint16_t DosOwnedParagraphsFrom(uint16_t segment) {
  (void)segment;
  return 0;
}

int main(void) {
  CheckRleInstructionOrder();
  CheckVgaFourPlaneOrder();
  CheckExpandingDecodeAnchor();
  CheckDescriptorBanks();
  CheckMultiPlaneExtent();

  if (failures != 0) {
    printf("retal-c resource tests: %u failure(s)\n", failures);
    return 1;
  }
  puts("retal-c resource tests passed");
  return 0;
}
