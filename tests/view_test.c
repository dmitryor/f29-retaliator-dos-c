// view_test.c: The views (r_view.c): where the camera stands in each of them,
// the view keys, the horizon, the dots on the ground and the instrument panel's
// picture.
//
// Some expected values are historical captures from the original program. The
// others follow from its instructions, in view.inc unless said otherwise. The
// tests say which.

#include "r_view.h"

#include <malloc.h>
#include <stdio.h>
#include <string.h>

#include "m_math.h"
#include "m_segments.h"
#include "m_value.h"
#include "fake_display_hardware.h"
#include "r_local.h"
#include "v_video.h"
#include "i_video.h"
#include "s_entity.h"
#include "s_objects.h"
#include "s_player.h"

static unsigned failures;

// The panel's picture, 320 pixels by 0x58 rows in four planes. It is on the far
// heap because the data group has no room for it.
enum {
  kPanelBankSize = 40 * 4 * 0x58
};
static uint8_t __far *g_panel_owner;
static uint8_t __far *g_entity_owner;
static uint8_t __far *g_panel_bank;

#define CHECK(condition)                                            \
  do {                                                              \
    if (!(condition)) {                                             \
      printf("view test failure at line %u\n", (unsigned)__LINE__); \
      ++failures;                                                   \
    }                                                               \
  } while (0)

static void CheckMatrix(const Mat3 *matrix, const int16_t expected[9]) {
  const int16_t *actual = (const int16_t *)matrix;
  uint8_t index;

  for (index = 0; index < 9; ++index) {
    if (actual[index] != expected[index]) {
      printf("matrix[%u]: got %d, expected %d\n", (unsigned)index,
             actual[index], expected[index]);
      ++failures;
    }
  }
}

// The camera's rotation for three sets of angles, and the angle of a point from
// its coordinates.
static void CheckOriginalMatrices(void) {
  // XFromX, XFromY, XFromZ, YFromX, ..., ZFromZ.
  static const int16_t kZero[9] = {
      32764, 0, 0, 0, 32764, 0, 0, 0, 32764};
  static const int16_t kQuarterPitch[9] = {
      32764, 0, 0, 0, 0, 32762, 0, -32766, 0};
  static const int16_t kWrapped[9] = {
      32221, 5905, 715, -5155, 29689, -12864, -2966, 12539, 30125};
  CameraState camera;

  // Historical capture from the original: ComputeViewMatrixFromAngles
  // (transform3d.inc 2000..20fd). Level, nose straight up or down, and three
  // mixed angles.
  camera.pitch_idx = 0;
  camera.heading_idx = 0;
  camera.roll_idx = 0;
  ViewComputeMatrix(&camera);
  CheckMatrix(&camera.matrix, kZero);
  camera.pitch_idx = 0x0200;
  camera.heading_idx = 0;
  camera.roll_idx = 0;
  ViewComputeMatrix(&camera);
  CheckMatrix(&camera.matrix, kQuarterPitch);
  camera.pitch_idx = 0x0780;
  camera.heading_idx = 0x0020;
  camera.roll_idx = 0x0040;
  ViewComputeMatrix(&camera);
  CheckMatrix(&camera.matrix, kWrapped);
  CHECK(TrigSin(1) == (int16_t)0xc900);
  // Along the axes and on the diagonals Atan2 gives exact angles without its
  // table (math.inc 13c5..1438).
  CHECK(Atan2(0, 1) == 0x0000);
  CHECK(Atan2(1, 1) == 0x0100);
  CHECK(Atan2(1, 0) == 0x0200);
  CHECK(Atan2(1, -1) == 0x0300);
  CHECK(Atan2(-1, -1) == 0x0500);
  CHECK(Atan2(-1, 1) == 0x0700);
}

// An aircraft with all of its angles and fractions set, so that a mixed-up one
// shows.
static PlayerPose ExamplePose(void) {
  PlayerPose player;

  memset(&player, 0, sizeof(player));
  player.position.x.f = 0x1234;
  player.position.x.i = 100;
  player.position.y.f = 0x5678;
  player.position.y.i = -200;
  player.position.z.f = 0x9abc;
  player.position.z.i = 300;
  player.pitch = 0x0080;
  player.heading = 0x0200;
  player.roll = 0x0040;
  return player;
}

