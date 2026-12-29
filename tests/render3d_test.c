// render3d_test.c: Drawing in 3D (r_render3d.c, r_planar.c): lines, circles and
// filled polygons pixel by pixel, the choice between a model's detailed and
// simple versions, and models projected, clipped and drawn.
//
// Pictures and pixel counts marked golden were recorded while the original
// program ran. The other expected values follow from its instructions, in
// render3d.inc unless said otherwise.

#include "r_render3d.h"

#include <stdio.h>
#include <string.h>

#include "m_math.h"
#include "m_value.h"
#include "fake_display_hardware.h"
#include "golden_canvas.h"
#include "r_local.h"
#include "v_video.h"
#include "i_irq.h"
#include "i_video.h"
#include "s_entity.h"
#include "s_objects.h"

static unsigned failures;
// Only models are drawn here, so no scene is ever loaded.

#define CHECK(condition)                                                \
  do {                                                                  \
    if (!(condition)) {                                                 \
      printf("render3d test failure at line %u\n", (unsigned)__LINE__); \
      ++failures;                                                       \
    }                                                                   \
  } while (0)

// The head of a model, with the distances at which it changes to a simpler
// version.
static void InitializeDescriptor(uint8_t *geometry) {
  unsigned index;

  memset(geometry, 0, 128);
  StoreLe16(geometry, 0x7fff);
  StoreLe16(geometry + 3, 0x7fff);
  for (index = 0; index < kModelLodCount; ++index) {
    StoreLe16(geometry + 6 + index * 4, (uint16_t)(100 - index * 20));
    StoreLe16(geometry + 8 + index * 4, (uint16_t)(0x24 - (6 + index * 4)));
  }
}

// Compares part of the screen with a picture (see golden_canvas.h).
#define CHECK_CANVAS(label, x, y, rows) \
  CHECK(GoldenCanvasCheck(label, x, y, rows))

static uint16_t CountPolygonPixels(void) {
  uint16_t count = 0;
  uint16_t x;
  uint16_t y;

  for (y = 0; y < 112; ++y) {
    for (x = 0; x < 320; ++x) {
      if (FakeDisplayPixel(x, y) == 0x0f) {
        ++count;
      }
    }
  }
  return count;
}

// Steep lines, down, up and straight, have the original's steps, and leave the
// pixels around them alone. A usual line routine would put some of the steps
// elsewhere. Conformance oracle: DrawLine (plot.inc 0a21..0a71).
static void CheckOriginalSteepLines(void) {
  static const char *const kSteepDown[] = {
    ".........",
    "..C......",
    "..C......",
    ".7.C.....",
    "...C.....",
    "...C.....",
    "....C....",
    "....C....",
    ".....C...",
    ".....C...",
    ".....C...",
    ".........",
    ".........",
    NULL
  };
  static const char *const kSteepUp[] = {
    ".........",
    "..C..5...",
    "..C..5...",
    ".7.C.5...",
    "...C5....",
    "...C5....",
    "...5C....",
    "...5C....",
    "...5.C...",
    "..5..C...",
    "..5..C...",
    ".........",
    ".........",
    NULL
  };
  static const char *const kVertical[] = {
    ".........",
    "..C..59..",
    "..C..59..",
    ".7.C.59..",
    "...C5.9..",
    "...C5.9..",
    "...5C....",
    "...5C....",
    "...5.C...",
    "..5..C...",
    "..5..C...",
    ".........",
    ".........",
    NULL
  };
  PlanarPoint a;
  PlanarPoint b;

  SetupVideoAndBuildScanlineTable(kVideoModeVga);
  FakeDisplayReset();
  PlanarBegin(319, 112);
  DrawPixel(5, 4, 7);
  DrawPixel(7, 4, 3);
  a.x = 6;
  a.y = 2;
  b.x = 9;
  b.y = 12;
  DisplayHwSetFillColor(0x0c);
  PlanarDrawClippedLine(a, b);
  // Two rows for each column, then three once the remainder is used up. The 7
  // next to the line was there before.
  CHECK_CANVAS("steep line, downwards", 4, 1, kSteepDown);

  a.x = 6;
  a.y = 12;
  b.x = 9;
  b.y = 2;
  DisplayHwSetFillColor(5);
  PlanarDrawClippedLine(a, b);
  // The line upwards crosses the first and covers it where they meet.
  CHECK_CANVAS("steep line, upwards", 4, 1, kSteepUp);

  a.x = 10;
  a.y = 2;
  b.x = 10;
  b.y = 7;
  DisplayHwSetFillColor(9);
  PlanarDrawClippedLine(a, b);
  // A vertical line stops one row short of its end.
  CHECK_CANVAS("vertical run", 4, 1, kVertical);
}

