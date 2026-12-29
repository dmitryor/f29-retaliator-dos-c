// golden_canvas.c: Compares part of the screen with a picture made of
// characters. See golden_canvas.h.

#include "golden_canvas.h"

#include <stdio.h>
#include <string.h>

#include "vga_adapter.h"

#define GOLDEN_WILDCARD 0xff

static const char kDigits[] = "0123456789ABCDEF";

// The colour of a character, GOLDEN_WILDCARD for '?', or 0xfe for one that
// means nothing.
static uint8_t DecodeCharacter(char value) {
  if (value == '.') {
    return 0;
  }
  if (value == '?') {
    return GOLDEN_WILDCARD;
  }
  if (value >= '0' && value <= '9') {
    return (uint8_t)(value - '0');
  }
  if (value >= 'a' && value <= 'f') {
    return (uint8_t)(value - 'a' + 10);
  }
  if (value >= 'A' && value <= 'F') {
    return (uint8_t)(value - 'A' + 10);
  }
  return 0xfe;
}

static char EncodeColor(uint8_t color) {
  if (color == 0) {
    return '.';
  }
  return kDigits[color & 0x0f];
}

static uint16_t RowCount(const char *const *expected) {
  uint16_t count = 0;

  while (expected[count] != NULL) {
    ++count;
  }
  return count;
}

static void CaptureRow(char *destination, uint16_t origin_x, uint16_t y,
                       uint16_t width) {
  uint16_t column;

  for (column = 0; column < width; ++column) {
    destination[column] =
        EncodeColor(VgaPixel((uint16_t)(origin_x + column), y));
  }
  destination[width] = '\0';
}

void GoldenCanvasDump(const char *label, uint16_t origin_x, uint16_t origin_y,
                      uint16_t width, uint16_t height) {
  char actual[GOLDEN_CANVAS_MAX_WIDTH + 1];
  uint16_t row;

  if (width > GOLDEN_CANVAS_MAX_WIDTH) {
    width = GOLDEN_CANVAS_MAX_WIDTH;
  }
  printf("golden canvas %s at (%u,%u) %ux%u\n", label, (unsigned)origin_x,
         (unsigned)origin_y, (unsigned)width, (unsigned)height);
  for (row = 0; row < height; ++row) {
    CaptureRow(actual, origin_x, (uint16_t)(origin_y + row), width);
    printf("  \"%s\"\n", actual);
  }
}

int GoldenCanvasCheck(const char *label, uint16_t origin_x, uint16_t origin_y,
                      const char *const *expected) {
  char actual[GOLDEN_CANVAS_MAX_WIDTH + 1];
  char difference[GOLDEN_CANVAS_MAX_WIDTH + 1];
  uint16_t height = RowCount(expected);
  uint16_t width;
  uint16_t row;
  uint16_t column;
  int matched = 1;

  if (height == 0) {
    printf("golden canvas %s: no rows given\n", label);
    return 0;
  }
  width = (uint16_t)strlen(expected[0]);
  if (width == 0 || width > GOLDEN_CANVAS_MAX_WIDTH) {
    printf("golden canvas %s: row width %u is out of range\n", label,
           (unsigned)width);
    return 0;
  }

  for (row = 0; row < height; ++row) {
    if (strlen(expected[row]) != width) {
      printf("golden canvas %s: row %u is %u wide, expected %u\n", label,
             (unsigned)row, (unsigned)strlen(expected[row]), (unsigned)width);
      return 0;
    }
    for (column = 0; column < width; ++column) {
      uint8_t wanted = DecodeCharacter(expected[row][column]);
      uint8_t found =
          VgaPixel((uint16_t)(origin_x + column), (uint16_t)(origin_y + row));

      if (wanted == 0xfe) {
        printf(
            "golden canvas %s: row %u column %u has unknown character "
            "'%c'\n",
            label, (unsigned)row, (unsigned)column, expected[row][column]);
        return 0;
      }
      if (wanted != GOLDEN_WILDCARD && wanted != found) {
        matched = 0;
      }
    }
  }

  if (matched) {
    return 1;
  }

  printf("golden canvas mismatch: %s at (%u,%u) %ux%u\n", label,
         (unsigned)origin_x, (unsigned)origin_y, (unsigned)width,
         (unsigned)height);
  printf("  expected:\n");
  for (row = 0; row < height; ++row) {
    printf("   %3u %s\n", (unsigned)(origin_y + row), expected[row]);
  }
  printf("  actual:\n");
  for (row = 0; row < height; ++row) {
    CaptureRow(actual, origin_x, (uint16_t)(origin_y + row), width);
    printf("   %3u %s\n", (unsigned)(origin_y + row), actual);
  }
  printf("  difference (X marks a differing pixel):\n");
  for (row = 0; row < height; ++row) {
    CaptureRow(actual, origin_x, (uint16_t)(origin_y + row), width);
    for (column = 0; column < width; ++column) {
      uint8_t wanted = DecodeCharacter(expected[row][column]);
      uint8_t found =
          VgaPixel((uint16_t)(origin_x + column), (uint16_t)(origin_y + row));

      if (wanted == GOLDEN_WILDCARD || wanted == found) {
        difference[column] = '.';
      } else {
        difference[column] = 'X';
      }
    }
    difference[width] = '\0';
    printf("   %3u %s\n", (unsigned)(origin_y + row), difference);
  }
  return 0;
}