// Every view puts the camera in the right place with the right angles.
static void CheckOriginalCameras(void) {
  // The missile must be in the memory region of the Entities. Offset 0 there
  // means "none", so it stands 16 bytes in.
  EntityPtr missile = (EntityPtr)kSegmentBindAlignBytes;

  g_player = ExamplePose();
  // Conformance values from the PlaceCam routines (a782..a8d8). First the view
  // ahead without the panel.
  ViewSetup(kViewModeCockpitNoPanel);
  CHECK(g_view.viewport.center_y == 0x8c);
  CHECK(g_view.viewport.bottom_y_exclusive == 196);
  CHECK(g_view.camera.position.x.f == 0x1234);
  CHECK(g_view.camera.position.y.i == -200);
  CHECK(g_view.camera.pitch_idx == 0x0080);
  CHECK(g_view.camera.heading_idx == 0x0200);
  CHECK(g_view.camera.roll_idx == 0x07c0);

  // Ahead over the panel: the same camera, but a lower window, because the
  // panel covers the rows from 112 on.
  ViewSetup(kViewModeCockpit);
  CHECK(g_view.viewport.center_y == 0x38);
  CHECK(g_view.viewport.bottom_y_exclusive == 112);
  CHECK(g_view.viewport.panel_art_offset == 0x0000);
  CHECK(g_view.camera.position.x.f == 0x1234);
  CHECK(g_view.camera.position.y.i == -200);
  CHECK(g_view.camera.pitch_idx == 0x0080);
  CHECK(g_view.camera.heading_idx == 0x0200);
  CHECK(g_view.camera.roll_idx == 0x07c0);

  ViewSetup(kViewModeCockpitRear);
  CHECK(g_view.camera.position.x.f == 0x1234);
  CHECK(g_view.camera.position.y.i == -200);
  CHECK(g_view.camera.pitch_idx == 0x0780);
  CHECK(g_view.camera.heading_idx == 0x0600);
  CHECK(g_view.camera.roll_idx == 0x0040);

  ViewSetup(kViewModeCockpitLeft);
  CHECK(g_view.camera.pitch_idx == 0x07c0);
  CHECK(g_view.camera.heading_idx == 0x0400);
  CHECK(g_view.camera.roll_idx == 0x0780);

  ViewSetup(kViewModeCockpitRight);
  CHECK(g_view.camera.pitch_idx == 0x0040);
  CHECK(g_view.camera.heading_idx == 0);
  CHECK(g_view.camera.roll_idx == 0x0080);

  ViewSetup(kViewModeFullScreen);
  CHECK(g_view.camera.pitch_idx == 0x0080);
  CHECK(g_view.camera.heading_idx == 0x0200);
  CHECK(g_view.camera.roll_idx == 0x07c0);

  ViewSetup(kViewModeBehindPlane);
  CHECK(g_view.camera.position.x.f == 700);
  CHECK(g_view.camera.position.x.i == 280);
  CHECK(g_view.camera.position.y.f == 0x5678);
  CHECK(g_view.camera.position.y.i == -216);
  CHECK(g_view.camera.position.z.f == 12316);
  CHECK(g_view.camera.position.z.i == 296);
  CHECK(g_view.camera.pitch_idx == 0);
  CHECK(g_view.camera.heading_idx == 0x0200);
  CHECK(g_view.camera.roll_idx == 0);
  // Behind a missile in flight. Its angles are its own turned round.
  missile->pos = g_player.position;
  missile->pos.y.i = -123;
  missile->heading_idx = 0x0200;
  g_scene.player_missile_pool.active.entity_list = missile;
  ViewSetup(kViewModeBehindMissile);
  g_scene.player_missile_pool.active.entity_list = 0;
  CHECK(g_view.camera.position.y.i == -123);
  CHECK(g_view.camera.pitch_idx == 0);
  CHECK(g_view.camera.heading_idx == 0x0600);
  CHECK(g_view.camera.roll_idx == 0);

  // The missile's own view on the centre MFD, 64x52 pixels. Every angle is
  // taken as 0x7fe less the missile's (cockpit.inc b52b..b59c).
  missile->pitch_idx = 0x0100;
  missile->roll_idx = 0x0300;
  ViewPlaceCamBehindMissile(missile);
  CHECK(g_view.camera.position.y.i == -123);
  CHECK(g_view.camera.position.x.i == g_player.position.x.i);
  CHECK(g_view.camera.pitch_idx == 0x06fe);
  CHECK(g_view.camera.heading_idx == 0x05fe);
  CHECK(g_view.camera.roll_idx == 0x04fe);
  CHECK(g_view.viewport.right_x == 63);
  CHECK(g_view.viewport.bottom_y_exclusive == 52);
  CHECK(g_view.viewport.center_x == 32);
  CHECK(g_view.viewport.center_y == 26);

  ViewSetup(kViewModeLookingNorth);
  CHECK(g_view.camera.position.x.f == 0x1234);
  CHECK(g_view.camera.position.y.f == 0x5678);
  CHECK(g_view.camera.position.y.i == -216);
  CHECK(g_view.camera.position.z.f == 0x9abc);
  CHECK(g_view.camera.position.z.i == 120);
  CHECK(g_view.camera.pitch_idx == 0);
  CHECK(g_view.camera.heading_idx == 0);
  CHECK(g_view.camera.roll_idx == 0);

  ViewSetup(kViewModeLookingSouth);
  CHECK(g_view.camera.position.y.i == -216);
  CHECK(g_view.camera.position.z.i == 480);
  CHECK(g_view.camera.pitch_idx == 0);
  CHECK(g_view.camera.heading_idx == 0x0400);
  CHECK(g_view.camera.roll_idx == 0);

  ViewSetup(kViewModeSatellite);
  CHECK(g_view.camera.position.y.i == -1992);
  CHECK(g_view.camera.pitch_idx == 0x0600);
  CHECK(g_view.camera.heading_idx == 0x0200);
  CHECK(g_view.camera.roll_idx == 0);
  // With no missile in flight the view behind it is the view behind the
  // aircraft.
  ViewSetup(kViewModeBehindMissile);
  CHECK(g_view.camera.position.x.f == 700);
  CHECK(g_view.camera.position.x.i == 280);
  CHECK(g_view.camera.position.y.i == -216);
  CHECK(g_view.camera.position.z.f == 12316);
  CHECK(g_view.camera.position.z.i == 296);
  CHECK(g_view.camera.pitch_idx == 0);
  CHECK(g_view.camera.heading_idx == 0x0200);
  CHECK(g_view.camera.roll_idx == 0);

  ViewSetup(kViewModeCockpitRearNoPanel);
  CHECK(g_view.camera.pitch_idx == 0x0780);
  CHECK(g_view.camera.heading_idx == 0x0600);
  CHECK(g_view.camera.roll_idx == 0x0040);
}