// A filled circle has the original's odd shape. Golden coverage from the
// original's DrawFilledCircle (plot.inc 0724..0845).
static void CheckOriginalCircleCoverage(void) {
  // It is not symmetrical: one narrow row at the top and two at the bottom. An
  // ordinary circle routine would draw another shape.
  static const char *const kCircle[] = {
    ".................FFFFFF.................",
    "................FFFFFFFF................",
    "................FFFFFFFF................",
    "................FFFFFFFF................",
    "................FFFFFFFF................",
    "................FFFFFFFF................",
    ".................FFFFFF.................",
    ".................FFFFFF.................",
    NULL
  };
  PlanarPoint center;

  SetupVideoAndBuildScanlineTable(kVideoModeVga);
  FakeDisplayReset();
  PlanarBegin(319, 112);
  center.x = 20;
  center.y = 20;
  SelectSpanFill(0x0f, 0x0f);
  PlanarCircle(center, 4);
  CHECK_CANVAS("filled circle, radius four", 0, 16, kCircle);

  // Radius 28 is uneven too: one row of the upper half is a pixel wider on each
  // side than the row that mirrors it. Instruction-derived: DrawFilledCircle
  // (plot.inc).
  FakeDisplayReset();
  PlanarBegin(319, 112);
  SelectSpanFill(0x0f, 0x0f);
  center.x = 100;
  center.y = 50;
  PlanarCircle(center, 28);
  CHECK(FakeDisplayPixel(79, 30) == 0x0f);
  CHECK(FakeDisplayPixel(78, 30) == 0);
  CHECK(FakeDisplayPixel(79, 69) == 0);
  CHECK(FakeDisplayPixel(80, 69) == 0x0f);

  // With the middle so far to the right that the wider row alone would reach
  // the canvas, it is not wider (0729, 0798).
  FakeDisplayReset();
  PlanarBegin(319, 112);
  SelectSpanFill(0x0f, 0x0f);
  center.x = 323;
  PlanarCircle(center, 4);
  CHECK(FakeDisplayPixel(319, 47) == 0);
  CHECK(FakeDisplayPixel(319, 48) == 0x0f);
}

// A filled triangle has the original's edges. Golden coverage from
// DrawPolygonFromPoints (plot.inc 033d..0723).
static void CheckOriginalPolygonCoverage(void) {
  // The slopes begin with a rounding of 0x80 and are off by one bit when
  // negative. Working out each row's ends by exact division gives some rows
  // another width.
  static const char *const kTriangle[] = {
    "...........FFFFFFFFFF...................",
    "...........FFFFFFFFF....................",
    "............FFFFFFFF....................",
    "............FFFFFFF.....................",
    ".............FFFFFF.....................",
    ".............FFFFFF.....................",
    "..............FFFF......................",
    "..............FFFF......................",
    "...............FF.......................",
    "...............FF.......................",
    NULL
  };
  PlanarPoint points[3];

  points[0].x = 10;
  points[0].y = 10;
  points[1].x = 20;
  points[1].y = 10;
  points[2].x = 15;
  points[2].y = 20;
  SetupVideoAndBuildScanlineTable(kVideoModeVga);
  FakeDisplayReset();
  PlanarBegin(319, 112);
  PlanarPolygon(points, 3, 0x0f, 0x0f);
  CHECK_CANVAS("solid triangle", 0, 10, kTriangle);
}

// A polygon that is not convex ends at the first corner after which one side
// goes up again, even if another corner is lower. Here the right side turns up
// at row 14, and the corner in row 20 is never reached. Conformance oracle:
// SetupPolyEdgeSlope and BuildPolySpans (plot.inc 04e9..04f0, 044a).
static void CheckOriginalConcavePolygon(void) {
  static const char *const kConcave[] = {
    "..............",
    "..FFF.........",
    "..FFFFF.......",
    "...FFFFFFF....",
    "...FFFFFFFFF..",
    "..............",
    "..............",
    NULL
  };
  PlanarPoint points[4];

  points[0].x = 10;
  points[0].y = 10;
  points[1].x = 20;
  points[1].y = 14;
  points[2].x = 16;
  points[2].y = 12;
  points[3].x = 15;
  points[3].y = 20;
  SetupVideoAndBuildScanlineTable(kVideoModeVga);
  FakeDisplayReset();
  PlanarBegin(319, 112);
  PlanarPolygon(points, 4, 0x0f, 0x0f);
  CHECK_CANVAS("concave polygon", 9, 9, kConcave);
}

// A polygon with a dent that crosses the top of the screen twice. Only the part
// that the outline comes to first, going clockwise from the topmost corner, is
// drawn: the right leg here, and not the left one. Conformance oracle:
// ClipPolyTop (plot.inc 06f6..0705).
static void CheckOriginalConcavePolygonAtTop(void) {
  static const char *const kRightLeg[] = {
    "...............FFFFFF.",
    "................FFFFF.",
    ".................FFFF.",
    "..................FFF.",
    "...................FF.",
    "....................F.",
    "......................",
    NULL
  };
  PlanarPoint points[5];

  points[0].x = 4;
  points[0].y = -4;
  points[1].x = 20;
  points[1].y = -2;
  points[2].x = 20;
  points[2].y = 6;
  points[3].x = 12;
  points[3].y = -1;
  points[4].x = 4;
  points[4].y = 6;
  SetupVideoAndBuildScanlineTable(kVideoModeVga);
  FakeDisplayReset();
  PlanarBegin(319, 112);
  PlanarPolygon(points, 5, 0x0f, 0x0f);
  CHECK_CANVAS("concave polygon at the top", 0, 0, kRightLeg);
}

