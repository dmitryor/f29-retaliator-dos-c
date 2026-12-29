// golden_canvas.h: Compares part of the screen with a picture made of
// characters.
//
// A mistake in drawing has a shape: a row that is too wide, or an end on the
// wrong side of a byte. "Pixel (12,10) was 0, expected 15" does not show that
// shape. Here a test gives the whole picture, and a mismatch is printed as
// three pictures, the expected one, the actual one and the difference.
//
// Each character is one pixel:
//
//   '.'       colour 0
//   '0'-'9'   the colour as a hexadecimal digit,
//   'a'-'f'   in upper or lower case
//   '?'       any colour, where the test does not care
//
// The rows are strings of equal length, with NULL at the end:
//
//   static const char *const kExpected[] = {
//     "....FFFF....",
//     "...F....F...",
//     NULL
//   };
//   CHECK_CANVAS("PlanarLine diagonal", 8, 4, kExpected);
//
// GoldenCanvasDump prints a region in the same way. Compare its output with the
// assembly before using it as the expected picture.

#ifndef RETAL_GOLDEN_CANVAS_H
#define RETAL_GOLDEN_CANVAS_H

#include <stdint.h>

#define GOLDEN_CANVAS_MAX_WIDTH 128

// Returns 1 if the region matches, and 0 if not. A mismatch is printed under
// the name `label`.
int GoldenCanvasCheck(const char *label, uint16_t origin_x, uint16_t origin_y,
                      const char *const *expected);

// Prints `width` x `height` pixels from (origin_x, origin_y) on, as
// GoldenCanvasCheck takes them.
void GoldenCanvasDump(const char *label, uint16_t origin_x, uint16_t origin_y,
                      uint16_t width, uint16_t height);

#endif  // RETAL_GOLDEN_CANVAS_H