// After ejecting the camera stays where it was put behind the aircraft and does
// not follow it any more. It sinks half a unit a tick and stops at 0x28 units
// (160 feet) above zero, which ends the view.
//
// Conformance oracle: KeyEject (commands.inc 9ffe) for the distance of 0x64
// units, and DescendParachuteCam (a8d9).
static void CheckEjectedCamera(void) {
  CameraState chase;
  CameraState before;

  g_player = ExamplePose();
  memset(&g_view, 0, sizeof(g_view));
  g_external_cam_distance = 0x0064;
  ViewSetup(kViewModeBehindPlane);
  g_external_cam_distance = 0x00b4;
  chase = g_view.camera;
  before = g_view.camera;
  ViewSetup(kViewModeEjected);
  CHECK(g_view.mode == kViewModeEjected);
  CHECK(g_view.viewport.center_y == 0x64);
  CHECK(g_view.viewport.bottom_y_exclusive == 200);
  CHECK(g_view.camera.position.x.i == before.position.x.i);
  CHECK(g_view.camera.position.y.i == before.position.y.i);
  CHECK(g_view.camera.position.z.i == before.position.z.i);

  ViewEnterEjected();
  CHECK(g_view.mode == kViewModeEjected);
  CHECK(g_view.viewport.center_y == 0x64);
  CHECK(g_view.camera.position.x.f == chase.position.x.f);
  CHECK(g_view.camera.position.x.i == chase.position.x.i);
  CHECK(g_view.camera.position.y.f == chase.position.y.f);
  CHECK(g_view.camera.position.y.i == chase.position.y.i);
  CHECK(g_view.camera.position.z.f == chase.position.z.f);
  CHECK(g_view.camera.position.z.i == chase.position.z.i);
  CHECK(g_view.camera.pitch_idx == 0);
  CHECK(g_view.camera.heading_idx == g_player.heading);
  CHECK(g_view.camera.roll_idx == 0);

  // The aircraft flies on, and the camera stays.
  before = g_view.camera;
  g_player.position.x.i = (int16_t)(g_player.position.x.i + 400);
  g_player.position.z.i = (int16_t)(g_player.position.z.i + 400);
  ViewSetup(kViewModeEjected);
  CHECK(g_view.camera.position.x.i == before.position.x.i);
  CHECK(g_view.camera.position.y.i == before.position.y.i);
  CHECK(g_view.camera.position.z.i == before.position.z.i);
  CHECK(g_view.camera.heading_idx == before.heading_idx);

  // Two ticks are one unit, one tick is half a unit, and at -0x28 it is over.
  g_view.camera.position.y.i = -0x30;
  g_view.camera.position.y.f = 0;
  CHECK(!ViewDescendParachuteCam(2));
  CHECK(g_view.camera.position.y.i == (int16_t)-0x2f);
  CHECK(g_view.camera.position.y.f == 0);
  g_view.camera.position.y.i = -0x29;
  CHECK(!ViewDescendParachuteCam(1));
  CHECK(g_view.camera.position.y.i == (int16_t)-0x29);
  CHECK(g_view.camera.position.y.f == 0x8000);
  g_view.camera.position.y.i = -0x29;
  g_view.camera.position.y.f = 0;
  CHECK(ViewDescendParachuteCam(2));
  CHECK(g_view.camera.position.y.i == (int16_t)-0x28);
}