// Two of the fill colours draw only some of the pixels, and what was there
// before shows through the rest. Original-machine-code oracle: the colour
// numbers 0x1f and 0x20 (c394..c3ae, with the writers in plot.inc 0dd8 and
// 0e1e).
static void CheckOriginalFaceStippleMasks(void) {
  // Colour 0x1f draws every other pixel, like a chessboard.
  static const char *const kStippleOnBlack[] = {
    "..............",
    "...F.F.F.F.F..",
    "..F.F.F.F.F...",
    "...F.F.F.F....",
    "....F.F.F.....",
    ".....F.F.F....",
    "....F.F.F.....",
    ".....F.F......",
    "......F.F.....",
    ".......F......",
    "......F.......",
    "..............",
    "..............",
    NULL
  };
  // Colour 0x20 draws every fourth pixel. Over colour 7, the ones it skips stay
  // 7.
  static const char *const kStippleOnSeven[] = {
    "..............",
    ".77777777777..",
    ".7.7.7.7.7.7..",
    ".77777777777..",
    ".777.7.7.777..",
    ".77777777777..",
    ".777.7.7.777..",
    ".77777777777..",
    ".77777.7.777..",
    ".77777777777..",
    ".77777.77777..",
    "..............",
    "..............",
    NULL
  };
  PlanarPoint points[3];
  uint16_t x;
  uint16_t y;

  points[0].x = 10;
  points[0].y = 10;
  points[1].x = 20;
  points[1].y = 10;
  points[2].x = 15;
  points[2].y = 20;
  SetupVideoAndBuildScanlineTable(kVideoModeVga);
  FakeDisplayReset();
  PlanarBegin(319, 112);
  PlanarPolygon(points, 3, 0x1f, 0x1f);
  CHECK_CANVAS("stipple pair 1fh on black", 9, 9, kStippleOnBlack);

  FakeDisplayReset();
  PlanarBegin(319, 112);
  for (y = 10; y < 20; ++y) {
    for (x = 10; x < 21; ++x) {
      DrawPixel(x, y, 7);
    }
  }
  PlanarPolygon(points, 3, 0x20, 0x20);
  CHECK_CANVAS("stipple pair 20h over colour 7", 9, 9, kStippleOnSeven);
}

// Two colours are mixed like a chessboard, and both ends of a row are in the
// right pixel. Conformance oracle: DrawHLinePlanarHalfStep (plot.inc
// 0caf..0d22).
static void CheckOriginalDitherAndSpanEdges(void) {
  // The first colour is where x + y is even. With the two swapped, every pixel
  // differs.
  static const char *const kDither[] = {
    "..............",
    "..C3C3C3C3C3..",
    "..3C3C3C3C3...",
    "...3C3C3C3C...",
    "...C3C3C3C....",
    "....C3C3C3....",
    "....3C3C3C....",
    ".....3C3C.....",
    ".....C3C3.....",
    "......C3......",
    "......3C......",
    "..............",
    "..............",
    NULL
  };
  // Over colour 7 a row that is one pixel too wide or too narrow shows at once.
  static const char *const kSpanEdges[] = {
    "77777777777777777777777777777777",
    "77777777FFFFFFFFFF77777777777777",
    "7777777777FFFFFF7777777777777777",
    "77777777777FFFF77777777777777777",
    "777777777777FF777777777777777777",
    "77777777777777777777777777777777",
    "................................",
    NULL
  };
  PlanarPoint points[3];
  uint16_t x;
  uint16_t y;

  points[0].x = 10;
  points[0].y = 10;
  points[1].x = 20;
  points[1].y = 10;
  points[2].x = 15;
  points[2].y = 20;
  SetupVideoAndBuildScanlineTable(kVideoModeVga);
  FakeDisplayReset();
  PlanarBegin(319, 112);
  PlanarPolygon(points, 3, 3, 0x0c);
  CHECK_CANVAS("dithered triangle", 9, 9, kDither);

  points[0].x = 7;
  points[0].y = 10;
  points[1].x = 18;
  points[1].y = 10;
  points[2].x = 12;
  points[2].y = 14;
  FakeDisplayReset();
  PlanarBegin(319, 112);
  for (y = 9; y < 15; ++y) {
    for (x = 0; x < 32; ++x) {
      DrawPixel(x, y, 7);
    }
  }
  PlanarPolygon(points, 3, 0x0f, 0x0f);
  CHECK_CANVAS("span edges over colour 7", 0, 9, kSpanEdges);
}