static void CheckViewKeyMapping(void) {
  static const uint8_t kExpectedModes[12] = {
      kViewModeCockpit,          kViewModeCockpitRear,
      kViewModeCockpitLeft,      kViewModeCockpitRight,
      kViewModeFullScreen,       kViewModeBehindPlane,
      kViewModeLookingNorth,     kViewModeLookingSouth,
      kViewModeSatellite,        kViewModeCockpitNoPanel,
      kViewModeCockpitRearNoPanel, kViewModeBehindMissile};
  uint8_t actual = 0xff;
  uint8_t index;

  // Conformance oracle: @@ViewKey (commands.inc 9dbe..9de8).
  for (index = 0; index < 12; ++index) {
    CHECK(ViewKeyToMode((uint8_t)(0x80 + index), &actual));
    CHECK(actual == kExpectedModes[index]);
  }
  CHECK(!ViewKeyToMode(0x7f, &actual));
  CHECK(!ViewKeyToMode(0x8c, &actual));

  // Pressing the key of the view already shown hides or shows its text.
  // Changing to another view leaves that setting alone (9ddb..9de8).
  memset(&g_view, 0, sizeof(g_view));
  CHECK(ViewApplyKey(0x80));
  CHECK(g_view.mode == kViewModeCockpit);
  CHECK(g_view.hide_external_view_text == 0xff);
  CHECK(ViewApplyKey(0x80));
  CHECK(g_view.hide_external_view_text == 0);
  g_view.hide_external_view_text = 0xff;
  CHECK(ViewApplyKey(0x85));
  CHECK(g_view.mode == kViewModeBehindPlane);
  CHECK(g_view.hide_external_view_text == 0xff);
  CHECK(!ViewApplyKey('x'));
  CHECK(g_view.mode == kViewModeBehindPlane);
  g_view.mode = kViewModeEjected;
  CHECK(!ViewApplyKey(0x80));
  CHECK(g_view.mode == kViewModeEjected);
}

static void CheckHorizonRow(uint16_t y, uint16_t boundary, uint8_t left_color,
                            uint8_t right_color) {
  uint16_t x;

  for (x = 0; x < 320; ++x) {
    uint8_t expected = x < boundary ? left_color : right_color;

    if (FakeDisplayPixel(x, y) != expected) {
      printf("horizon (%u,%u): got %u, expected %u\n", (unsigned)x, (unsigned)y,
             (unsigned)FakeDisplayPixel(x, y), (unsigned)expected);
      ++failures;
      return;
    }
  }
}