// A polygon with six corners covers 400 pixels. Golden oracle from the
// original's DrawPolygonFromPoints (plot.inc 033d) and DrawHLinePlanarHalfStep.
// The SHA-256 of its picture was
// afe67a33b5dad4d716e8bac007f995ca3a63bfb058975df778de2b9029ade2ab.
static void CheckOriginalSixEdgePolygon(void) {
  PlanarPoint points[6] = {{20, 5}, {30, 10}, {32, 20},
                           {25, 30}, {12, 24}, {10, 12}};
  uint16_t x;
  uint16_t y;
  uint16_t coverage = 0;

  SetupVideoAndBuildScanlineTable(kVideoModeVga);
  FakeDisplayReset();
  PlanarBegin(319, 112);
  PlanarPolygon(points, 6, 0x0f, 0x0f);
  for (y = 0; y < 40; ++y) {
    for (x = 0; x < 40; ++x) {
      if (FakeDisplayPixel(x, y) == 0x0f) {
        ++coverage;
      }
    }
  }
  CHECK(coverage == 400);
}

// More polygons, by the number of pixels they cover: level edges, edges that
// end in the same row or on one side only, edges at a byte's end, one that is
// cut on all four sides, and one that fills the whole viewport of 112 rows.
// Golden coverage counts from the original's DrawPolygonFromPoints (plot.inc
// 033d..0723).
static void CheckOriginalPolygonEdgeBatches(void) {
  PlanarPoint simultaneous[6] = {
      {10, 10}, {20, 10}, {25, 15}, {20, 20}, {10, 20}, {5, 15}};
  PlanarPoint one_sided[5] = {
      {10, 10}, {20, 10}, {25, 15}, {20, 20}, {10, 20}};
  PlanarPoint byte_edges[4] = {{7, 10}, {25, 10}, {25, 12}, {7, 12}};
  PlanarPoint clipped[6] = {
      {-10, 20}, {160, -10}, {330, 20}, {330, 100}, {160, 122}, {-10, 100}};
  PlanarPoint maximum[4] = {{0, 0}, {319, 0}, {319, 112}, {0, 112}};

  SetupVideoAndBuildScanlineTable(kVideoModeVga);
  PlanarBegin(319, 112);

  FakeDisplayReset();
  PlanarPolygon(simultaneous, 6, 0x0f, 0x0f);
  CHECK(CountPolygonPixels() == 160);

  FakeDisplayReset();
  PlanarPolygon(one_sided, 5, 0x0f, 0x0f);
  CHECK(CountPolygonPixels() == 138);

  FakeDisplayReset();
  PlanarPolygon(byte_edges, 4, 0x0f, 0x0f);
  CHECK(CountPolygonPixels() == 38);

  FakeDisplayReset();
  PlanarPolygon(clipped, 6, 0x0f, 0x0f);
  CHECK(CountPolygonPixels() == 33191);

  FakeDisplayReset();
  PlanarPolygon(maximum, 4, 0x0f, 0x0f);
  CHECK(CountPolygonPixels() == 35840);
}

// Which version of a model is drawn at which distance, tried at the limits. The
// distance is compared with its sign, and is halved first. Conformance oracle:
// bbab..bbed.
static void CheckLodSelection(void) {
  uint8_t bytes[128];
  GeometryLodSelection selection;

  InitializeDescriptor(bytes);
  bytes[0x24] = 0;
  memset(bytes + 0x25, 0, 6);
  bytes[0x2b] = 0;
  g_scene.geometry.bytes = bytes;
  g_scene.geometry.length = sizeof(bytes);
  GeometrySelectLod(0, 202, &selection);
  CHECK(selection.kind == kGeometryLodFar);
  CHECK(selection.vertex_offset == 0x25);
  CHECK(selection.face_stream_offset == 0x2b);
  GeometrySelectLod(0, 200, &selection);
  CHECK(selection.kind == kGeometryLodFar);
  bytes[0x24] = 0xff;
  bytes[0x25] = 0x0a;
  GeometrySelectLod(0, 202, &selection);
  CHECK(selection.kind == kGeometryLodDot2);
  CHECK(selection.pixel == 0x0a);

  // Up close the near version is drawn, which can be cut by the plane in front
  // of the camera. Far enough behind the camera nothing is (bbce..bbe1).
  bytes[0x24] = 0;
  memset(bytes + 0x25, 0, 6);
  bytes[0x2b] = 0;
  GeometrySelectLod(0, 80, &selection);
  CHECK(selection.kind == kGeometryLodNear);
  GeometrySelectLod(0, 82, &selection);
  CHECK(selection.kind == kGeometryLodFar);
  GeometrySelectLod(0, -40, &selection);
  CHECK(selection.kind == kGeometryLodNear);
  GeometrySelectLod(0, -80, &selection);
  CHECK(selection.kind == kGeometryLodCulled);
}

// Draws one point at the given position. If its place on the screen does not
// fit in 16 bits, the division faults, as in the original, and the rest of the
// model is skipped. `expect_unwind` says whether that should happen (bf7f,
// bf8a).
static void CheckProductionFarBoundary(Entity *entity, uint32_t x_bits,
                                       int16_t depth, uint8_t expect_unwind,
                                       int16_t expected_x) {
  uint16_t unwinds;

  entity->view.x.bits = x_bits;
  entity->view.z.f = 0;
  entity->view.z.i = depth;
  DivideUnwindResetCount();
  (void)RendererRenderMesh(entity);
  unwinds = DivideUnwindCount();
  CHECK(unwinds == (uint16_t)(expect_unwind != 0 ? 1 : 0));
  if (expect_unwind == 0) {
    CHECK(g_renderer.vtx.projected[0].x == expected_x);
  }
}