// The horizon banked by 0x80 (22.5 degrees): where the sky (13) meets the
// ground (11) on some of its rows, the first and the last one included.
static void CheckOriginalHorizon(void) {
  memset(&g_view, 0, sizeof(g_view));
  g_view.viewport.right_x = 319;
  g_view.viewport.center_y = 98;
  g_view.viewport.bottom_y_exclusive = 200;
  g_view.camera.roll_idx = 0x0080;
  SetupVideoAndBuildScanlineTable(kVideoModeVga);
  FakeDisplayReset();
  PlanarBegin(319, 199);
  ViewDrawHorizon();

  // Historical capture from the original: a2f0..a60e. The rows were chosen to
  // include plain sky, plain ground and the fractions of the sloping edge.
  CheckHorizonRow(31, 320, 13, 13);
  CheckHorizonRow(32, 319, 13, 11);
  CheckHorizonRow(65, 240, 13, 11);
  CheckHorizonRow(66, 237, 13, 11);
  CheckHorizonRow(67, 235, 13, 11);
  CheckHorizonRow(98, 160, 13, 11);
  CheckHorizonRow(99, 157, 13, 11);
  CheckHorizonRow(163, 2, 13, 11);
  CheckHorizonRow(164, 320, 11, 11);
}

// The 19 dots on the ground, as the original drew them.
static uint8_t ExpectedGroundDot(uint16_t x, uint16_t y) {
  static const PlanarPoint kPixels[19] = {
      {160, 148}, {32, 123},  {160, 123}, {288, 123}, {75, 114},
      {160, 114}, {245, 114}, {32, 110},  {96, 110},  {160, 110},
      {224, 110}, {288, 110}, {7, 108},   {58, 108},  {109, 108},
      {160, 108}, {211, 108}, {262, 108}, {313, 108}};
  uint8_t index;

  for (index = 0; index < 19; ++index) {
    if ((uint16_t)kPixels[index].x == x && (uint16_t)kPixels[index].y == y) {
      return 1;
    }
  }
  return 0;
}

// The dots on the ground that give the pilot a feeling of speed, seen from a
// height of 100 units.
static void CheckOriginalGroundDots(void) {
  uint16_t drawn;
  uint16_t observed;
  uint16_t x;
  uint16_t y;

  memset(&g_player, 0, sizeof(g_player));
  g_player.position.y.i = -100;
  ViewSetup(kViewModeBehindPlane);
  g_view.camera.position = g_player.position;
  g_view.camera.pitch_idx = 0;
  g_view.camera.heading_idx = 0;
  g_view.camera.roll_idx = 0;
  ViewComputeMatrix(&g_view.camera);
  SetupVideoAndBuildScanlineTable(kVideoModeVga);
  FakeDisplayReset();
  PlanarBegin(319, 199);
  ViewDrawGroundDotGrid(1, &drawn);
  CHECK(drawn == 19);

  // Historical capture from the original: DrawGroundDotGrid (a17c..a2ef). All
  // 19 are checked and nothing else may be drawn, so a wrong choice of dots or
  // a wrong edge shows.
  observed = 0;
  for (y = 0; y < 200; ++y) {
    for (x = 0; x < 320; ++x) {
      if (FakeDisplayPixel(x, y) != 0) {
        CHECK(ExpectedGroundDot(x, y));
        CHECK(FakeDisplayPixel(x, y) == 2);
        ++observed;
      }
    }
  }
  CHECK(observed == 19);
}