// The largest positions that can still be projected, and the first ones that
// cannot. The centre of the screen is added afterwards, and that sum may wrap
// round. Conformance oracle: c0e9..c158, a 24-bit number divided by a 16-bit
// one.
static void CheckFarBoundaries(void) {
  Mat3 matrix;
  static uint8_t bytes[128];
  Entity entity;

  memset(&matrix, 0, sizeof(matrix));
  SetupVideoAndBuildScanlineTable(kVideoModeVga);
  RendererBegin(&matrix, 0, 0, 319, 112);

  // The first distance is the lowest possible, so the simple version is always
  // chosen. Its only point is at the model's centre.
  InitializeDescriptor(bytes);
  StoreLe16(bytes + 6, 0x8000);
  bytes[0x24] = 0;
  memset(bytes + 0x25, 0, sizeof(Vec3));
  bytes[0x2b] = 0;
  g_scene.geometry.bytes = bytes;
  g_scene.geometry.length = sizeof(bytes);
  memset(&entity, 0, sizeof(entity));
  // The divisions below really fault, so the handler has to be installed.
  DivideUnwindInstall();
  g_renderer.center_x = 0;
  CheckProductionFarBoundary(&entity, 0x007fff00UL, 1, 0, 32767);
  CheckProductionFarBoundary(&entity, 0x00800000UL, 1, 1, 0);
  CheckProductionFarBoundary(&entity, 0xff800000UL, 1, 0, -32768);
  CheckProductionFarBoundary(&entity, 0xff7fff00UL, 1, 1, 0);
  g_renderer.center_x = 160;
  CheckProductionFarBoundary(&entity, 0x00017fffUL, 64, 0, 165);
  CheckProductionFarBoundary(&entity, 0x007fff00UL, 1, 0, -32609);
  CheckProductionFarBoundary(&entity, 0, 0, 1, 0);
  DivideUnwindShutdown();
}

// A model's axes go where they should: its right is right on the screen, and
// its front is away from the camera. Conformance oracle: ComposeObjectMatrixFar
// (transform3d.inc 20fe..2257), then RenderOrientedMeshFar (bef6..bf99).
static void CheckOrientedAxisOrder(void) {
  uint8_t bytes[128];
  Entity entity;
  Mat3 camera;

  InitializeDescriptor(bytes);
  bytes[0x24] = 1;
  StoreLe16(bytes + 0x25, 0);
  StoreLe16(bytes + 0x27, 0);
  StoreLe16(bytes + 0x29, 64);
  StoreLe16(bytes + 0x2b, 64);
  StoreLe16(bytes + 0x2d, 0);
  StoreLe16(bytes + 0x2f, 0);
  bytes[0x31] = 0;
  g_scene.geometry.bytes = bytes;
  g_scene.geometry.length = sizeof(bytes);

  memset(&entity, 0, sizeof(entity));
  entity.view.z.i = 256;
  entity.rot.right.x = 32767;
  entity.rot.up.y = 32767;
  entity.rot.forward.z = 32767;
  memset(&camera, 0, sizeof(camera));
  camera.right.x = 32767;
  camera.up.y = 32767;
  camera.forward.z = 32767;

  SetupVideoAndBuildScanlineTable(kVideoModeVga);
  FakeDisplayReset();
  RendererBegin(&camera, 160, 55, 319, 112);
  CHECK(RendererRenderOrientedMesh(&entity) == kRendererOk);
  CHECK(g_renderer.vtx.projected[0].x == 160);
  CHECK(g_renderer.vtx.projected[0].y == 55);
  CHECK(g_renderer.vtx.projected[0].z == 287);
  CHECK(g_renderer.vtx.projected[1].x == 191);
  CHECK(g_renderer.vtx.projected[1].y == 55);
  CHECK(g_renderer.vtx.projected[1].z == 256);
}

// The instructions in a model that lead from one part to another: skip ahead,
// draw a sub-list and come back, and draw something only if a flag is set or
// only if it is not. The disc at the end shows that all of them were followed.
// Conformance oracle: RunMeshFaceStreamAt (c163..c29e).
static void CheckPointRadiusRecord(void) {
  uint8_t bytes[128];
  Entity entity;
  Mat3 matrix;

  InitializeDescriptor(bytes);
  StoreLe16(bytes + 6, 20);
  bytes[0x24] = 0;
  StoreLe16(bytes + 0x25, 0);
  StoreLe16(bytes + 0x27, 0);
  StoreLe16(bytes + 0x29, 0);
  bytes[0x2b] = 0x04;
  StoreLe16(bytes + 0x2c, 2);
  bytes[0x2e] = 0x08;
  StoreLe16(bytes + 0x2f, 0x21);
  bytes[0x31] = 0x0c;
  bytes[0x32] = 1;
  StoreLe16(bytes + 0x33, 0);
  bytes[0x35] = 0x10;
  bytes[0x36] = 1;  // skips if the flag is set (c26e..c273)
  StoreLe16(bytes + 0x37, 4);
  bytes[0x39] = 0x03;
  bytes[0x3a] = 0x03;
  bytes[0x3b] = 0x20;
  bytes[0x3c] = 1;
  StoreLe16(bytes + 0x3d, 0);
  StoreLe16(bytes + 0x3f, 64);
  bytes[0x41] = 0x18;
  bytes[0x50] = 0x18;
  g_scene.geometry.bytes = bytes;
  g_scene.geometry.length = sizeof(bytes);
  memset(&entity, 0, sizeof(entity));
  entity.view.z.i = 64;
  entity.flags = 1;
  memset(&matrix, 0, sizeof(matrix));
  matrix.forward.z = 0x4000;
  SetupVideoAndBuildScanlineTable(kVideoModeVga);
  FakeDisplayReset();
  RendererBegin(&matrix, 160, 55, 319, 112);
  CHECK(RendererRenderMesh(&entity) == kRendererOk);
  CHECK(FakeDisplayPixel(159, 55) == 0x0d);
  CHECK(FakeDisplayPixel(160, 55) == 0x0d);
}

// Opcode 0x0c draws its part when the entity's flag is set, and 0x10 when it is
// not. Each is tried both ways. Assembly conformance: c233..c23d and
// c26e..c273.
static void CheckMeshFeatureGatePolarity(void) {
  static const uint8_t opcodes[2] = {0x0c, 0x10};
  static const uint8_t draws[2][2] = {{0, 1}, {1, 0}};
  uint8_t bytes[128];
  Entity entity;
  Mat3 matrix;
  uint16_t gate;
  uint16_t match;

  InitializeDescriptor(bytes);
  StoreLe16(bytes + 6, 20);
  bytes[0x24] = 0;
  StoreLe16(bytes + 0x25, 0);
  StoreLe16(bytes + 0x27, 0);
  StoreLe16(bytes + 0x29, 0);
  bytes[0x2c] = 1;
  StoreLe16(bytes + 0x2d, 8);
  bytes[0x2f] = 0x20;
  bytes[0x30] = 1;
  StoreLe16(bytes + 0x31, 0);
  StoreLe16(bytes + 0x33, 64);
  bytes[0x35] = 0x18;
  g_scene.geometry.bytes = bytes;
  g_scene.geometry.length = sizeof(bytes);
  memset(&entity, 0, sizeof(entity));
  entity.view.z.i = 64;
  memset(&matrix, 0, sizeof(matrix));
  matrix.forward.z = 0x4000;
  SetupVideoAndBuildScanlineTable(kVideoModeVga);
  for (gate = 0; gate < 2; ++gate) {
    bytes[0x2b] = opcodes[gate];
    for (match = 0; match < 2; ++match) {
      entity.flags = match;
      FakeDisplayReset();
      RendererBegin(&matrix, 160, 55, 319, 112);
      CHECK(RendererRenderMesh(&entity) == kRendererOk);
      CHECK(FakeDisplayPixel(159, 55) == (draws[gate][match] ? 0x0d : 0));
      CHECK(FakeDisplayPixel(160, 55) == (draws[gate][match] ? 0x0d : 0));
    }
  }
}

static void WriteNearDescriptor(uint8_t *bytes) {
  InitializeDescriptor(bytes);
  StoreLe16(bytes + 6, 100);
  StoreLe16(bytes + 10, 80);
  StoreLe16(bytes + 14, 60);
  StoreLe16(bytes + 18, 40);
  StoreLe16(bytes + 8, (uint16_t)(0x24 - 6));
  StoreLe16(bytes + 12, (uint16_t)(0x24 - 10));
  StoreLe16(bytes + 16, (uint16_t)(0x24 - 14));
  StoreLe16(bytes + 20, (uint16_t)(0x24 - 18));
}

static void SetDirectNearUnitMatrix(Mat3 *matrix) {
  // Turns nothing. 0x4000 is a half here, so the products come out even
  // (RenderDirectMeshNear, bfe7..c063).
  memset(matrix, 0, sizeof(*matrix));
  matrix->right.x = 0x4000;
  matrix->up.y = 0x4000;
  matrix->forward.z = 0x4000;
}