// The instrument panel's picture is drawn once on each display page. Drawn
// again, it would wipe out the MFDs, which lie on top of it (rows 146..197 of
// its 112..199) and are themselves drawn only when they change.
//
// Conformance oracle: SetupViewportForMode (a726..a77b), which remembers the
// pages in Smc_PanelArtPageMask.
static void CheckPanelStripDrawnOncePerPage(void) {
  memset(&g_display, 0, sizeof(g_display));
  SetupVideoAndBuildScanlineTable(kVideoModeVga);
  memset(&g_player, 0, sizeof(g_player));
  // The cockpit view's picture is at offset 0 (ViewModePanelArtTable, a6a5).
  _fmemset(g_panel_bank, 0xff, kPanelBankSize);
  g_display.active_draw_page = 0;
  FakeDisplayReset();
  ViewSetup(kViewModeCockpit);
  // The picture's corners, and the row above it.
  CHECK(FakeDisplayPixel(0, 112) == 0x0f);
  CHECK(FakeDisplayPixel(319, 199) == 0x0f);
  CHECK(FakeDisplayPixel(0, 111) == 0x00);
  CHECK(g_display.panel_art_page_mask == 1);

  // The same page with other artwork: not drawn again, neither its corner nor
  // the row where an MFD begins.
  _fmemset(g_panel_bank, 0x00, kPanelBankSize);
  ViewSetup(kViewModeCockpit);
  CHECK(FakeDisplayPixel(0, 112) == 0x0f);
  CHECK(FakeDisplayPixel(128, 146) == 0x0f);

  // Another page: drawn.
  g_display.active_draw_page = 1;
  ViewSetup(kViewModeCockpit);
  CHECK(FakeDisplayPixel(0, 112) == 0x00);
  CHECK(g_display.panel_art_page_mask == 3);

  // Clearing the record has it drawn on every page again (a70e).
  ViewClearPanelArtPageMask();
  CHECK(g_display.panel_art_page_mask == 0);
}

// A page on which the panel's picture was just drawn shows no lamps, no gauges
// and no message. Its record must say so, or old readings would stay away until
// they change. Conformance oracle: a765..a77a.
static void CheckPanelStripResetsPageReadouts(void) {
  DrawPageState *page;

  memset(&g_display, 0, sizeof(g_display));
  SetupVideoAndBuildScanlineTable(kVideoModeVga);
  memset(&g_player, 0, sizeof(g_player));
  _fmemset(g_panel_bank, 0xff, kPanelBankSize);
  g_display.active_draw_page = 0;
  page = &g_display.DrawPageStateTable[0];
  page->throttle_bar_level = 7;
  page->fuel_bar_level = 9;
  page->control_readout_state = 0x1234;
  page->system_readout_state = 0x5678;
  page->panel_lamp_state = 0xa5;
  page->message_offset = 0;
  FakeDisplayReset();
  ViewSetup(kViewModeCockpit);
  CHECK(page->throttle_bar_level == 0);
  CHECK(page->fuel_bar_level == 0);
  CHECK(page->control_readout_state == 0);
  CHECK(page->system_readout_state == 0);
  CHECK(page->panel_lamp_state == 0);
  CHECK(page->message_offset == 6);

  // A view without a panel draws no picture and leaves the record alone
  // (PanelHeightTable, a74e..a750).
  page = &g_display.DrawPageStateTable[1];
  g_display.active_draw_page = 1;
  page->throttle_bar_level = 7;
  page->message_offset = 0;
  ViewSetup(kViewModeBehindPlane);
  CHECK(page->throttle_bar_level == 7);
  CHECK(page->message_offset == 0);
}

int main(void) {
  // The panel's picture is read from segment 4.
  g_panel_owner = _fmalloc(kPanelBankSize + kSegmentBindAlignBytes);
  if (g_panel_owner == 0) {
    puts("retal-c view tests: far allocation failed");
    return 1;
  }
  g_panel_bank = AlignParagraph(g_panel_owner);
  BindOneSegment(&g_seg4_segment, g_panel_bank);
  g_entity_owner = _fmalloc(sizeof(Entity) + 2 * kSegmentBindAlignBytes);
  if (g_entity_owner == 0) {
    _ffree(g_entity_owner);
    _ffree(g_panel_owner);
    puts("retal-c view tests: far allocation failed");
    return 1;
  }
  _fmemset(AlignParagraph(g_entity_owner), 0,
           sizeof(Entity) + kSegmentBindAlignBytes);
  BindOneSegment(&g_seg3_segment, AlignParagraph(g_entity_owner));
  CheckOriginalMatrices();
  CheckOriginalCameras();
  CheckEjectedCamera();
  CheckViewKeyMapping();
  CheckOriginalHorizon();
  CheckOriginalGroundDots();
  CheckPanelStripDrawnOncePerPage();
  CheckPanelStripResetsPageReadouts();
  _ffree(g_entity_owner);
  _ffree(g_panel_owner);
  if (failures != 0) {
    printf("retal-c view tests: %u failure(s)\n", failures);
    return 1;
  }
  puts("retal-c view tests passed");
  return 0;
}