// A triangle close to the camera, at a distance of 64, is drawn in the right
// place: its corners are at (160, 55), (224, 55) and (160, 119). Conformance
// oracle: bbce..bbe1 for the choice, RenderDirectMeshNear (bfa0..c080) and the
// triangle's opcode 0x24.
static void CheckNearInFrontTriangle(void) {
  uint8_t bytes[128];
  Entity entity;
  Mat3 matrix;
  GeometryLodSelection selection;

  WriteNearDescriptor(bytes);
  bytes[0x24] = 2;
  StoreLe16(bytes + 0x25, 0);
  StoreLe16(bytes + 0x27, 0);
  StoreLe16(bytes + 0x29, 0);
  StoreLe16(bytes + 0x2b, 64);
  StoreLe16(bytes + 0x2d, 0);
  StoreLe16(bytes + 0x2f, 0);
  StoreLe16(bytes + 0x31, 0);
  StoreLe16(bytes + 0x33, 64);
  StoreLe16(bytes + 0x35, 0);
  bytes[0x37] = 0x24;
  bytes[0x38] = 1;
  StoreLe16(bytes + 0x39, 0);
  StoreLe16(bytes + 0x3b, 6);
  StoreLe16(bytes + 0x3d, 12);
  bytes[0x3f] = 0;
  g_scene.geometry.bytes = bytes;
  g_scene.geometry.length = sizeof(bytes);
  memset(&entity, 0, sizeof(entity));
  entity.view.z.i = 64;
  GeometrySelectLod(0, entity.view.z.i, &selection);
  CHECK(selection.kind == kGeometryLodNear);

  SetDirectNearUnitMatrix(&matrix);
  SetupVideoAndBuildScanlineTable(kVideoModeVga);
  FakeDisplayReset();
  RendererBegin(&matrix, 160, 55, 319, 112);
  CHECK(RendererRenderMesh(&entity) == kRendererOk);
  // Pixels well inside. Those at the corners depend on how a row ends.
  CHECK(FakeDisplayPixel(180, 70) == 0x0d);
  CHECK(FakeDisplayPixel(200, 60) == 0x0d);
  CHECK(FakeDisplayPixel(159, 70) == 0);
}

// A triangle with one corner too close to the camera is cut there, and what is
// left is drawn. The corner is at depth 0x18 and the limit is 0x20, so its edge
// ends at X = 185 on the screen. Conformance oracle:
// ClipEdgeToNearPlaneAndProject (transform3d.inc 2431..2544).
static void CheckNearPlaneCrossing(void) {
  uint8_t bytes[128];
  Entity entity;
  Mat3 matrix;

  WriteNearDescriptor(bytes);
  bytes[0x24] = 2;
  StoreLe16(bytes + 0x25, 64);
  StoreLe16(bytes + 0x27, 0);
  StoreLe16(bytes + 0x29, 0);
  StoreLe16(bytes + 0x2b, 0);
  StoreLe16(bytes + 0x2d, 0);
  StoreLe16(bytes + 0x2f, (uint16_t)-160);
  StoreLe16(bytes + 0x31, 0);
  StoreLe16(bytes + 0x33, 64);
  StoreLe16(bytes + 0x35, 0);
  bytes[0x37] = 0x24;
  bytes[0x38] = 1;
  StoreLe16(bytes + 0x39, 0);
  StoreLe16(bytes + 0x3b, 12);
  StoreLe16(bytes + 0x3d, 6);
  bytes[0x3f] = 0;
  g_scene.geometry.bytes = bytes;
  g_scene.geometry.length = sizeof(bytes);
  memset(&entity, 0, sizeof(entity));
  entity.view.z.i = 64;
  SetDirectNearUnitMatrix(&matrix);
  SetupVideoAndBuildScanlineTable(kVideoModeVga);
  FakeDisplayReset();
  RendererBegin(&matrix, 160, 55, 319, 112);
  CHECK(RendererRenderMesh(&entity) == kRendererOk);
  CHECK(FakeDisplayPixel(200, 60) == 0x0d);
  CHECK(FakeDisplayPixel(190, 58) == 0x0d);
  CHECK(FakeDisplayPixel(160, 55) == 0);
  // (170, 58) is inside the whole triangle but outside the cut one. The other
  // pixels would be drawn even if it were not cut.
  CHECK(FakeDisplayPixel(170, 58) == 0);
}

// How many pixels of the viewport are not black. None means that the model was
// given up.
static uint16_t CountPaintedPixels(void) {
  uint16_t painted = 0;
  uint16_t x;
  uint16_t y;

  for (y = 0; y < 112; ++y) {
    for (x = 0; x < 320; ++x) {
      if (FakeDisplayPixel(x, y) != 0) {
        ++painted;
      }
    }
  }
  return painted;
}

// The triangle of CheckNearInFrontTriangle. The next test draws it twice, and
// only the entity's height differs.
static void WriteNearTriangle(uint8_t *bytes) {
  WriteNearDescriptor(bytes);
  bytes[0x24] = 2;
  StoreLe16(bytes + 0x25, 0);
  StoreLe16(bytes + 0x27, 0);
  StoreLe16(bytes + 0x29, 0);
  StoreLe16(bytes + 0x2b, 64);
  StoreLe16(bytes + 0x2d, 0);
  StoreLe16(bytes + 0x2f, 0);
  StoreLe16(bytes + 0x31, 0);
  StoreLe16(bytes + 0x33, 64);
  StoreLe16(bytes + 0x35, 0);
  bytes[0x37] = 0x24;
  bytes[0x38] = 1;
  StoreLe16(bytes + 0x39, 0);
  StoreLe16(bytes + 0x3b, 6);
  StoreLe16(bytes + 0x3d, 12);
  bytes[0x3f] = 0;
}

// Draws the triangle once, and tells how often the division faulted and how
// many pixels were drawn.
static void RunNearMesh(uint32_t view_y_bits, uint16_t *unwinds,
                        uint16_t *painted) {
  uint8_t bytes[128];
  Entity entity;
  Mat3 matrix;
  GeometryLodSelection selection;

  WriteNearTriangle(bytes);
  g_scene.geometry.bytes = bytes;
  g_scene.geometry.length = sizeof(bytes);
  memset(&entity, 0, sizeof(entity));
  entity.view.y.bits = view_y_bits;
  entity.view.z.i = 33;
  GeometrySelectLod(0, entity.view.z.i, &selection);
  CHECK(selection.kind == kGeometryLodNear);

  SetDirectNearUnitMatrix(&matrix);
  SetupVideoAndBuildScanlineTable(kVideoModeVga);
  FakeDisplayReset();
  RendererBegin(&matrix, 160, 55, 319, 112);
  DivideUnwindResetCount();
  (void)RendererRenderMesh(&entity);
  *unwinds = DivideUnwindCount();
  *painted = CountPaintedPixels();
}

// A disc whose radius is too large ends the model there. Leaving out just the
// disc and going on would be wrong. At a distance of 64, 0x0200 gives a radius
// of 8, and 0x8000 is taken as negative and does not fit.
//
// Conformance oracle: @@DrawCircleNear (c2a0..c2cf), which goes on in the
// division it shares with @@DrawCircleFar (c28c).
static void CheckNearPointRadiusOverflow(void) {
  static const uint16_t kRadius[2] = {0x0200, 0x8000};
  uint8_t bytes[128];
  Entity entity;
  Mat3 matrix;
  enum RendererStatus status;
  uint8_t pass;

  for (pass = 0; pass < 2; ++pass) {
    WriteNearDescriptor(bytes);
    bytes[0x24] = 0;
    StoreLe16(bytes + 0x25, 0);
    StoreLe16(bytes + 0x27, 0);
    StoreLe16(bytes + 0x29, 0);
    bytes[0x2b] = 0x20;
    bytes[0x2c] = 1;
    StoreLe16(bytes + 0x2d, 0);
    StoreLe16(bytes + 0x2f, kRadius[pass]);
    bytes[0x31] = 0;
    g_scene.geometry.bytes = bytes;
    g_scene.geometry.length = sizeof(bytes);
    memset(&entity, 0, sizeof(entity));
    entity.view.z.i = 64;
    SetDirectNearUnitMatrix(&matrix);
    SetupVideoAndBuildScanlineTable(kVideoModeVga);
    FakeDisplayReset();
    RendererBegin(&matrix, 160, 55, 319, 112);
    status = RendererRenderMesh(&entity);
    if (pass == 0) {
      CHECK(status == kRendererOk);
      CHECK(FakeDisplayPixel(160, 55) != 0);
    } else {
      CHECK(status == kRendererProjectionTrap);
      CHECK(CountPaintedPixels() == 0);
    }
  }
}

// A point whose place on the screen does not fit in 16 bits makes the division
// fault, and the model is given up before anything of it is drawn. This is what
// keeps the original from crashing when an object passes close to the camera.
//
// The same triangle is drawn first with a height that fits. Without that, a
// test that never came to the division would pass too.
//
// Conformance + hardware boundary. Oracle: ClipAndProjectPolygon
// (transform3d.inc 23f6), DivideOverflowHandler (intvect.inc f85a) and the way
// out of SelectLodAndRenderMesh (bb95). The height is -1635799, and divided by
// the depth 33 it gives -49569.
static void CheckNearIdivOverflowUnwinds(void) {
  uint16_t control_unwinds;
  uint16_t control_painted;
  uint16_t overflow_unwinds;
  uint16_t overflow_painted;

  DivideUnwindInstall();

  // The height fits: something is drawn.
  CHECK(IdivFits(Fp16_16ToSigned24(0x00002900UL), 33));
  RunNearMesh(0x00002900UL, &control_unwinds, &control_painted);
  CHECK(control_unwinds == 0);
  CHECK(control_painted != 0);

  // It does not fit (the value captured for issue 139): one fault, and nothing
  // is drawn.
  CHECK(!IdivFits(Fp16_16ToSigned24(0xe70a2900UL), 33));
  RunNearMesh(0xe70a2900UL, &overflow_unwinds, &overflow_painted);
  CHECK(overflow_unwinds == 1);
  CHECK(overflow_painted == 0);

  DivideUnwindShutdown();
}

int main(void) {
  CheckOriginalSteepLines();
  CheckOriginalCircleCoverage();
  CheckOriginalPolygonCoverage();
  CheckOriginalConcavePolygon();
  CheckOriginalConcavePolygonAtTop();
  CheckOriginalFaceStippleMasks();
  CheckOriginalDitherAndSpanEdges();
  CheckOriginalSixEdgePolygon();
  CheckOriginalPolygonEdgeBatches();
  CheckLodSelection();
  CheckFarBoundaries();
  CheckOrientedAxisOrder();
  CheckPointRadiusRecord();
  CheckMeshFeatureGatePolarity();
  CheckNearInFrontTriangle();
  CheckNearPlaneCrossing();
  CheckNearIdivOverflowUnwinds();
  CheckNearPointRadiusOverflow();
  if (failures != 0) {
    printf("retal-c render3d tests: %u failure(s)\n", failures);
    return 1;
  }
  puts("retal-c render3d tests passed");
  return 0;
}
