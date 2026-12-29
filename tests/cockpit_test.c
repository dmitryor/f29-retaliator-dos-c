// cockpit_test.c: The cockpit (cockpit.c): the HUD, the panel's gauges, lamps
// and readouts, the three MFDs, the message strip and the overlays of the
// outside views, checked as pixels in the VGA model. The landing rules and the
// eject key (s_player.c) are here too, because each ends in something the
// cockpit draws.
//
// Expected values come from the instructions of the original, cited above each
// test, unless the test says "port-safety", which only pins what this port
// does. Citations without a file name are to cockpit.inc.
//
// A typical scenario clears everything, puts recognisable bytes where the game
// keeps its artwork, sets the few values under test, draws one frame and reads
// pixels back. The MFD windows are 64 pixels by 52 rows from row 146, at x =
// 32, 128 and 224.

#include "cockpit.h"

#include <dos.h>
#include <malloc.h>
#include <stdio.h>
#include <string.h>

#include "m_math.h"
#include "m_segments.h"
#include "fake_display_hardware.h"
#include "golden_canvas.h"
#include "r_frame.h"
#include "r_render3d.h"
#include "v_video.h"
#include "r_view.h"
#include "i_video.h"
#include "s_combat.h"
#include "s_condition.h"
#include "s_entity.h"
#include "s_objects.h"
#include "s_panelmsg.h"
#include "s_player.h"
#include "s_sortie.h"

// This image links the weapon tables (s_combat.c, s_objects.c, s_armament.c)
// and the player's state (s_player.c), but not r_render3d.c. It also holds
// g_view, because the artificial horizon reads the view's camera angles.

static unsigned failures;

#define CHECK(condition)                                               \
  do {                                                                 \
    if (!(condition)) {                                                \
      printf("cockpit test failure at line %u\n", (unsigned)__LINE__); \
      ++failures;                                                      \
    }                                                                  \
  } while (0)

#define CHECK_CANVAS(label, x, y, rows) \
  CHECK(GoldenCanvasCheck(label, x, y, rows))

// The artwork regions, as large as the furthest picture the tests make the
// cockpit read: the noise of a failed MFD, which begins at 0xe400 and starts up
// to 0xcff bytes further on. They are on the far heap because the data group has
// no room for them.
enum {
  kCockpitArtSize = 0xe400 + 0x0d00 + 8 * 52 * 4
};
static uint8_t __far *g_cockpit_art_owner;
static uint8_t __far *g_cockpit_art;
enum {
  kMinimapBankSize = 0x5000,
  kHeadingArtBankSize = 0x4000
};
static uint8_t __far *g_minimap_owner;
static uint8_t __far *g_heading_owner;
static uint8_t __far *g_minimap_bank;
static uint8_t __far *g_heading_art_bank;

// Every scenario starts from cleared state, as the original clears its memory.

// The two halves of a routine that the port has split (D022) are joined here as
// the flight loop joins them (a_fly.c), so the tests cover the original's whole
// routine.
static void UpdateAndDrawPanelMessage(void) {
  CockpitDrawPanelMessage(UpdatePanelMessages());
}

static void CheckGroundContactAndBanner(void) {
  if (CheckGroundContact()) {
    CockpitDrawGroundedBanner();
  }
}

// One press of the eject key, as the flight loop handles it. Returns 0 if the
// press ended the flight, 1 if it only armed the ejection, and 2 if the pilot
// is out and the ejected view is due. (KeyEject, commands.inc 9fb9.)
static uint8_t ApplyEjectKey(void) {
  if (EjectKeyEndsFlight(g_view.mode >= kViewModeEjected)) {
    return 0;
  }
  if (CockpitArmEject()) {
    return 1;
  }
  return EjectKeyConfirm() ? 2 : 0;
}

static void FreshDisplay(void) {
  memset(&g_display, 0, sizeof(g_display));
  SetupVideoAndBuildScanlineTable(kVideoModeVga);
}

static void FreshInputs(void) {
  uint8_t i;

  memset(&g_cockpit, 0, sizeof(g_cockpit));
  memset(&g_flight, 0, sizeof(g_flight));
  memset(&g_player, 0, sizeof(g_player));
  memset(&g_combat, 0, sizeof(g_combat));
  memset(&g_scene, 0, sizeof(g_scene));
  memset(&g_scene_render, 0, sizeof(g_scene_render));
  // White, the HUD colour a flight starts with. (HudColor, session.inc e9ef.)
  g_cockpit.hud_color = 0x0f;
  // The MFD records are not part of the display state cleared above, so they
  // have to be reset by hand.
  CockpitResetMfdPageMasks();
  for (i = 0; i < kMfdCount; ++i) {
    CockpitMfd(i)->mode = 0;
    CockpitMfd(i)->static_seed = 0;
  }
  CockpitResetRadarRange();
}

// Keeps the pitch ladder out of the picture: a temporary instrument fault.
static void HideLadder(void) {
  g_flight.damaged_systems_flags |= kDamagedSysInstruments << 8;
}

// Stands in for r_frame.c's, which would need the renderer and a missile.
static uint16_t missile_views_drawn;
void FlightFrameDrawMissileMfd(void) {
  ++missile_views_drawn;
}

// Fills a picture's bytes with one value. A test changes them between two
// frames to see whether the second frame drew the picture again or left the old
// one standing.
static void FillCockpitArt(uint16_t offset, uint16_t length, uint8_t value) {
  _fmemset(g_cockpit_art + offset, value, length);
}

// The map MFD follows the aircraft east and west: 512 world units move the map
// by one pixel. At the origin the window's corner shows map pixel (40, 46), and
// 0x2000 units further east it shows a pixel 16 further right. Port-safety
// coverage for DrawMfdMapPlain (b8f5..b993), not an original-machine golden.
static void CheckMfdMapPositionWindow(void) {
  uint16_t first_source = (uint16_t)(0x2000 + 46 * 72 + 5 * 4);
  uint16_t shifted_source = (uint16_t)(0x2000 + 46 * 72 + 7 * 4);

  FreshDisplay();
  FreshInputs();
  _fmemset(g_minimap_bank, 0, kMinimapBankSize);
  _fmemset(g_minimap_bank + first_source, 0xff, 4);
  CockpitMfd(kMfdRight)->mode = 3;
  g_flight.player_state_flags = kPlayerStateHudOff;
  FakeDisplayReset();
  CockpitRender();
  CHECK(FakeDisplayPixel(224, 146) == 0x0f);

  FreshDisplay();
  FreshInputs();
  _fmemset(g_minimap_bank, 0, kMinimapBankSize);
  _fmemset(g_minimap_bank + shifted_source, 0xff, 4);
  CockpitMfd(kMfdRight)->mode = 3;
  g_flight.player_state_flags = kPlayerStateHudOff;
  g_player.position.x.i = (int16_t)(0x2000);
  FakeDisplayReset();
  CockpitRender();
  CHECK(FakeDisplayPixel(224, 146) == 0x0f);
}

// Outside the war zone the map goes blank, but the aircraft's marker and
// heading needle are still drawn over it in mode 1, map with heading. Mode 3,
// the plain map, is blank. A port that returned early for the blank map would
// lose the marker.
//
// The three passes are mode 1 inside the war zone, mode 1 outside it, and mode
// 3 outside it. The needle for heading 0 is the vertical run x = 256, y =
// 148..163.
//
// Conformance oracle: DrawMfdMapWithHeading calls the plain map and carries on
// when it returns (b60d..b65d; the blank map is b8eb..b8f2).
static void CheckMfdMapWithHeadingOutOfWarZone(void) {
  uint16_t map_source = (uint16_t)(0x2000 + 46 * 72 + 5 * 4);
  uint8_t pass;

  for (pass = 0; pass < 3; ++pass) {
    FreshDisplay();
    FreshInputs();
    _fmemset(g_minimap_bank, 0, kMinimapBankSize);
    _fmemset(g_minimap_bank + map_source, 0xff, 4);
    _fmemset(g_heading_art_bank, 0, kHeadingArtBankSize);
    _fmemset(g_heading_art_bank + 0x2e9a, 0xff, 2 * 2 * 15);
    CockpitMfd(kMfdRight)->mode = pass == 2 ? 3 : 1;
    g_flight.player_state_flags =
        pass == 0 ? kPlayerStateHudOff
                  : (uint8_t)(kPlayerStateOutOfWarZone | kPlayerStateHudOff);
    FakeDisplayReset();
    CockpitRender();
    // The map itself.
    CHECK(FakeDisplayPixel(224, 146) == (pass == 0 ? 0x0f : 0));
    // The marker, then the needle.
    CHECK(FakeDisplayPixel(248, 164) == (pass == 2 ? 0 : 0x0f));
    CHECK(FakeDisplayPixel(256, 155) == (pass == 2 ? 0 : 0x0f));
  }
}

// A map position that is not on a byte boundary is shifted into place bit by
// bit. Here the window starts at map pixel 81, one bit into its byte. The
// expected bytes are the eight map pixels 81..88 in each plane, worked out from
// the source bytes below. Port-safety coverage for BlitImageInWindow, not an
// original-machine golden.
static void CheckMfdMapPackedColumn(void) {
  uint16_t source_offset = (uint16_t)(0x2000 + 46 * 72 + 10 * 4);
  uint16_t destination_offset = (uint16_t)(146 * DISPLAY_ROW_BYTES + 224 / 8);

  FreshDisplay();
  FreshInputs();
  _fmemset(g_minimap_bank, 0, kMinimapBankSize);
  g_minimap_bank[source_offset] = 0xa5;
  g_minimap_bank[source_offset + 1] = 0x5a;
  g_minimap_bank[source_offset + 2] = 0xf0;
  g_minimap_bank[source_offset + 3] = 0x0f;
  g_minimap_bank[source_offset + 4] = 0x3c;
  g_minimap_bank[source_offset + 5] = 0xc3;
  g_minimap_bank[source_offset + 6] = 0x0f;
  g_minimap_bank[source_offset + 7] = 0xf0;
  CockpitMfd(kMfdRight)->mode = 3;
  g_flight.player_state_flags = kPlayerStateHudOff;
  g_player.position.x.i = (int16_t)(0x5200);  // 41 pixels
  FakeDisplayReset();
  CockpitRender();
  CHECK(FakeDisplayPlanes[0][destination_offset] == 0x4a);
  CHECK(FakeDisplayPlanes[1][destination_offset] == 0xb5);
  CHECK(FakeDisplayPlanes[2][destination_offset] == 0xe0);
  CHECK(FakeDisplayPlanes[3][destination_offset] == 0x1f);
}

// Colours the map's left edge so that a column on the screen tells which map
// pixel it shows: 5 for map pixels 0..7, 1 for 8..15, and 0 beyond.
static void FillMinimapLeftEdgeMarker(void) {
  uint16_t row;

  _fmemset(g_minimap_bank, 0, kMinimapBankSize);
  for (row = 0; row < 144; ++row) {
    uint16_t base = (uint16_t)(0x2000 + row * 72);

    g_minimap_bank[base] = 0xff;
    g_minimap_bank[base + 2] = 0xff;
    g_minimap_bank[base + 4] = 0xff;
  }
}

static void RenderMinimapAtPositionX(uint16_t pos_x_hi) {
  FreshDisplay();
  FreshInputs();
  _fmemset(g_cockpit_art, 0, kCockpitArtSize);
  FillMinimapLeftEdgeMarker();
  CockpitMfd(kMfdRight)->mode = 3;
  g_flight.player_state_flags = kPlayerStateHudOff;
  g_player.position.x.i = (int16_t)(pos_x_hi);
  FakeDisplayReset();
  CockpitRender();
}

// Near the west edge of the war zone the map's left border stands inside the
// window, usually part of the way into a group of eight pixels. That partial
// group must be drawn. Dropping it is an easy mistake: the column is negative
// there, and compared with an unsigned constant it looks far outside the map.
//
// The three positions lie on both sides of a group boundary.
//
// Conformance oracle: ClipBlitToViewport's left clip (display.inc 60a4..60bd),
// which keeps the part-group remainder of a negative column, and the mask it
// selects (5f23, LowBitsMaskTable 605d). The pictures are derived from that
// rule, not captured from this implementation.
static void CheckMfdMapLeftPartialGroup(void) {
  // The window starts at map pixel -2, so the border begins two pixels in.
  static const char *const kPartialInside[] = {
    "..5555555511111111......",
    "..5555555511111111......",
    "..5555555511111111......",
    NULL
  };
  // Map pixel 0 is exactly on the window's left edge.
  static const char *const kFlushLeft[] = {
    "5555555511111111........",
    "5555555511111111........",
    "5555555511111111........",
    NULL
  };
  // Map pixel 0 is eight pixels in. The first group is wholly outside the map
  // and is left clear.
  static const char *const kWholeGroupInside[] = {
    "........5555555511111111",
    "........5555555511111111",
    "........5555555511111111",
    NULL
  };

  // -83 / 2 = -42 pixels.
  RenderMinimapAtPositionX(0xad00);
  CHECK_CANVAS("minimap left bezel partial group", 224, 146, kPartialInside);

  // -80 / 2 = -40 pixels.
  RenderMinimapAtPositionX(0xb000);
  CHECK_CANVAS("minimap left bezel flush", 224, 146, kFlushLeft);

  // -96 / 2 = -48 pixels.
  RenderMinimapAtPositionX(0xa000);
  CHECK_CANVAS("minimap left bezel whole group", 224, 146, kWholeGroupInside);
}

// Colours the map so that its right edge can be told apart: 1 everywhere, and 5
// in the last eight pixels, 136..143, the border with the sector numbers.
static void FillMinimapRightEdgeMarker(void) {
  uint16_t row;

  _fmemset(g_minimap_bank, 0, kMinimapBankSize);
  for (row = 0; row < 144; ++row) {
    uint16_t base = (uint16_t)(0x2000 + row * 72);
    uint8_t group;

    for (group = 0; group < 18; ++group) {
      g_minimap_bank[base + group * 4] = 0xff;
    }
    g_minimap_bank[base + 17 * 4 + 2] = 0xff;
  }
}

static void RenderMinimapRightEdge(uint16_t pos_x_hi) {
  FreshDisplay();
  FreshInputs();
  _fmemset(g_cockpit_art, 0, kCockpitArtSize);
  FillMinimapRightEdgeMarker();
  CockpitMfd(kMfdRight)->mode = 3;
  g_flight.player_state_flags = kPlayerStateHudOff;
  g_player.position.x.i = (int16_t)(pos_x_hi);
  FakeDisplayReset();
  CockpitRender();
}

// The same at the east edge: a group cut off by the map's right border must
// still show the pixels it has. The original has a two-byte patched jump that
// either draws or skips this last column, so skipping it always is a tempting
// misreading.
//
// Both positions keep all 52 rows inside the map and leave seven full groups,
// which is the case that draws the window in one call.
//
// Conformance oracle: @@LeftClipped's trailing column, drawn at display.inc
// 5fcb or skipped at 5fcf by the patch at 5fd2.
static void CheckMfdMapRightPartialGroup(void) {
  // The window starts at map pixel 82. The last group shows map pixels
  // 138..143, and the window's last two pixels are past the map and clear.
  static const char *const kPartialTrailing[] = {
    "11111111111111111111111111111111111111111111111111111155555555..",
    "11111111111111111111111111111111111111111111111111111155555555..",
    "11111111111111111111111111111111111111111111111111111155555555..",
    NULL
  };
  // The window starts at map pixel 88, on a group boundary, so the map's last
  // group is whole and there is no partial column.
  static const char *const kAlignedTrailing[] = {
    "11111111111111111111111111111111111111111111111155555555........",
    "11111111111111111111111111111111111111111111111155555555........",
    "11111111111111111111111111111111111111111111111155555555........",
    NULL
  };

  // 84 / 2 = 42 pixels.
  RenderMinimapRightEdge(0x5400);
  CHECK_CANVAS("minimap right bezel partial group", 224, 146, kPartialTrailing);

  // 96 / 2 = 48 pixels.
  RenderMinimapRightEdge(0x6000);
  CHECK_CANVAS("minimap right bezel aligned", 224, 146, kAlignedTrailing);
}

// Colours the map in stripes eight pixels wide, 3 for the even groups and 1 for
// the odd ones.
static void FillMinimapGroupStripes(void) {
  uint16_t row;

  _fmemset(g_minimap_bank, 0, kMinimapBankSize);
  for (row = 0; row < 144; ++row) {
    uint16_t base = (uint16_t)(0x2000 + row * 72);
    uint8_t group;

    for (group = 0; group < 18; ++group) {
      g_minimap_bank[base + group * 4] = 0xff;
      if ((group & 1) == 0) {
        g_minimap_bank[base + group * 4 + 1] = 0xff;
      }
    }
  }
}

static void RenderMinimapStripes(uint16_t pos_x_hi) {
  FreshDisplay();
  FreshInputs();
  _fmemset(g_cockpit_art, 0, kCockpitArtSize);
  FillMinimapGroupStripes();
  CockpitMfd(kMfdRight)->mode = 3;
  g_flight.player_state_flags = kPlayerStateHudOff;
  g_player.position.x.i = (int16_t)(pos_x_hi);
  FakeDisplayReset();
  CockpitRender();
}

// The usual case, with the map running past both edges of the window. A wrong
// group shifts the picture by eight pixels, and a wrong shift within a group
// moves where the stripes meet.
//
// Conformance oracle: @@LeftClipped with eight full groups and no trailing
// column (display.inc 5fcf, 5fd2).
static void CheckMfdMapFullWidthWindow(void) {
  // The window starts at map pixel 40, the first pixel of an odd group.
  static const char *const kAlignedFull[] = {
    "1111111133333333111111113333333311111111333333331111111133333333",
    "1111111133333333111111113333333311111111333333331111111133333333",
    "1111111133333333111111113333333311111111333333331111111133333333",
    NULL
  };
  // The window starts at map pixel 45, so only three pixels of that group are
  // left.
  static const char *const kShiftedFull[] = {
    "1113333333311111111333333331111111133333333111111113333333311111",
    "1113333333311111111333333331111111133333333111111113333333311111",
    "1113333333311111111333333331111111133333333111111113333333311111",
    NULL
  };

  RenderMinimapStripes(0x0000);
  CHECK_CANVAS("minimap full-width window aligned", 224, 146, kAlignedFull);

  // 10 / 2 = 5 pixels.
  RenderMinimapStripes(0x0a00);
  CHECK_CANVAS("minimap full-width window shifted", 224, 146, kShiftedFull);
}

static void RenderMinimapStripesAt(uint16_t pos_x_hi, uint16_t pos_z_hi) {
  FreshDisplay();
  FreshInputs();
  _fmemset(g_cockpit_art, 0, kCockpitArtSize);
  FillMinimapGroupStripes();
  CockpitMfd(kMfdRight)->mode = 3;
  g_flight.player_state_flags = kPlayerStateHudOff;
  g_player.position.x.i = (int16_t)(pos_x_hi);
  g_player.position.z.i = (int16_t)(pos_z_hi);
  FakeDisplayReset();
  CockpitRender();
}

// Near the north edge the window begins above the map, and the rows without a
// map must be cleared and not left with the old picture. Here that is four
// rows: rows 146..149 are blank and the map's first row is on row 150.
//
// Conformance oracle: DrawMfdMapPlain, which clears (z / 512) - 46 rows
// (b8f5..b96c) and draws the rest.
static void CheckMfdMapClippedRows(void) {
  static const char *const kBlankBand[] = {
    "................................................................",
    "................................................................",
    "................................................................",
    "................................................................",
    NULL
  };
  // The map's first row, with the stripes of the aligned full-width case.
  static const char *const kFirstMapRow[] = {
    "1111111133333333111111113333333311111111333333331111111133333333",
    NULL
  };

  // X stays 0, and 100 / 2 = 50 pixels of Z.
  RenderMinimapStripesAt(0x0000, 0x6400);
  CHECK_CANVAS("minimap clipped rows blank band", 224, 146, kBlankBand);
  CHECK_CANVAS("minimap clipped rows first map row", 224, 150, kFirstMapRow);
}

// The heading needle on the map points the right way: straight up for north,
// left for west (heading 0x200) and up to the left for 45 degrees between them.
// The last one would catch the two ends' coordinates being paired wrongly.
//
// Conformance oracle: DrawMfdMapWithHeading gives DrawLine its ends as BX:CX
// and SI:DI (b60d..b65b).
static void CheckMfdMapHeadingCursor(void) {
  FreshDisplay();
  FreshInputs();
  _fmemset(g_minimap_bank, 0, kMinimapBankSize);
  _fmemset(g_heading_art_bank, 0, kHeadingArtBankSize);
  CockpitMfd(kMfdRight)->mode = 1;
  g_flight.player_state_flags = kPlayerStateHudOff;
  FakeDisplayReset();
  CockpitRender();
  CHECK(FakeDisplayPixel(256, 148) == 0x0f);

  FreshDisplay();
  FreshInputs();
  _fmemset(g_minimap_bank, 0, kMinimapBankSize);
  _fmemset(g_heading_art_bank, 0, kHeadingArtBankSize);
  CockpitMfd(kMfdRight)->mode = 1;
  g_flight.player_state_flags = kPlayerStateHudOff;
  g_player.heading = 0x0200;
  FakeDisplayReset();
  CockpitRender();
  CHECK(FakeDisplayPixel(233, 171) == 0x0f);

  FreshDisplay();
  FreshInputs();
  _fmemset(g_minimap_bank, 0, kMinimapBankSize);
  _fmemset(g_heading_art_bank, 0, kHeadingArtBankSize);
  CockpitMfd(kMfdRight)->mode = 1;
  g_flight.player_state_flags = kPlayerStateHudOff;
  g_player.heading = 0x0100;
  FakeDisplayReset();
  CockpitRender();
  // DrawLine leaves out the last pixel at this end.
  CHECK(FakeDisplayPixel(250, 164) == 0x0f);
  CHECK(FakeDisplayPixel(250, 154) == 0);
}

// The thrust and fuel gauges remember their level for each display page.
// Drawing page 2 sets page 2's levels, with the thrust held at the top of its
// scale, and leaves page 0's alone.
//
// Conformance oracle: DrawGaugeBar (aa45..aa63).
static void CheckGaugeCacheThroughRender(void) {
  FreshDisplay();
  FreshInputs();
  g_display.active_draw_page = 2;
  g_display.DrawPageStateTable[2].throttle_bar_level = 3;
  g_display.DrawPageStateTable[2].fuel_bar_level = 9;
  HideLadder();
  g_flight.engine_thrust = 550;
  g_flight.fuel = 0;
  FakeDisplayReset();
  // 550 / 50 = 11, held at 10.
  CockpitRender();
  CHECK(g_display.DrawPageStateTable[2].throttle_bar_level == 10);
  // An empty tank, down from 9.
  CHECK(g_display.DrawPageStateTable[2].fuel_bar_level == 0);
  CHECK(g_display.DrawPageStateTable[0].throttle_bar_level == 0);
}

// A rising thrust gauge draws one column of four pixels for each new level, two
// pixels apart, all from the same top row.
//
// Conformance oracle: DrawGaugeBar (aa45..aab0) worked by hand for level 0 to
// 2. Both segments take profile 0x0c from ThrustBarConfig (aac3), which is
// colours 6, 13, 6, 2 in BarGaugeSegTable (aab1).
static void CheckGaugeUpPixels(void) {
  FreshDisplay();
  FreshInputs();
  HideLadder();                  // no pitch ladder in the way
  g_flight.engine_thrust = 100;  // level 2
  FakeDisplayReset();
  CockpitRender();
  CHECK(FakeDisplayPixel(67, 120) == 0x6);
  CHECK(FakeDisplayPixel(67, 121) == 0xd);
  CHECK(FakeDisplayPixel(67, 122) == 0x6);
  CHECK(FakeDisplayPixel(67, 123) == 0x2);
  CHECK(FakeDisplayPixel(69, 120) == 0x6);
  CHECK(FakeDisplayPixel(69, 121) == 0xd);
  CHECK(FakeDisplayPixel(69, 122) == 0x6);
  CHECK(FakeDisplayPixel(69, 123) == 0x2);
}

// A falling gauge blanks its columns again from the right, all from the same
// top row. Conformance oracle: DrawGaugeBar's loop down (aa6d..aa7a).
static void CheckGaugeDownErasesPixels(void) {
  FreshDisplay();
  FreshInputs();
  HideLadder();
  g_flight.engine_thrust = 150;  // level 3
  FakeDisplayReset();
  CockpitRender();
  CHECK(FakeDisplayPixel(67, 120) == 0x6);
  CHECK(FakeDisplayPixel(69, 121) == 0xd);
  CHECK(FakeDisplayPixel(71, 122) == 0x5);
  CHECK(FakeDisplayPixel(67, 123) == 0x2);

  g_flight.engine_thrust = 0;  // back to level 0
  CockpitRender();
  CHECK(FakeDisplayPixel(67, 120) == 0);
  CHECK(FakeDisplayPixel(67, 123) == 0);
  CHECK(FakeDisplayPixel(69, 120) == 0);
  CHECK(FakeDisplayPixel(69, 123) == 0);
  CHECK(FakeDisplayPixel(71, 120) == 0);
  CHECK(FakeDisplayPixel(71, 123) == 0);
}

// The fuel gauge's third column takes its colours from the thrust gauge. The
// original's fuel profile has only two bytes for its ten columns, so it reads
// on into the thrust profile that follows it in memory. kGaugeConfigTable keeps
// the two together for this reason.
//
// Conformance oracle: FuelBarConfig and ThrustBarConfig (aac1..aacc).
static void CheckGaugeConfigSpillover(void) {
  FreshDisplay();
  FreshInputs();
  HideLadder();
  g_flight.fuel = 2400;  // 2400 / 800 = level 3
  FakeDisplayReset();
  CockpitRender();
  // Columns 0 and 1: the fuel gauge's own profile, 0x04.
  CHECK(FakeDisplayPixel(67, 126) == 0x4);
  CHECK(FakeDisplayPixel(67, 127) == 0x9);
  CHECK(FakeDisplayPixel(67, 128) == 0xa);
  CHECK(FakeDisplayPixel(67, 129) == 0x4);
  CHECK(FakeDisplayPixel(69, 126) == 0x4);
  CHECK(FakeDisplayPixel(69, 127) == 0x9);
  CHECK(FakeDisplayPixel(69, 128) == 0xa);
  CHECK(FakeDisplayPixel(69, 129) == 0x4);
  // Column 2: 0x0c, the thrust gauge's first byte.
  CHECK(FakeDisplayPixel(71, 126) == 0x6);
  CHECK(FakeDisplayPixel(71, 127) == 0xd);
  CHECK(FakeDisplayPixel(71, 128) == 0x6);
  CHECK(FakeDisplayPixel(71, 129) == 0x2);
}

// With a temporary instrument fault nothing of the pitch ladder is drawn, and
// its label counter is not touched. Conformance oracle: DrawPitchLadder tests
// bit 0x40 of DamagedSystemsFlagsHi before anything else (ae75..ae7a).
static void CheckLadderbarHiddenByInstrumentFault(void) {
  FreshDisplay();
  FreshInputs();
  g_player.pitch = 0;
  g_player.roll = 0x230;
  HideLadder();
  g_display.ladderbar_label_index = 0x55;
  FakeDisplayReset();
  CockpitRender();
  CHECK(g_display.ladderbar_label_index == 0x55);
  CHECK(FakeDisplayPixel(157, 81) == 0);
  CHECK(FakeDisplayPixel(167, 27) == 0);
  CHECK(FakeDisplayPixel(170, 32) == 0);
}

// The pitch ladder in level flight with the wings banked 98 degrees (0x230),
// where only the third of its three rungs is in view, with the label "00" at
// its end. It catches a wrong rotation, a rung step taken along the wrong axis,
// and a label counter that advances only for rungs that are drawn.
//
// The rung runs from (157,82) to (167,26) and its label starts at (167,30).
//
// Conformance oracle: DrawLadderbar (ae75..af6d), worked out separately with
// TrigSin, TrigCos, Imul16Hi and PlanarClipLine, not read from cockpit.c's
// output.
static void CheckLadderbarGeometry(void) {
  FreshDisplay();
  FreshInputs();
  g_player.pitch = 0;
  g_player.roll = 0x230;
  FakeDisplayReset();
  CockpitRender();
  // The counter starts at 17 for level flight and advances for all three rungs,
  // two of which are out of sight.
  CHECK(g_display.ladderbar_label_index == 20);
  // The third rung, clear of the label's rows (30..34).
  CHECK(FakeDisplayPixel(157, 81) == 0x0f);
  CHECK(FakeDisplayPixel(161, 57) == 0x0f);
  CHECK(FakeDisplayPixel(162, 56) == 0x0f);
  CHECK(FakeDisplayPixel(162, 50) == 0);
  CHECK(FakeDisplayPixel(167, 27) == 0x0f);
  // The label's second digit, clear of the rung.
  CHECK(FakeDisplayPixel(170, 31) == 0x0f);
  CHECK(FakeDisplayPixel(170, 32) == 0x0f);
  CHECK(FakeDisplayPixel(170, 33) == 0x0f);
  // Away from both.
  CHECK(FakeDisplayPixel(150, 50) == 0);
}

// With the MFDs switched off each of them becomes an empty rectangle, drawn
// once on each page, while the gauges and the pitch ladder go on working.
//
// Conformance oracle: DrawMfdPanels tests PlayerState_MfdsOff for the MFD
// artwork alone (b37e..b395).
static void CheckMfdsOffLeavesGaugesAndLadderbarRunning(void) {
  FreshDisplay();
  FreshInputs();
  CockpitMfd(kMfdCenter)->mode = 2;
  g_flight.player_state_flags = kPlayerStateMfdsOff;
  g_flight.engine_thrust = 100;  // level 2
  g_player.pitch = 0;
  g_player.roll = 0x230;
  // Artwork for the centre MFD, which must not appear.
  FillCockpitArt(0xd080, 1664, 0xff);
  FakeDisplayReset();
  CockpitRender();

  // The gauges, as in CheckGaugeUpPixels.
  CHECK(g_display.DrawPageStateTable[0].throttle_bar_level == 2);
  CHECK(FakeDisplayPixel(67, 120) == 0x6);
  CHECK(FakeDisplayPixel(67, 121) == 0xd);
  // The pitch ladder.
  CHECK(g_display.ladderbar_label_index == 20);
  CHECK(FakeDisplayPixel(157, 81) == 0x0f);
  // The three rectangles, and no figures in the centre one.
  CHECK(FakeDisplayPixel(32, 146) == 0);
  CHECK(FakeDisplayPixel(128, 146) == 0);
  CHECK(FakeDisplayPixel(224, 146) == 0);
  CHECK(FakeDisplayPixel(152, 185) == 0);
  // Each is marked as drawn, so the next frame leaves it alone.
  CHECK(CockpitMfd(kMfdLeft)->page_mask == 1);
  CHECK(CockpitMfd(kMfdCenter)->page_mask == 1);
  CHECK(CockpitMfd(kMfdRight)->page_mask == 1);
}

// The HUD key and a hit on the instruments each turn off everything inside the
// HUD, but not the MFDs or the gauges. Conformance oracle: ab28..ab35.
static void CheckHudOffAndInstrumentDamageSkipHudBlock(void) {
  uint8_t which;

  for (which = 0; which < 2; ++which) {
    FreshDisplay();
    FreshInputs();
    g_flight.player_state_flags =
        (uint8_t)(which == 0 ? kPlayerStateHudOff : 0);
    g_flight.damaged_systems_flags =
        (uint8_t)(which == 0 ? 0 : kDamagedSysInstruments);
    g_flight.engine_thrust = 100;
    g_player.pitch = 0;
    g_player.roll = 0x230;
    FakeDisplayReset();
    CockpitRender();
    // No pitch ladder.
    CHECK(g_display.ladderbar_label_index == 0);
    CHECK(FakeDisplayPixel(157, 81) == 0);
    // No altitude, airspeed, heading or G-load.
    CHECK(FakeDisplayPixel(204, 49) == 0);
    CHECK(FakeDisplayPixel(96, 49) == 0);
    CHECK(FakeDisplayPixel(152, 12) == 0);
    CHECK(FakeDisplayPixel(92, 82) == 0);
    // The gauges still work.
    CHECK(g_display.DrawPageStateTable[0].throttle_bar_level == 2);
    CHECK(FakeDisplayPixel(67, 120) == 0x6);
  }
}

// Outside the war zone the panel's small radar warning (RWR) scope has nothing
// to show, so its face is drawn once on each display page and then left. The
// second frame must not draw it again, and another page must.
//
// Conformance oracle: a9c7..aa03, which remembers the pages in
// Smc_RwrEmptyPageMask.
static void CheckRwrScopeCachedOutOfWarZone(void) {
  FreshDisplay();
  FreshInputs();
  g_flight.player_state_flags =
      (uint8_t)(kPlayerStateMfdsOff | kPlayerStateHudOff |
                kPlayerStateOutOfWarZone);
  g_display.active_draw_page = 0;

  FillCockpitArt(0xb940, 368, 0xff);
  FakeDisplayReset();
  CockpitRender();
  CHECK(FakeDisplayPixel(224, 115) == 0x0f);
  CHECK(g_display.rwr_empty_page_mask == 1);

  // The same page with other artwork: not drawn again.
  FillCockpitArt(0xb940, 368, 0x00);
  CockpitRender();
  CHECK(FakeDisplayPixel(224, 115) == 0x0f);
  CHECK(g_display.rwr_empty_page_mask == 1);

  // Another page: drawn.
  g_display.active_draw_page = 1;
  CockpitRender();
  CHECK(FakeDisplayPixel(224, 115) == 0x00);
  CHECK(g_display.rwr_empty_page_mask == 3);
}

// Inside the war zone the RWR scope is drawn afresh every frame, so that old
// contacts disappear, and the pages it had marked are forgotten. Conformance
// oracle: a9f2..a9fc.
static void CheckRwrScopeRedrawnInWarZone(void) {
  FreshDisplay();
  FreshInputs();
  g_flight.player_state_flags =
      (uint8_t)(kPlayerStateMfdsOff | kPlayerStateHudOff);
  g_display.rwr_empty_page_mask = 0xff;
  g_display.active_draw_page = 0;

  FillCockpitArt(0xb940, 368, 0xff);
  FakeDisplayReset();
  CockpitRender();
  CHECK(FakeDisplayPixel(224, 115) == 0x0f);
  CHECK(g_display.rwr_empty_page_mask == 0);

  FillCockpitArt(0xb940, 368, 0x00);
  CockpitRender();
  CHECK(FakeDisplayPixel(224, 115) == 0x00);
}

// Checks the VGA model itself: in write mode 2 one byte written colours all
// eight pixels alike. Without this the pixel tests could not tell a store made
// in the wrong mode.
static void CheckWriteModeTwoCollapsesToFlatSpan(void) {
  FakeDisplayReset();
  DisplayHwBeginMasked();
  CHECK(FakeDisplayWriteMode == 2);
  DisplayHwWriteByte(0xa000, 0, 0x0a);
  CHECK(FakeDisplayPixel(0, 0) == 0x0a);
  CHECK(FakeDisplayPixel(4, 0) == 0x0a);
  CHECK(FakeDisplayPixel(7, 0) == 0x0a);
}

// A plain picture is drawn right even if a masked draw before it left the
// adapter in write mode 2, because DisplayHwBeginUnmasked selects mode 0
// itself.
static void CheckBeginUnmaskedRestoresWriteModeZero(void) {
  FakeDisplayReset();
  DisplayHwBeginMasked();
  CHECK(FakeDisplayWriteMode == 2);
  DisplayHwBeginUnmasked();
  CHECK(FakeDisplayWriteMode == 0);
  DisplayHwSelectWritePlane(1);
  DisplayHwWriteByte(0xa000, 0, 0xa5);
  CHECK(FakeDisplayPlanes[1][0] == 0xa5);
  CHECK(FakeDisplayPlanes[0][0] == 0);
  CHECK(FakeDisplayPlanes[2][0] == 0);
  CHECK(FakeDisplayPlanes[3][0] == 0);
}

// The centre MFD's flight report draws its background once on each display
// page, at the MFD's own left edge (x = 128) and not at the column of the
// figures. Conformance oracle: DrawMfdFlightData, MarkMfdDrawnOnPage and
// BlitMfdBackground (b410, b402, b7ef).
static void CheckMfdBackdropCachedPerPage(void) {
  FreshDisplay();
  FreshInputs();
  CockpitMfd(kMfdCenter)->mode = 2;
  g_flight.player_state_flags = kPlayerStateHudOff;
  g_display.active_draw_page = 0;

  FillCockpitArt(0xd080, 1664, 0xff);
  FakeDisplayReset();
  CockpitRender();
  CHECK(FakeDisplayPixel(128, 146) == 0x0f);
  // It ends at the MFD's right edge.
  CHECK(FakeDisplayPixel(191, 146) == 0x0f);
  CHECK(FakeDisplayPixel(127, 146) == 0x00);
  CHECK(FakeDisplayPixel(192, 146) == 0x00);
  CHECK(CockpitMfd(kMfdCenter)->page_mask == 1);
  // The other two MFDs keep their own record. They show the static of a failed
  // display here, which marks the page as well.
  CHECK(CockpitMfd(kMfdLeft)->page_mask == 1);
  CHECK(CockpitMfd(kMfdRight)->page_mask == 1);

  // The same page with other artwork: not drawn again.
  FillCockpitArt(0xd080, 1664, 0x00);
  CockpitRender();
  CHECK(FakeDisplayPixel(128, 146) == 0x0f);

  g_display.active_draw_page = 1;
  CockpitRender();
  CHECK(FakeDisplayPixel(128, 146) == 0x00);
  CHECK(CockpitMfd(kMfdCenter)->page_mask == 3);
}

// The flight report prints four figures from the bottom up: altitude, airspeed,
// thrust and fuel, seven rows apart in red (10). A changed figure must replace
// the old one and not be drawn over it.
//
// A "0" and a "1" are told apart by the third pixel of their top row, which
// only the "0" has.
//
// Conformance oracle: DrawMfdFlightData (b410..b453, the clearing at b41d) and
// the digits of BlitGlyphFont (display.inc 69aa).
static void CheckMfdFlightDataDigits(void) {
  FreshDisplay();
  FreshInputs();
  CockpitMfd(kMfdCenter)->mode = 2;
  g_flight.player_state_flags = kPlayerStateHudOff;
  g_player.position.y.i = -20;
  g_flight.airspeed = 0;
  g_flight.engine_thrust = 50000;
  g_flight.fuel = 0;
  FillCockpitArt(0xd080, 1664, 0xff);
  FakeDisplayReset();
  CockpitRender();
  // Altitude 0 at row 185 and fuel 0 at row 164.
  CHECK(FakeDisplayPixel(154, 185) == 0x0a);
  CHECK(FakeDisplayPixel(154, 164) == 0x0a);
  // Thrust, 50000 / 5 = 10000, at row 171. The "1" leaves its third pixel as
  // the background.
  CHECK(FakeDisplayPixel(152, 171) == 0x0a);
  CHECK(FakeDisplayPixel(154, 171) == 0x0f);

  g_flight.fuel = 10000;
  CockpitRender();
  CHECK(FakeDisplayPixel(154, 185) == 0x0a);
  // Now the fuel begins with "1", and the old "0" is gone.
  CHECK(FakeDisplayPixel(152, 164) == 0x0a);
  CHECK(FakeDisplayPixel(154, 164) == 0);
}

// The missile camera draws its picture only while a missile flies. Each picture
// puts TRACKING LOST off to 50 ticks later, and without a missile that time
// stays as it is. Conformance oracle: DrawMfdMissileCameraPanel (b4cf..b528).
static void CheckMfdMissileCamera(void) {
  uint16_t until;

  FreshDisplay();
  FreshInputs();
  CockpitMfd(kMfdCenter)->mode = 3;
  g_flight.player_state_flags = kPlayerStateHudOff;
  missile_views_drawn = 0;
  g_game_tick = 1000;
  g_scene.player_missile_pool.active.entity_list = (EntityPtr)0x10;
  CockpitRender();
  CHECK(missile_views_drawn == 1);
  CHECK(g_combat.missile_cam_static_until_tick == 1000);
  CHECK(g_combat.missile_cam_tracking_lost_tick == 1050);

  // A camera fault breaks the picture up from the next frame on.
  g_game_tick_periods_elapsed = 0x0020;
  g_flight.damaged_systems_flags = kDamagedSysCamera << 8;
  CockpitRender();
  until = g_combat.missile_cam_static_until_tick;
  CHECK(missile_views_drawn == 2);
  CHECK(until >= 1006 && until <= 1021);
  CHECK(g_combat.missile_cam_tracking_lost_tick == until + 50);
  g_game_tick = until - 1;
  CockpitRender();
  CHECK(missile_views_drawn == 2);
  CHECK(g_combat.missile_cam_static_until_tick == until);

  // The missile is gone. The display stands still until the next change of the
  // noise. The static lasts until the time comes, then black and the text.
  g_game_tick_periods_elapsed = 0;
  g_scene.player_missile_pool.active.entity_list = 0;
  g_game_tick = until + 49;
  FillCockpitArt(0xe400, 0x0d00 + 1664, 0xff);
  CockpitRender();
  CHECK(FakeDisplayPixel(130, 150) == 0);
  g_game_tick_periods_elapsed = 0x0008;
  CockpitRender();
  g_game_tick_periods_elapsed = 0;
  CHECK(missile_views_drawn == 2);
  CHECK(g_combat.missile_cam_static_until_tick == until + 49);
  CHECK(g_combat.missile_cam_tracking_lost_tick == until + 50);
  CHECK(FakeDisplayPixel(130, 150) != 0);
  g_game_tick = until + 50;
  CockpitRender();
  CHECK(FakeDisplayPixel(130, 150) == 0);
  g_game_tick = 0;
}

// Resetting the MFDs makes each of them draw its background again on every
// display page. Conformance oracle: ResetMfdPageMasks (view.inc a713..a71e).
static void CheckResetMfdPageMasks(void) {
  FreshDisplay();
  FreshInputs();
  CockpitMfd(kMfdCenter)->mode = 2;
  g_flight.player_state_flags = kPlayerStateHudOff;
  FakeDisplayReset();
  CockpitRender();
  CHECK(CockpitMfd(kMfdCenter)->page_mask == 1);
  CockpitResetMfdPageMasks();
  CHECK(CockpitMfd(kMfdLeft)->page_mask == 0);
  CHECK(CockpitMfd(kMfdCenter)->page_mask == 0);
  CHECK(CockpitMfd(kMfdRight)->page_mask == 0);
}

// Each MFD page takes its background from its own place in the artwork. Exactly
// one picture is made white in each case, and the MFD must turn white.
// Conformance oracle: the offsets at the callers of BlitMfdBackground (b45c,
// b6aa, b80d, b89b, b418).
static void CheckMfdBackdropSources(void) {
  static const struct {
    uint8_t index;
    uint8_t mode;
    uint16_t source_offset;
    uint16_t x;
  } cases[] = {
      {kMfdLeft, 1, 0xdd80, 0x20},   {kMfdLeft, 2, 0xd700, 0x20},
      {kMfdLeft, 3, 0xca00, 0x20},   {kMfdCenter, 1, 0xc380, 0x80},
      {kMfdCenter, 2, 0xd080, 0x80},
  };
  uint8_t i;

  for (i = 0; i < sizeof(cases) / sizeof(cases[0]); ++i) {
    FreshDisplay();
    FreshInputs();
    g_flight.player_state_flags = kPlayerStateHudOff;
    CockpitMfd(cases[i].index)->mode = cases[i].mode;
    FillCockpitArt(cases[i].source_offset, 1664, 0xff);
    FakeDisplayReset();
    CockpitRender();
    CHECK(FakeDisplayPixel(cases[i].x, 146) == 0x0f);
  }
}

// An MFD's key steps through its pages 1, 3, 2 and round again, and has the
// display drawn afresh. A failed display (0) and one showing the eject prompt
// (bit 7) keep their page. Conformance oracle: commands.inc 9df9..9e19.
static void CheckMfdCycle(void) {
  MfdPanel *mfd;

  CockpitResetMfdPageMasks();
  mfd = CockpitMfd(kMfdLeft);
  mfd->mode = 1;
  mfd->page_mask = 7;
  CockpitCycleMfd(kMfdLeft);
  CHECK(mfd->mode == 3);
  CHECK(mfd->page_mask == 0);
  CockpitCycleMfd(kMfdLeft);
  CHECK(mfd->mode == 2);
  CockpitCycleMfd(kMfdLeft);
  CHECK(mfd->mode == 1);

  mfd->mode = 0;
  mfd->page_mask = 7;
  CockpitCycleMfd(kMfdLeft);
  CHECK(mfd->mode == 0);
  CHECK(mfd->page_mask == 0);
  mfd->mode = 0x81;
  CockpitCycleMfd(kMfdLeft);
  CHECK(mfd->mode == 0x81);
}

// The radar range key steps from the longest range down to the shortest and
// round again, unless the range selector is damaged. The range is read here as
// its shift, 9 down to 6. Conformance oracle: KeyCycleRadarRange and
// SetRadarScopeRange (commands.inc 9f42, 9f56).
static void CheckRadarRangeCycle(void) {
  CockpitResetRadarRange();
  CHECK(CockpitRadarScopeShift() == 9);
  g_flight.damaged_systems_flags = 0;
  CockpitCycleRadarRange();
  CHECK(CockpitRadarScopeShift() == 8);
  g_flight.damaged_systems_flags = 0;
  CockpitCycleRadarRange();
  CHECK(CockpitRadarScopeShift() == 7);
  g_flight.damaged_systems_flags = 0;
  CockpitCycleRadarRange();
  CHECK(CockpitRadarScopeShift() == 6);
  g_flight.damaged_systems_flags = 0;
  CockpitCycleRadarRange();
  CHECK(CockpitRadarScopeShift() == 9);
  g_flight.damaged_systems_flags = kDamagedSysRadarFault;
  CockpitCycleRadarRange();
  CHECK(CockpitRadarScopeShift() == 9);
}

// The all-round radar shows its range, "20", and a sweeping needle. With
// stealth on it shows static instead, which here is blank because the artwork
// is.
//
// Conformance oracle: DrawMfdRadarAllRound (b803..b849). The pictures are
// derived from the font (BlitGlyphFont) and from DrawLine (plot.inc 098c) for
// tick 0, when the needle points straight up; they are not captured.
static void CheckRadarAllRoundNeedleAndDigits(void) {
  static const char *const kRangeDigits20[] = {
      "AAA.AAA.",
      "..A.A.A.",
      "AAA.A.A.",
      "A...A.A.",
      "AAA.AAA.",
      NULL};
  static const char *const kUpwardNeedle[] = {
      ".5.", ".5.", ".5.", ".5.", ".5.", ".5.", ".5.", ".5.", ".5.", ".5.",
      ".5.", ".5.", ".5.", ".5.", ".5.", ".5.", ".5.", ".5.", ".5.", ".5.",
      ".5.", "...",
      NULL};
  static const char *const kBlankDigits[] = {
      "........", "........", "........", "........", "........", NULL};
  static const char *const kBlankNeedle[] = {
      "...", "...", "...", "...", "...", "...", "...", "...", "...", "...",
      "...", "...", "...", "...", "...", "...", "...", "...", "...", "...",
      "...", "...",
      NULL};

  FreshDisplay();
  FreshInputs();
  g_flight.player_state_flags = kPlayerStateHudOff;
  CockpitMfd(kMfdLeft)->mode = 1;
  FillCockpitArt(0xdd80, 1664, 0x00);
  FakeDisplayReset();
  CockpitRender();
  CHECK_CANVAS("all-round radar digits 20", 0x24, 0xbf, kRangeDigits20);
  CHECK_CANVAS("all-round radar needle", 0x3f, 0x97, kUpwardNeedle);

  FreshDisplay();
  FreshInputs();
  g_flight.player_state_flags = kPlayerStateHudOff;
  g_flight.panel_lamp_flags = 0x02;
  CockpitMfd(kMfdLeft)->mode = 1;
  _fmemset(g_cockpit_art, 0, kCockpitArtSize);
  FakeDisplayReset();
  CockpitRender();
  CHECK_CANVAS("radar stealth skips digits", 0x24, 0xbf, kBlankDigits);
  CHECK_CANVAS("radar stealth skips needle", 0x3f, 0x97, kBlankNeedle);
}

// The target display plots the locked target as a white dot on its horizon
// line, but only with an air-to-air weapon selected and the radar working. Here
// the target is straight ahead, so the dot is in the middle, at (64,172).
//
// Conformance oracle: DrawMfdTargetIntel (b69d..b7c9). With the wings level the
// horizon reaches 15 pixels to either side.
static void CheckTargetIntelProjection(void) {
  static const char *const kHorizonWithLock[] = {
      ".................................",
      ".555555555555555F555555555555555.",
      ".................................",
      NULL};
  static const char *const kHorizonWithoutLock[] = {
      ".................................",
      ".5555555555555555555555555555555.",
      ".................................",
      NULL};
  uint8_t __far *owner;
  uint8_t __far *aligned;
  EntityPtr target;

  owner = _fmalloc(0x100 + kSegmentBindAlignBytes);
  CHECK(owner != 0);
  if (owner == 0) {
    return;
  }
  aligned = AlignParagraph(owner);
  BindOneSegment(&g_seg3_segment, aligned);
  target = (EntityPtr)0x10;
  {
    uint8_t __based(RETAL_SEG3_SEGMENT) *bytes =
        (uint8_t __based(RETAL_SEG3_SEGMENT) *)(uint16_t)target;
    uint16_t index;

    for (index = 0; index < sizeof(Entity); ++index) {
      bytes[index] = 0;
    }
  }
  target->view.z.i = 0x40;
  target->obj_class = kEntityClassMig29;

  FreshDisplay();
  FreshInputs();
  g_flight.player_state_flags = kPlayerStateHudOff;
  g_combat.selected_weapon = 0;
  g_combat.active_target = target;
  CockpitMfd(kMfdLeft)->mode = 2;
  FillCockpitArt(0xd700, 1664, 0x00);
  FakeDisplayReset();
  CockpitRender();
  CHECK_CANVAS("target intel lock blip", 0x30, 0xab, kHorizonWithLock);

  FreshDisplay();
  FreshInputs();
  g_flight.player_state_flags = kPlayerStateHudOff;
  g_combat.selected_weapon = 5;
  g_combat.active_target = target;
  CockpitMfd(kMfdLeft)->mode = 2;
  FillCockpitArt(0xd700, 1664, 0x00);
  FakeDisplayReset();
  CockpitRender();
  CHECK_CANVAS("target intel skips non-A2A", 0x30, 0xab, kHorizonWithoutLock);

  FreshDisplay();
  FreshInputs();
  g_flight.player_state_flags = kPlayerStateHudOff;
  g_combat.selected_weapon = 0;
  g_flight.damaged_systems_flags = kDamagedSysRadar;
  g_combat.active_target = target;
  CockpitMfd(kMfdLeft)->mode = 2;
  FillCockpitArt(0xd700, 1664, 0x00);
  FakeDisplayReset();
  CockpitRender();
  CHECK_CANVAS("target intel skips targeting damage", 0x30, 0xab,
               kHorizonWithoutLock);
  _ffree(owner);
  BindOneSegment(&g_seg3_segment, 0);
}

// With nobody near, the RWR scope still draws its face, and the THREAT lamp
// stays off. Conformance oracle: a9ff..aa1e.
static void CheckRwrScopeWithoutContacts(void) {
  static const char *const kEmptyScope[] = {
      "................................",
      "................................",
      "................................",
      "................................",
      "................................",
      "................................",
      "................................",
      "................................",
      "................................",
      "................................",
      "................................",
      "................................",
      "................................",
      "................................",
      "................................",
      "................................",
      "................................",
      "................................",
      "................................",
      "................................",
      "................................",
      "................................",
      "................................",
      NULL};

  FreshDisplay();
  FreshInputs();
  g_flight.player_state_flags = kPlayerStateHudOff;
  FillCockpitArt(0xb940, 368, 0x00);
  FakeDisplayReset();
  CockpitRender();
  CHECK_CANVAS("threat scope, empty face", 224, 115, kEmptyScope);
  CHECK((g_display.DrawPageStateTable[0].panel_lamp_state & kPanelLampThreat) ==
        0);
}

// The HUD's three figures stand in their places: altitude at (204,49), airspeed
// at (96,49) and heading at (152,12). They belong to the HUD, not to an MFD.
// Conformance oracle: ab46..ab60.
static void CheckHudReadouts(void) {
  FreshDisplay();
  FreshInputs();
  HideLadder();                 // no pitch ladder in the way
  g_player.position.y.i = -20;  // on the ground: altitude 0
  g_flight.airspeed = 0;
  g_player.heading = 0;  // north
  FakeDisplayReset();
  CockpitRender();

  // Altitude "00000" at (204, 49).
  CHECK(FakeDisplayPixel(204, 49) == 0x0f);
  CHECK(FakeDisplayPixel(206, 49) == 0x0f);
  CHECK(FakeDisplayPixel(207, 49) == 0);
  CHECK(FakeDisplayPixel(205, 51) == 0);  // inside the 0
  // Airspeed "00000" at (96, 49).
  CHECK(FakeDisplayPixel(96, 49) == 0x0f);
  CHECK(FakeDisplayPixel(97, 51) == 0);
  // Heading tick "0000" at (152, 12).
  CHECK(FakeDisplayPixel(152, 12) == 0x0f);
}

// Outside the war zone the HUD flashes VECTOR ... FOR WAR ZONE, even with the
// HUD switched off. Conformance oracle: DrawHudReadouts (aae2..aafa), which
// shows it while bit 5 of the tick is set.
static void CheckVectorForWarZonePrompt(void) {
  FreshDisplay();
  FreshInputs();
  HideLadder();
  g_flight.player_state_flags =
      (uint8_t)(kPlayerStateOutOfWarZone | kPlayerStateHudOff);
  g_cockpit.game_tick_snapshot = 0x20;
  FakeDisplayReset();
  CockpitRender();
  // The V of VECTOR.
  CHECK(FakeDisplayPixel(112, 23) == 0x0f);
  // The F of FOR WAR ZONE, which has a column of its own.
  CHECK(FakeDisplayPixel(160, 23) == 0x0f);

  FreshDisplay();
  FreshInputs();
  HideLadder();
  g_flight.player_state_flags =
      (uint8_t)(kPlayerStateOutOfWarZone | kPlayerStateHudOff);
  FakeDisplayReset();
  CockpitRender();
  CHECK(FakeDisplayPixel(112, 23) == 0);
}

// Between VECTOR and FOR WAR ZONE stands the heading, in degrees, that leads
// back to the map. A pilot just past the north-east corner is sent 225 degrees,
// south-west, and one just past the south-west corner 45.
//
// The second case catches a port that uses only 16 bits of the position: there
// X and Z wrap, and the pilot would be sent further out.
//
// Conformance oracle: DrawHudReadouts (aafb..ab27; bit 16 is taken in at aaff
// and ab0c). Both positions are exactly on the diagonal, where AtanQuadrant
// answers 0x100 without its table (math.inc 1400), so the expected bearings
// follow from the circle of 0x800 alone. The digits are BlitGlyphFont's
// (display.inc 69aa).
static void CheckVectorForWarZoneBearing(void) {
  static const char *const kBearing225[] = {
    "FFF.FFF.FFF.FFF.",
    "F.F...F...F.F...",
    "F.F.FFF.FFF.FF..",
    "F.F.F...F.....F.",
    "FFF.FFF.FFF.FF..",
    NULL
  };
  static const char *const kBearing045[] = {
    "FFF.FFF.F.F.FFF.",
    "F.F.F.F.F.F.F...",
    "F.F.F.F.FFF.FF..",
    "F.F.F.F...F...F.",
    "FFF.FFF...F.FF..",
    NULL
  };

  FreshDisplay();
  FreshInputs();
  HideLadder();
  g_flight.player_state_flags =
      (uint8_t)(kPlayerStateOutOfWarZone | kPlayerStateHudOff);
  g_cockpit.game_tick_snapshot = 0x20;
  // One unit past the map's north-east corner.
  g_player.position.x.i = (int16_t)(0x8000);
  g_player.position.z.i = (int16_t)(0x8000);
  FakeDisplayReset();
  CockpitRender();
  CHECK_CANVAS("war-zone return bearing 0225", 140, 23, kBearing225);

  FreshDisplay();
  FreshInputs();
  HideLadder();
  g_flight.player_state_flags =
      (uint8_t)(kPlayerStateOutOfWarZone | kPlayerStateHudOff);
  // One unit past the south-west corner: -32769 in 17 bits.
  g_cockpit.game_tick_snapshot = 0x20;
  g_player.position.x.i = (int16_t)(0x7fff);
  g_player.position.z.i = (int16_t)(0x7fff);
  g_flight.position_x_top = 0xff;
  g_flight.position_z_top = 0xff;
  FakeDisplayReset();
  CockpitRender();
  CHECK_CANVAS("war-zone return bearing 0045", 140, 23, kBearing045);
}

// The HUD names the sector of the war zone the aircraft is over, and nothing
// outside it. The south-west corner is sector 1A. Conformance oracle:
// EncodeSectorCode (abb1..abbb) and DrawHudReadouts (ab88..abb0).
static void CheckHudSectorCode(void) {
  FreshDisplay();
  FreshInputs();
  HideLadder();
  g_player.position.x.i = (int16_t)(0x8000);
  g_player.position.z.i = (int16_t)(0x8000);
  FakeDisplayReset();
  CockpitRender();
  // The S of SECTOR, then the sector's letter.
  CHECK(FakeDisplayPixel(144, 97) == 0x0f);
  CHECK(FakeDisplayPixel(176, 97) == 0x0f);

  FreshDisplay();
  FreshInputs();
  HideLadder();
  g_flight.player_state_flags = kPlayerStateOutOfWarZone;
  FakeDisplayReset();
  CockpitRender();
  CHECK(FakeDisplayPixel(144, 97) == 0);
  CHECK(FakeDisplayPixel(176, 97) == 0);
}

// The HUD shows the G-load with a sign and one decimal: 12 is "G +1.2" and -5
// is "G -0.5". Conformance oracle: DrawHudReadouts (ab63..ab88) and the digits
// of BlitGlyphFont.
static void CheckHudGReadout(void) {
  FreshDisplay();
  FreshInputs();
  HideLadder();
  g_flight.load_factor = 12;
  FakeDisplayReset();
  CockpitRender();
  // The G, the upper half of the plus sign, the 1 and the right side of the 2.
  CHECK(FakeDisplayPixel(92, 82) == 0x0f);
  CHECK(FakeDisplayPixel(101, 83) == 0x0f);
  CHECK(FakeDisplayPixel(104, 82) == 0x0f);
  CHECK(FakeDisplayPixel(114, 84) == 0x0f);

  FreshDisplay();
  FreshInputs();
  HideLadder();
  g_flight.load_factor = -5;
  FakeDisplayReset();
  CockpitRender();
  // A minus sign has no upper half. Then the 0 and the left side of the 5.
  CHECK(FakeDisplayPixel(101, 83) == 0);
  CHECK(FakeDisplayPixel(101, 84) == 0x0f);
  CHECK(FakeDisplayPixel(104, 82) == 0x0f);
  CHECK(FakeDisplayPixel(112, 84) == 0x0f);
  CHECK(FakeDisplayPixel(114, 84) == 0);
}

// The HUD's frame is drawn twice, one pixel apart: first in the colour left by
// the caller, then a light grey (12) line around that. Its top edge stops eight
// pixels short at each end, where the corner sprites go.
//
// Conformance oracle: PolyProgHudFrame (0bd5) decoded by hand as
// ExecPolyDrawProgramAtSi runs it (plot.inc 0a72).
static void CheckHudFrame(void) {
  FreshDisplay();
  FreshInputs();
  HideLadder();  // keep the Ladderbar out of the frame area
  FakeDisplayReset();
  // In flight the first pass is black, because the overlay sets colour 0 first
  // (fly.inc f258). White makes it visible here.
  DisplayHwSetFillColor(0x0f);
  CockpitRender();

  // First pass: the top edge.
  CHECK(FakeDisplayPixel(96, 7) == 0x0f);
  CHECK(FakeDisplayPixel(223, 7) == 0x0f);
  // The gaps for the corner sprites.
  CHECK(FakeDisplayPixel(95, 7) == 0);
  CHECK(FakeDisplayPixel(224, 7) == 0);
  // The uprights. A steep line leaves out its last pixel, so they end at row
  // 103, while a flat line includes it, which is why the top edge reaches
  // column 223. The difference is the original's.
  CHECK(FakeDisplayPixel(88, 16) == 0x0f);
  CHECK(FakeDisplayPixel(88, 103) == 0x0f);
  CHECK(FakeDisplayPixel(231, 60) == 0x0f);
  CHECK(FakeDisplayPixel(88, 15) == 0);
  CHECK(FakeDisplayPixel(88, 104) == 0);

  // Second pass: the same edges one pixel further out.
  CHECK(FakeDisplayPixel(96, 6) == 0x0c);
  CHECK(FakeDisplayPixel(223, 6) == 0x0c);
  CHECK(FakeDisplayPixel(87, 60) == 0x0c);
  CHECK(FakeDisplayPixel(232, 60) == 0x0c);
  // Outside the frame.
  CHECK(FakeDisplayPixel(86, 60) == 0);
  CHECK(FakeDisplayPixel(233, 60) == 0);
}

// The heading, the airspeed and the altitude each stand in an outlined box.
// Conformance oracle: PolyProgHudReadoutBoxes (0bfc): 22x8 at (148,10), and
// 26x8 at (92,47) and (200,47).
static void CheckHudReadoutBoxes(void) {
  FreshDisplay();
  FreshInputs();
  HideLadder();
  FakeDisplayReset();
  CockpitRender();

  // The heading's box, (148,10) to (170,18).
  CHECK(FakeDisplayPixel(148, 10) == 0x0f);
  CHECK(FakeDisplayPixel(170, 10) == 0x0f);
  CHECK(FakeDisplayPixel(148, 18) == 0x0f);
  CHECK(FakeDisplayPixel(170, 18) == 0x0f);
  CHECK(FakeDisplayPixel(160, 10) == 0x0f);  // top edge
  // Inside the box, below the digits (rows 12..16): it is not filled.
  CHECK(FakeDisplayPixel(160, 17) == 0);
  CHECK(FakeDisplayPixel(171, 14) == 0);  // past the right edge

  // The airspeed's box, (92,47) to (118,55), and the altitude's, (200,47) to
  // (226,55).
  CHECK(FakeDisplayPixel(92, 47) == 0x0f);
  CHECK(FakeDisplayPixel(118, 55) == 0x0f);
  CHECK(FakeDisplayPixel(200, 47) == 0x0f);
  CHECK(FakeDisplayPixel(226, 55) == 0x0f);
  CHECK(FakeDisplayPixel(105, 51) == 0);
}

// The HUD frame's rounded corners and its bottom cap are sprites with a mask,
// so that the sky shows through around them. The bottom cap has an even width,
// which the original draws with another routine, and that one pairs the columns
// with their planes in opposite order.
//
// Conformance oracle: DrawHudFrameAndReadouts's three descriptors (a99e..a9b8)
// and the routines at display.inc 6680 and 6703. A descriptor's offset is
// scaled by 5/4, because a sprite has five bytes where a plain picture has four
// (66b9..66bf).
static void CheckHudFrameSprites(void) {
  uint16_t scaled;
  uint16_t i;

  FreshDisplay();
  FreshInputs();
  HideLadder();

  // The top left corner: 8 pixels by 9 rows, stored at 0x4004 * 5/4.
  scaled = (uint16_t)(0x4004u + (0x4004u >> 2));
  _fmemset(g_cockpit_art + scaled, 0, 9 * 5);
  for (i = 0; i < 9; ++i) {
    uint16_t cell = (uint16_t)(scaled + i * 5);

    g_cockpit_art[cell] = 0xc0;      // mask: only the two left pixels
    g_cockpit_art[cell + 1] = 0xff;  // plane 0
    g_cockpit_art[cell + 2] = 0xff;  // plane 1
    g_cockpit_art[cell + 3] = 0x00;  // plane 2
    g_cockpit_art[cell + 4] = 0x00;  // plane 3
  }
  FakeDisplayReset();
  DisplayHwSetFillColor(0x0f);  // pass 1 of the frame, as in CheckHudFrame
  CockpitRender();

  // Planes 0 and 1 give colour 3, in the gap of the frame's top edge.
  CHECK(FakeDisplayPixel(88, 7) == 0x03);
  CHECK(FakeDisplayPixel(89, 7) == 0x03);
  CHECK(FakeDisplayPixel(88, 15) == 0x03);
  // Masked out: untouched, not painted black.
  CHECK(FakeDisplayPixel(90, 7) == 0x00);
  // Below the sprite.
  CHECK(FakeDisplayPixel(88, 16) == 0x0f);  // the frame's upright starts here

  // The bottom cap: 144 pixels by 8 rows, stored at 0x35b0 * 5/4. The same
  // source byte lands in plane 1 in the even groups and in plane 2 in the odd
  // ones.
  scaled = (uint16_t)(0x35b0u + (0x35b0u >> 2));
  for (i = 0; i < 18 * 8; ++i) {
    uint16_t cell = (uint16_t)(scaled + i * 5);

    g_cockpit_art[cell] = 0xff;      // mask
    g_cockpit_art[cell + 1] = 0x00;  // cleared from the plane that is ANDed
    g_cockpit_art[cell + 2] = 0xff;
    g_cockpit_art[cell + 3] = 0x00;
    g_cockpit_art[cell + 4] = 0x00;
  }
  FakeDisplayReset();
  CockpitRender();
  CHECK(FakeDisplayPixel(88, 104) == 0x02);   // group 0
  CHECK(FakeDisplayPixel(96, 104) == 0x04);   // group 1, reversed planes
  CHECK(FakeDisplayPixel(231, 111) == 0x04);  // group 17, last row
  CHECK(FakeDisplayPixel(232, 104) == 0x00);  // past the cap
}

// A warning lamp is drawn only when it changes, green (5) when lit and grey (1)
// when not. The lamp here is the fourth, bit 3, at (32,117). Conformance
// oracle: DrawPanelLampsAndReadouts (af80..afe9) and PanelLampTable's entry 3
// (b104).
static void CheckPanelLamps(void) {
  FreshDisplay();
  FreshInputs();
  g_flight.player_state_flags = kPlayerStateMfdsOff | kPlayerStateHudOff;
  g_flight.panel_lamp_flags = 0x08;
  _fmemset(g_heading_art_bank, 0, kHeadingArtBankSize);
  _fmemset(g_heading_art_bank + 0x2288, 0xff, 3 * 5 * 2);
  FakeDisplayReset();
  CockpitRender();
  CHECK(g_display.DrawPageStateTable[0].panel_lamp_state == 0x08);
  CHECK(FakeDisplayPixel(32, 117) == 5);

  // Still lit: not drawn again, although its artwork has gone.
  _fmemset(g_heading_art_bank + 0x2288, 0, 3 * 5 * 2);
  CockpitRender();
  CHECK(FakeDisplayPixel(32, 117) == 5);

  // Switched off: drawn again, unlit.
  _fmemset(g_heading_art_bank + 0x2288, 0xff, 3 * 5 * 2);
  g_flight.panel_lamp_flags = 0;
  CockpitRender();
  CHECK(g_display.DrawPageStateTable[0].panel_lamp_state == 0);
  CHECK(FakeDisplayPixel(32, 117) == 1);
}

// The four control lamps show gear, flaps, brakes and autopilot, one below the
// other. Here the gear has jammed (red), the flaps are out at too high a speed
// (amber), and the brakes and the autopilot are on (green). A lamp is drawn
// only when it changes.
//
// Conformance oracle: the states are packed two bits each, gear lowest (fly.inc
// f14a..f167), and drawn by DrawPackedReadoutPanels (b048..b0c4). A lamp is
// 24x11 pixels with a label of 24x5 over it, which checks that width and height
// are not swapped (display.inc 663a..6673, 67da..681e). The frame goes through
// CockpitRenderView, as in flight.
static void CheckControlReadouts(void) {
  FreshDisplay();
  FreshInputs();
  g_flight.player_state_flags = kPlayerStateMfdsOff | kPlayerStateHudOff;
  g_flight.landing_gear_flags = 0x07;
  g_flight.flaps_flags = 0x06;
  g_flight.brakes_flags = 0x02;
  g_flight.autopilot_flags = 0x02;
  _fmemset(g_heading_art_bank, 0, kHeadingArtBankSize);
  _fmemset(g_heading_art_bank + 0x20a8, 0xff, 0x84);
  _fmemset(g_heading_art_bank + 0x212c, 0xff, 0x84);
  _fmemset(g_heading_art_bank + 0x22d0, 0xff, 4 * 0x1e);
  FakeDisplayReset();
  g_view.hide_external_view_text = 0;
  CockpitRenderView(kViewModeCockpit);
  CHECK(g_display.DrawPageStateTable[0].control_readout_state == 0x5b);
  CHECK(FakeDisplayPixel(0, 0x9d) == 0x0a);
  // The edges of the lamp, and of the label on it.
  CHECK(FakeDisplayPixel(23, 0x9d) == 0x0a);
  CHECK(FakeDisplayPixel(24, 0x9d) == 0);
  CHECK(FakeDisplayPixel(0, 0xa1) == 0x0a);
  CHECK(FakeDisplayPixel(0, 0xa2) == 0x0f);
  CHECK(FakeDisplayPixel(0, 0xa4) == 0x0f);
  CHECK(FakeDisplayPixel(0, 0xa8) == 9);
  CHECK(FakeDisplayPixel(0, 0xb3) == 5);
  CHECK(FakeDisplayPixel(0, 0xbe) == 5);

  // The autopilot's lamp has not changed: not drawn again, although its artwork
  // has gone.
  _fmemset(g_heading_art_bank + 0x22d0 + 3 * 0x1e, 0, 0x1e);
  g_view.hide_external_view_text = 0;
  CockpitRenderView(kViewModeCockpit);
  CHECK(FakeDisplayPixel(0, 0xbe) == 5);

  // Switched off: drawn again, unlit.
  _fmemset(g_heading_art_bank + 0x22d0 + 3 * 0x1e, 0xff, 0x1e);
  g_flight.autopilot_flags = 0;
  g_view.hide_external_view_text = 0;
  CockpitRenderView(kViewModeCockpit);
  CHECK(g_display.DrawPageStateTable[0].control_readout_state == 0x1b);
  CHECK(FakeDisplayPixel(0, 0xbe) == 1);
}

// The HUD lists the controls that are in use, each on a line of its own: gear,
// flaps, brakes, autopilot. A jammed one is not listed. Conformance oracle:
// DrawWeaponAndSystemStatus (abbc..abe8), rows 82, 88, 94 and 100 from column
// 200.
static void CheckFlightControlStatus(void) {
  FreshDisplay();
  FreshInputs();
  g_flight.player_state_flags = kPlayerStateMfdsOff;
  HideLadder();
  g_flight.landing_gear_flags = 0x02;
  FakeDisplayReset();
  g_view.hide_external_view_text = 0;
  CockpitRenderView(kViewModeCockpit);
  CHECK(FakeDisplayPixel(200, 82) == 0x0f);
  CHECK(FakeDisplayPixel(200, 88) == 0);
  CHECK(FakeDisplayPixel(200, 94) == 0);

  FreshDisplay();
  FreshInputs();
  g_flight.player_state_flags = kPlayerStateMfdsOff;
  HideLadder();
  g_flight.flaps_flags = 0x03;
  FakeDisplayReset();
  g_view.hide_external_view_text = 0;
  CockpitRenderView(kViewModeCockpit);
  CHECK(FakeDisplayPixel(200, 88) == 0);

  FreshDisplay();
  FreshInputs();
  g_flight.player_state_flags = kPlayerStateMfdsOff;
  HideLadder();
  g_flight.autopilot_flags = 0x02;
  FakeDisplayReset();
  g_view.hide_external_view_text = 0;
  CockpitRenderView(kViewModeCockpit);
  CHECK(FakeDisplayPixel(200, 100) == 0x0f);
}

static uint16_t CountBlackPixels(uint16_t left, uint16_t top, uint16_t right,
                                 uint16_t bottom) {
  uint16_t count = 0;
  uint16_t x;
  uint16_t y;

  for (y = top; y <= bottom; ++y) {
    for (x = left; x <= right; ++x) {
      if (FakeDisplayPixel(x, y) == 0) {
        ++count;
      }
    }
  }
  return count;
}

static uint16_t CountColorPixels(uint16_t left, uint16_t top, uint16_t right,
                                 uint16_t bottom, uint8_t color) {
  uint16_t count = 0;
  uint16_t x;
  uint16_t y;

  for (y = top; y <= bottom; ++y) {
    for (x = left; x <= right; ++x) {
      if (FakeDisplayPixel(x, y) == color) {
        ++count;
      }
    }
  }
  return count;
}

// The message strip on the panel shows one message at a time. The lowest slot
// that is live wins, however late another was posted. These cases catch a
// reversed priority, a message that comes back after its time, an unsigned
// comparison of times, the strip showing in other views, and a strip that is
// redrawn although nothing changed.
//
// Conformance oracle: ShowPanelMessage (b134..b1b6). The strip here is rows
// 135..139 in green (5).
static void CheckPanelMessages(void) {
  uint16_t slot;

  FreshDisplay();
  FreshInputs();
  g_game_tick = 1000;

  // RETURN TO BASE is posted later than OUT OF WAR ZONE, but its slot is lower.
  ClearPanelMessages();
  PostPanelMessage(kPanelMessageOutOfWarZone, 100);
  PostPanelMessage(kPanelMessageReturnToBase, 100);
  FakeDisplayReset();
  g_view.mode = kViewModeCockpit;
  UpdateAndDrawPanelMessage();
  CHECK(CountColorPixels(132, 135, 187, 139, 5) != 0);

  // No other view draws the strip, not even the cockpit without its panel.
  FreshDisplay();
  ClearPanelMessages();
  PostPanelMessage(kPanelMessageReturnToBase, 100);
  FakeDisplayReset();
  g_view.mode = kViewModeCockpitNoPanel;
  UpdateAndDrawPanelMessage();
  CHECK(CountColorPixels(132, 135, 187, 139, 5) == 0);

  // The same winner twice is drawn once. The screen is wiped in between to show
  // that.
  FreshDisplay();
  ClearPanelMessages();
  PostPanelMessage(kPanelMessageReturnToBase, 100);
  g_view.mode = kViewModeCockpit;
  UpdateAndDrawPanelMessage();
  FakeDisplayReset();
  g_view.mode = kViewModeCockpit;
  UpdateAndDrawPanelMessage();
  CHECK(CountColorPixels(132, 135, 187, 139, 5) == 0);

  // Once the message has run out the strip is cleared. Every slot that has
  // expired is moved up to the present tick, so that it cannot come alive again
  // when the clock wraps (b136..b148).
  FreshDisplay();
  ClearPanelMessages();
  PostPanelMessage(kPanelMessageReturnToBase, 100);
  g_view.mode = kViewModeCockpit;
  UpdateAndDrawPanelMessage();
  g_game_tick = 1100;
  FakeDisplayReset();
  g_view.mode = kViewModeCockpit;
  UpdateAndDrawPanelMessage();
  CHECK(CountColorPixels(132, 135, 187, 139, 5) == 0);
  for (slot = 0; slot < kPanelMessageSlotCount; ++slot) {
    CHECK(g_panel_message_expiry[slot] == 1100);
  }

  // Damaged communications blank the strip at once, for 0x4000 ticks (164
  // seconds) (b14b..b154, b175).
  FreshDisplay();
  g_game_tick = 1000;
  ClearPanelMessages();
  PostPanelMessage(kPanelMessageReturnToBase, 100);
  g_flight.damaged_systems_flags = kDamagedSysComms;
  g_view.mode = kViewModeCockpit;
  UpdateAndDrawPanelMessage();
  CHECK(g_panel_message_expiry[kPanelMessageBlank] ==
        (uint16_t)(1000 + 0x4000));
  CHECK(CountColorPixels(132, 135, 187, 139, 5) == 0);

  // Bit 8 of the damage flags makes the strip cut out now and then: each time
  // the clock passes a multiple of 128 ticks it is blanked for 39 to 102 ticks.
  // Only then is a random number drawn, because an extra one would change
  // everything that follows (b15b..b171).
  ClearPanelMessages();
  PostPanelMessage(kPanelMessageReturnToBase, 100);
  g_flight.damaged_systems_flags = 0x0100;
  g_game_tick_periods_elapsed = 0;
  g_last_random = 0x1234;
  g_view.mode = kViewModeCockpit;
  UpdateAndDrawPanelMessage();
  CHECK(g_panel_message_expiry[kPanelMessageBlank] == 1000);
  CHECK(g_last_random == 0x1234);
  g_game_tick_periods_elapsed = 0x0080;
  g_view.mode = kViewModeCockpit;
  UpdateAndDrawPanelMessage();
  CHECK(g_last_random == 0x5582);
  CHECK(g_panel_message_expiry[kPanelMessageBlank] ==
        (uint16_t)((0x5582 & 0x3f) + 0x27 + 1000));
  CHECK(CountColorPixels(132, 135, 187, 139, 5) == 0);

  // Slots 0 to 2 come before the blank slot, so nothing cuts them out.
  FreshDisplay();
  FreshInputs();
  g_game_tick = 1000;
  ClearPanelMessages();
  PostPanelMessage(kPanelMessageScramble, 100);
  g_panel_message_expiry[kPanelMessageBlank] = (uint16_t)(1000 + 50);
  FakeDisplayReset();
  g_view.mode = kViewModeCockpit;
  UpdateAndDrawPanelMessage();
  CHECK(CountColorPixels(120, 135, 199, 139, 5) != 0);
  ClearPanelMessages();
}

// The outside views have a line of text along the top that the player can hide.
// The screen starts white, so the black text can be counted.
static void CheckExternalViewCaptionToggle(void) {
  FreshDisplay();
  FreshInputs();
  FakeDisplayReset();
  _fmemset(FakeDisplayPlanes, 0xff, sizeof(FakeDisplayPlanes));
  g_view.hide_external_view_text = 0;
  CockpitRenderView(kViewModeFullScreen);
  CHECK(CountBlackPixels(0, 0, 319, 5) != 0);

  FakeDisplayReset();
  _fmemset(FakeDisplayPlanes, 0xff, sizeof(FakeDisplayPlanes));
  g_view.hide_external_view_text = 0xff;
  CockpitRenderView(kViewModeFullScreen);
  CHECK(CountBlackPixels(0, 0, 319, 5) == 0);
}

// The satellite view keeps its reticles when the text is hidden. Conformance
// oracle: DrawSatelliteHud runs PlotVmProgramSatelliteReticles (plot.inc 0b64)
// before it looks at the option (ad98..adaf).
static void CheckSatelliteReticlesStayVisible(void) {
  FreshDisplay();
  FreshInputs();
  FakeDisplayReset();
  _fmemset(FakeDisplayPlanes, 0xff, sizeof(FakeDisplayPlanes));
  g_view.hide_external_view_text = 0xff;
  CockpitRenderView(kViewModeSatellite);
  CHECK(FakeDisplayPixel(27, 7) == 0);
  CHECK(FakeDisplayPixel(293, 7) == 0);
  CHECK(FakeDisplayPixel(7, 29) == 0);
  CHECK(FakeDisplayPixel(313, 29) == 0);
  CHECK(FakeDisplayPixel(152, 35) == 0);
  CHECK(FakeDisplayPixel(159, 42) == 0);
  CHECK(FakeDisplayPixel(100, 99) == 0);
  CHECK(FakeDisplayPixel(160, 155) == 0);
}

// The HUD shows one sight for each kind of weapon: a stencil for the cannon,
// another for the air-to-air missiles, and crossed lines for the rest. In the
// view without the panel it stands 84 rows lower, stencils included.
//
// Conformance oracle: DrawWeaponSightAndTargetBox (ac92..acdd) and
// DrawCockpitHudNoPanel (a979..a98d).
static void CheckWeaponSightFollowsNoPanelBias(void) {
  // An air-to-air missile and the cannon. Both stencils cover column 150 at row
  // 50, or at row 134 without the panel.
  static const uint8_t kStencilSlots[2] = {0, 9};
  uint8_t index;

  for (index = 0; index < 3; ++index) {
    FreshDisplay();
    FreshInputs();
    _fmemset(g_heading_art_bank, 0, kHeadingArtBankSize);
    _fmemset(g_heading_art_bank + 0x2420, 0xff, 4 * 0x17 * 2);
    _fmemset(g_heading_art_bank + 0x24d8, 0xff, 6 * 0x25 * 2);
    g_flight.player_state_flags = kPlayerStateMfdsOff;
    if (index == 2) {
      // The Maverick, an air-to-ground missile: a line down column 160, and no
      // stencil beside it.
      g_combat.selected_weapon = 5;
      FakeDisplayReset();
      CockpitRenderView(kViewModeCockpitNoPanel);
      CHECK(FakeDisplayPixel(150, 134) == 0);
      CHECK(FakeDisplayPixel(160, 134) == 0x0f);
      CHECK(FakeDisplayPixel(160, 50) == 0);
      continue;
    }
    g_combat.selected_weapon = kStencilSlots[index];

    FakeDisplayReset();
    CockpitRenderView(kViewModeCockpit);
    CHECK(FakeDisplayPixel(150, 50) == 0x0f);
    CHECK(FakeDisplayPixel(150, 134) == 0);

    FakeDisplayReset();
    CockpitRenderView(kViewModeCockpitNoPanel);
    CHECK(FakeDisplayPixel(150, 50) == 0);
    CHECK(FakeDisplayPixel(150, 134) == 0x0f);
  }
}

// Without the panel the whole HUD moves down by 84 rows, frame and heading box
// included. Conformance oracle: DrawCockpitHudNoPanel (a979..a994).
static void CheckNoPanelHudRelocation(void) {
  FreshDisplay();
  FreshInputs();
  HideLadder();
  FakeDisplayReset();
  g_view.hide_external_view_text = 0;
  CockpitRenderView(kViewModeCockpitNoPanel);
  // The frame's outer, light grey line. The inner one is black here, the colour
  // the overlay starts with.
  CHECK(FakeDisplayPixel(96, 90) == 0x0c);
  CHECK(FakeDisplayPixel(96, 6) == 0);
  CHECK(FakeDisplayPixel(148, 94) == 0x0f);
}

// Looking back shows the canopy and the pilot as three sprites, 88 rows lower
// without the panel. Conformance oracle: DrawRearViewSprites and
// DrawRearViewSpritesNoPanel (a93b..a978).
static void CheckRearViewCanopyAndPilot(void) {
  FreshDisplay();
  FreshInputs();
  _fmemset(g_cockpit_art, 0xff, 0x4000);
  FakeDisplayReset();
  g_view.hide_external_view_text = 0;
  CockpitRenderView(kViewModeCockpitRear);
  // All the artwork is 0xff, so the sprites come out white. That includes the
  // plane that is ANDed with the screen: in read mode 1, which the original
  // leaves on, the AND reads 0xff and not what is on the screen (display.inc
  // 6743).
  CHECK(FakeDisplayPixel(88, 2) == 0x0f);
  CHECK(FakeDisplayPixel(64, 35) == 0x0f);
  CHECK(FakeDisplayPixel(40, 66) == 0x0f);

  FakeDisplayReset();
  g_view.hide_external_view_text = 0;
  CockpitRenderView(kViewModeCockpitRearNoPanel);
  CHECK(FakeDisplayPixel(88, 2) == 0);
  CHECK(FakeDisplayPixel(88, 90) == 0x0f);
  CHECK(FakeDisplayPixel(64, 123) == 0x0f);
  CHECK(FakeDisplayPixel(40, 154) == 0x0f);
}

// One frame of the landing rules and their banner, for a living pilot in
// theatre 0.
static void RunCheckGroundContact(uint8_t view_mode, uint8_t mission_id) {
  g_flight_exit_event = 0;
  g_player_alive_flag = 1;
  g_current_theatre = 0;
  g_current_mission_id = mission_id;
  g_collision_disable_flags = 0;
  g_view.mode = view_mode;
  CheckGroundContactAndBanner();
}

// A good landing: slow, level and with the gear down, on airstrip 1 of theatre
// 0 at (21438, 4994), the only base near there that can be landed at. Each case
// then spoils one thing.
static void ResetLandingState(FlightModelState *state) {
  FreshDisplay();
  FreshInputs();
  memset(state, 0, sizeof(*state));
  g_player.position.x.i = 21438;
  g_player.position.z.i = 4994;
  g_player.position.y.i = -0x14;
  state->airspeed = 0x0100;
  state->landing_gear_flags = 2;
}

// What makes touching the ground a landing, a landing fault or a crash. Most
// limits are tried on both sides, so that a wrong sign, a lost wrap of an angle
// or a fault mistaken for a crash is caught.
//
// Conformance oracle: CheckGroundContact (collision.inc 9460..9592) with the
// airbase table (data_cseg.inc ff2c).
static void CheckGroundContactGates(void) {
  // One unit above the ground is in the air, and ends the roll along the runway
  // (946c).
  ResetLandingState(&g_flight);
  g_flight.player_state_flags = kPlayerStateOnRunway;
  g_player.position.y.i = -0x15;
  RunCheckGroundContact(0, kMissionZuluAlert);
  CHECK(g_flight_exit_event == 0);
  CHECK((g_flight.player_state_flags & kPlayerStateOnRunway) == 0);

  // With critical damage even a perfect landing is a crash (9474).
  ResetLandingState(&g_flight);
  g_flight.damaged_systems_flags = kDamagedSysCritical;
  RunCheckGroundContact(0, kMissionZuluAlert);
  CHECK(g_flight_exit_event == kFlightExitGroundCrash);

  // The strip is 300 units wide. It reaches a long way to one side of the
  // airbase's reference point along Z and only 50 units to the other
  // (948b..94a2).
  ResetLandingState(&g_flight);
  g_player.position.x.i = (int16_t)(21438 + 0x96);
  RunCheckGroundContact(0, kMissionZuluAlert);
  CHECK(g_flight_exit_event == 0);
  ResetLandingState(&g_flight);
  g_player.position.x.i = (int16_t)(21438 - 0x96);
  RunCheckGroundContact(0, kMissionZuluAlert);
  CHECK(g_flight_exit_event == kFlightExitGroundCrash);
  ResetLandingState(&g_flight);
  g_player.position.z.i = (int16_t)(4994 - 0x9f5);
  RunCheckGroundContact(0, kMissionZuluAlert);
  CHECK(g_flight_exit_event == 0);
  ResetLandingState(&g_flight);
  g_player.position.z.i = (int16_t)(4994 - 0x9f6);
  RunCheckGroundContact(0, kMissionZuluAlert);
  CHECK(g_flight_exit_event == kFlightExitGroundCrash);

  // The wings must be level to within 0x1c (5 degrees), the limit itself
  // allowed on one side only. A contact that passes clears the raw roll
  // (94c2..94d0).
  ResetLandingState(&g_flight);
  g_player.roll = 0x001a;
  g_flight.roll_raw = 0x1234;
  RunCheckGroundContact(0, kMissionZuluAlert);
  CHECK(g_flight_exit_event == 0);
  CHECK(g_flight.roll_raw == 0);
  ResetLandingState(&g_flight);
  g_player.roll = 0x001c;
  RunCheckGroundContact(0, kMissionZuluAlert);
  CHECK(g_flight_exit_event == kFlightExitGroundCrash);
  ResetLandingState(&g_flight);
  g_player.roll = 0x07e4;
  RunCheckGroundContact(0, kMissionZuluAlert);
  CHECK(g_flight_exit_event == 0);
  ResetLandingState(&g_flight);
  g_player.roll = 0x07e2;
  RunCheckGroundContact(0, kMissionZuluAlert);
  CHECK(g_flight_exit_event == kFlightExitGroundCrash);

  // The nose may be up or down by a sixteenth of the airspeed, which stops
  // counting at 0x370 (94d6..94f7).
  ResetLandingState(&g_flight);
  g_flight.airspeed = 0x0370;
  g_player.pitch = 0x0036;
  RunCheckGroundContact(0, kMissionZuluAlert);
  CHECK(g_flight_exit_event == 0);
  ResetLandingState(&g_flight);
  g_flight.airspeed = 0x0370;
  g_player.pitch = 0x0038;
  RunCheckGroundContact(0, kMissionZuluAlert);
  CHECK(g_flight_exit_event == kFlightExitGroundCrash);
  ResetLandingState(&g_flight);
  g_flight.airspeed = 0x0370;
  g_player.pitch = 0x07ca;
  RunCheckGroundContact(0, kMissionZuluAlert);
  CHECK(g_flight_exit_event == 0);
  ResetLandingState(&g_flight);
  g_flight.airspeed = 0x0100;
  g_player.pitch = 0x0012;
  RunCheckGroundContact(0, kMissionZuluAlert);
  CHECK(g_flight_exit_event == kFlightExitGroundCrash);
  // Rolling along the runway allows any pitch (94b1).
  ResetLandingState(&g_flight);
  g_flight.airspeed = 0x0100;
  g_player.pitch = 0x0012;
  g_flight.player_state_flags = kPlayerStateOnRunway;
  RunCheckGroundContact(0, kMissionZuluAlert);
  CHECK(g_flight_exit_event == 0);

  // Touching down slower than 0x28 is a crash, but only at first contact
  // (9500).
  ResetLandingState(&g_flight);
  g_flight.airspeed = 0x0027;
  RunCheckGroundContact(0, kMissionZuluAlert);
  CHECK(g_flight_exit_event == kFlightExitGroundCrash);
  ResetLandingState(&g_flight);
  g_flight.airspeed = 0x0028;
  RunCheckGroundContact(0, kMissionZuluAlert);
  CHECK(g_flight_exit_event == 0);
  CHECK((g_flight.player_state_flags & kPlayerStateOnRunway) != 0);

  // Brakes against a thrust of 350, or more than 0xa30 of airspeed, is a
  // landing fault. Gear that is up or jammed is a crash (950c..952a).
  ResetLandingState(&g_flight);
  g_flight.brakes_flags = kFlightControlExtended;
  g_flight.engine_thrust = 0x015e;
  RunCheckGroundContact(0, kMissionZuluAlert);
  CHECK(g_flight_exit_event == kFlightExitLandingFault);
  ResetLandingState(&g_flight);
  g_flight.brakes_flags = kFlightControlExtended;
  g_flight.engine_thrust = 0x015d;
  RunCheckGroundContact(0, kMissionZuluAlert);
  CHECK(g_flight_exit_event == 0);
  ResetLandingState(&g_flight);
  g_flight.landing_gear_flags = 0;
  RunCheckGroundContact(0, kMissionZuluAlert);
  CHECK(g_flight_exit_event == kFlightExitGroundCrash);
  ResetLandingState(&g_flight);
  g_flight.landing_gear_flags = 3;
  RunCheckGroundContact(0, kMissionZuluAlert);
  CHECK(g_flight_exit_event == kFlightExitGroundCrash);
  ResetLandingState(&g_flight);
  g_flight.airspeed = 0x0a31;
  RunCheckGroundContact(0, kMissionZuluAlert);
  CHECK(g_flight_exit_event == kFlightExitLandingFault);
  ResetLandingState(&g_flight);
  g_flight.airspeed = 0x0a30;
  RunCheckGroundContact(0, kMissionZuluAlert);
  CHECK(g_flight_exit_event == 0);

  // Stopped on the strip: the banner says how to end the flight, in the two
  // forward cockpit views only, at row 0x17, or 0x6b without the panel. Only an
  // aircraft already rolling can get here, because touching down this slowly is
  // a crash (9531..9592).
  ResetLandingState(&g_flight);
  g_flight.airspeed = 0;
  g_flight.player_state_flags = kPlayerStateOnRunway;
  FakeDisplayReset();
  RunCheckGroundContact(5, kMissionZuluAlert);
  CHECK(g_flight_exit_event == 0);
  CHECK(FakeDisplayPixel(0x70, 0x17) == 0);
  CHECK(FakeDisplayPixel(0x70, 0x6b) == 0);
  ResetLandingState(&g_flight);
  g_flight.airspeed = 0;
  g_flight.player_state_flags = kPlayerStateOnRunway;
  FakeDisplayReset();
  RunCheckGroundContact(kViewModeCockpitNoPanel, kMissionZuluAlert);
  CHECK(FakeDisplayPixel(0x70, 0x6b) == 0x0f);
  ResetLandingState(&g_flight);
  g_flight.airspeed = 0;
  g_flight.player_state_flags = kPlayerStateOnRunway;
  FakeDisplayReset();
  RunCheckGroundContact(0, kMissionZuluAlert);
  CHECK(FakeDisplayPixel(0x70, 0x17) == 0x0f);
  // Now the eject key ends the flight, as a landing and not an ejection
  // (a01b..a029).
  g_flight_exit_event = 0;
  g_game_tick = 0x0010;
  g_current_mission_id = kMissionZuluAlert;
  g_flight.damaged_systems_flags = 0;
  g_flight.player_state_flags = 0;
  g_flight.position_x_top = 0;
  g_flight.position_z_top = 0;
  g_view.mode = 0;
  CHECK(ApplyEjectKey() == 0);
  CHECK(g_flight_exit_event == kFlightExitEndedOnGround);
  // With the mission complete the banner is longer and starts at column 0x5c
  // (955b..9561).
  ResetLandingState(&g_flight);
  g_flight.airspeed = 0;
  g_flight.player_state_flags =
      (uint8_t)(kPlayerStateOnRunway | kPlayerStateMissionComplete);
  FakeDisplayReset();
  RunCheckGroundContact(0, kMissionZuluAlert);
  CHECK(FakeDisplayPixel(0x5c, 0x17) == 0x0f);

  // Port-safety: with ground collisions switched off (/N, an option of the
  // port) a crash is not reported.
  {
    ResetLandingState(&g_flight);
    g_flight.landing_gear_flags = 0;
    FreshDisplay();
    FreshInputs();
    g_flight_exit_event = 0;
    g_current_mission_id = kMissionZuluAlert;
    g_player_alive_flag = 1;
    g_current_theatre = 0;
    g_collision_disable_flags = kCollisionDisableGround;
    g_view.mode = 0;
    CheckGroundContactAndBanner();
    CHECK(g_flight_exit_event == 0);
  }
  g_flight_exit_event = 0;
}

// Ejecting takes two presses of the eject key. The first puts the eject prompt
// on all three MFDs and gives the pilot 0x100 ticks (2.6 seconds). The second
// ejects and records the damage and the position for the debrief. A third,
// under the parachute, ends the flight.
//
// Conformance oracle: KeyEject (commands.inc 9fb9..a037). Its branch for an
// aircraft that has landed is tested in CheckGroundContactGates.
static void CheckDoubleEscEject(void) {
  uint8_t eject;

  g_flight_exit_event = 0;
  CockpitMfd(kMfdLeft)->mode = 1;
  CockpitMfd(kMfdCenter)->mode = 1;
  CockpitMfd(kMfdRight)->mode = 1;
  CockpitMfd(kMfdLeft)->page_mask = 7;
  g_game_tick = 0x0010;
  g_current_mission_id = kMissionZuluAlert;
  g_flight.damaged_systems_flags = 0;
  g_flight.player_state_flags = 0;
  g_flight.position_x_top = 0;
  g_flight.position_z_top = 0;
  g_view.mode = kViewModeCockpit;
  eject = ApplyEjectKey();
  CHECK(eject == 1);
  CHECK(CockpitMfd(kMfdLeft)->mode == 0x81);
  CHECK(CockpitMfd(kMfdCenter)->mode == 0x81);
  CHECK(CockpitMfd(kMfdRight)->mode == 0x81);
  CHECK(CockpitMfd(kMfdLeft)->page_mask == 0);
  g_game_tick = 0x0011;
  g_current_mission_id = kMissionZuluAlert;
  g_flight.damaged_systems_flags = 0x2a2a;
  g_flight.player_state_flags = 0;
  g_flight.position_x_top = 1;
  g_flight.position_z_top = 2;
  g_view.mode = kViewModeCockpit;
  // The damage is the low byte as it stands. The position is packed into one
  // byte with bit 16 of X in bit 7 and bit 16 of Z in bit 6. Here only X's is
  // set (9fd9..9fe9).
  eject = ApplyEjectKey();
  CHECK(eject == 2);
  CHECK(g_debrief_eject_damage_flags == 0x2a);
  CHECK(g_debrief_ejection_map_bits == 0x80);
  CHECK(g_flight_exit_event == 0);
  g_game_tick = 0x0012;
  g_current_mission_id = kMissionZuluAlert;
  g_flight.damaged_systems_flags = 0;
  g_flight.player_state_flags = 0;
  g_flight.position_x_top = 0;
  g_flight.position_z_top = 0;
  g_view.mode = kViewModeEjected;
  CHECK(ApplyEjectKey() == 0);
  CHECK(g_flight_exit_event == 1);
  // Of several events in one flight the highest number is kept (a02b..a034).
  RaiseFlightExitEvent(7);
  RaiseFlightExitEvent(5);
  CHECK(g_flight_exit_event == 7);
  RaiseFlightExitEvent(9);
  CHECK(g_flight_exit_event == 9);
  g_flight_exit_event = 0;

  // If the second press does not come in time, the displays go back to their
  // pages.
  CockpitMfd(kMfdLeft)->mode = 1;
  CockpitMfd(kMfdCenter)->mode = 1;
  CockpitMfd(kMfdRight)->mode = 1;
  g_game_tick = 0x0010;
  g_current_mission_id = kMissionZuluAlert;
  g_flight.damaged_systems_flags = 0;
  g_flight.player_state_flags = 0;
  g_flight.position_x_top = 0;
  g_flight.position_z_top = 0;
  g_view.mode = kViewModeCockpit;
  CHECK(ApplyEjectKey() == 1);
  CockpitTickEjectArm();
  CHECK(CockpitMfd(kMfdLeft)->mode == 0x81);
  g_game_tick = 0x0111;
  CockpitTickEjectArm();
  CHECK(CockpitMfd(kMfdLeft)->mode == 0x01);
  CHECK(CockpitMfd(kMfdCenter)->mode == 0x01);
  CHECK(CockpitMfd(kMfdRight)->mode == 0x01);
  // The prompt is cleared from each display by itself, even if the three do not
  // agree. The right one decides whether they are drawn afresh.
  CockpitMfd(kMfdLeft)->mode = 0x01;
  CockpitMfd(kMfdCenter)->mode = 0x82;
  CockpitMfd(kMfdRight)->mode = 0x83;
  CockpitMfd(kMfdLeft)->page_mask = 7;
  CockpitMfd(kMfdCenter)->page_mask = 7;
  CockpitMfd(kMfdRight)->page_mask = 7;
  g_game_tick = 0x0112;
  CockpitTickEjectArm();
  CHECK(CockpitMfd(kMfdLeft)->mode == 0x01);
  CHECK(CockpitMfd(kMfdCenter)->mode == 0x02);
  CHECK(CockpitMfd(kMfdRight)->mode == 0x03);
  CHECK(CockpitMfd(kMfdLeft)->page_mask == 0);
  CHECK(CockpitMfd(kMfdCenter)->page_mask == 0);
  CHECK(CockpitMfd(kMfdRight)->page_mask == 0);
}

// With the ejection armed, each MFD alternates every 32 ticks between blank and
// the EJECT panel, by bit 5 of the clock. Conformance oracle: DrawMfdPanels
// @@EjectMode (b39b..b3d4).
static void CheckEjectMfdBanners(void) {
  FreshDisplay();
  FreshInputs();
  g_flight.player_state_flags = kPlayerStateHudOff;
  CockpitMfd(kMfdLeft)->mode = 0x80;
  CockpitMfd(kMfdCenter)->mode = 0x80;
  CockpitMfd(kMfdRight)->mode = 0x80;
  FillCockpitArt(0xb800, 320, 0xff);

  FakeDisplayReset();
  CockpitRender();
  CHECK(FakeDisplayPixel(32, 168) == 0);
  CHECK(FakeDisplayPixel(128, 168) == 0);
  CHECK(FakeDisplayPixel(224, 168) == 0);

  CockpitResetMfdPageMasks();
  g_cockpit.game_tick_snapshot = 0x20;
  FakeDisplayReset();
  CockpitRender();
  CHECK(FakeDisplayPixel(32, 146) == 0);
  CHECK(FakeDisplayPixel(32, 168) == 0x0f);
  CHECK(FakeDisplayPixel(32, 178) == 0);
  CHECK(FakeDisplayPixel(128, 168) == 0x0f);
  CHECK(FakeDisplayPixel(224, 168) == 0x0f);
}

// Under the parachute the screen shows ALTITUDE, EJECTING and the parachute
// with its lines. The altitude is the pilot's and not that of the aircraft
// falling away.
//
// Conformance oracle: DrawEjectedViewOverlay (a8f9..a938).
static void CheckEjectedViewOverlay(void) {
  FreshDisplay();
  FreshInputs();
  g_player.position.y.i = 0;
  g_view.camera.position.y.i = -200;
  _fmemset(g_cockpit_art, 0xff, kCockpitArtSize);
  FakeDisplayReset();
  _fmemset(FakeDisplayPlanes, 0xff, sizeof(FakeDisplayPlanes));
  g_view.hide_external_view_text = 0;
  CockpitRenderView(kViewModeEjected);
  CHECK(FakeDisplayPixel(8, 1) == 0);
  CHECK(FakeDisplayPixel(272, 1) == 0);
  CHECK(CountBlackPixels(44, 1, 63, 5) != 0);
  // The end of the first line from the pilot up to the canopy. A steep line
  // includes this end (plot.inc 096e).
  CHECK(FakeDisplayPixel(120, 45) == 2);

  g_view.camera.position.y.i = (int16_t)0xffec;
  FakeDisplayReset();
  _fmemset(FakeDisplayPlanes, 0xff, sizeof(FakeDisplayPlanes));
  g_view.hide_external_view_text = 0;
  CockpitRenderView(kViewModeEjected);
  // The camera is on the ground, so the figure is 0. In the air it must be
  // another.
  CHECK(CountBlackPixels(44, 1, 63, 5) != 0);
  {
    uint16_t zeros = CountBlackPixels(44, 1, 63, 5);

    g_view.camera.position.y.i = -200;
    FakeDisplayReset();
    _fmemset(FakeDisplayPlanes, 0xff, sizeof(FakeDisplayPlanes));
    g_view.hide_external_view_text = 0;
    CockpitRenderView(kViewModeEjected);
    CHECK(CountBlackPixels(44, 1, 63, 5) != zeros);
  }
}

// Sets the values that the six system lamps depend on, and packs the lamps.
static void PackReadouts(uint16_t damaged_systems_flags, int16_t pos_y_hi,
                         uint16_t engine_thrust, uint16_t fuel) {
  g_flight.damaged_systems_flags = damaged_systems_flags;
  g_player.position.y.i = pos_y_hi;
  g_flight.engine_thrust = engine_thrust;
  g_flight.fuel = fuel;
  CockpitPackSystemStatusReadouts();
}

// The six system lamps, fuel to communications, are packed into one word of
// two-bit codes with the fuel lowest. The engine's code is the odd one: a
// damaged engine reads 3 at any thrust, and 2 never occurs.
//
// Conformance oracle: fly.inc f16b..f1d1, read from the instructions. The
// engine's damage bit is used twice (f1a7..f1b5).
static void CheckSystemStatusReadoutPacker(void) {
  // Nothing damaged, 100 units up, no thrust and 1000 of fuel: the altitude,
  // the engine and the fuel each read 1.
  PackReadouts(0, -100, 0, 1000);
  CHECK((CockpitSystemStatusReadouts() & 0x0fff) == 0x0015);

  // Communications, weapons, radar and engine damaged, 200 units up, thrust on
  // and plenty of fuel: the four damaged systems read 3 and the other two 0.
  PackReadouts(0x000f, -200, 500, 3000);
  CHECK((CockpitSystemStatusReadouts() & 0x0fff) == 0x0fcc);

  // The altitude's and the fuel's codes count the limits that the value is
  // below: 31 units is below all three altitudes, and an empty tank below all
  // three amounts.
  PackReadouts(0, -31, 500, 0);
  CHECK((CockpitSystemStatusReadouts() & 0x0fff) == 0x0033);
}

// Makes the artwork of the lit ARM and RUN lamps white and that of the unlit
// ones black.
static void SeedCueArt(void) {
  _fmemset(g_cockpit_art + 0xb680, 0xff, 4 * 4 * 12);       // ARM, lit
  _fmemset(g_cockpit_art + 0xb740, 0x00, 4 * 4 * 12);       // ARM, unlit
  _fmemset(g_heading_art_bank + 0x1f88, 0xff, 3 * 4 * 12);  // RUN, lit
  _fmemset(g_heading_art_bank + 0x2018, 0x00, 3 * 4 * 12);  // RUN, unlit
}

// The RUN lamp lights while the thrust is below 200, and is drawn only when it
// changes. At exactly 200 it is off. Conformance oracle: af73 for the limit,
// b024..b047 for the drawing.
static void CheckStarterRunLamp(void) {
  FreshDisplay();
  FreshInputs();
  SeedCueArt();
  g_flight.player_state_flags = kPlayerStateMfdsOff;
  PackReadouts(0, -200, 200, 3000);
  FakeDisplayReset();
  _fmemset(FakeDisplayPlanes, 0xff, sizeof(FakeDisplayPlanes));
  CockpitRender();
  CHECK((CockpitSystemStatusReadouts() & kSysReadoutStarterRun) == 0);
  // It was off already, so it is not drawn and the white screen shows through.
  CHECK(FakeDisplayPixel(296, 0x8a) == 15);

  g_flight.engine_thrust = 199;
  FakeDisplayReset();
  _fmemset(FakeDisplayPlanes, 0xff, sizeof(FakeDisplayPlanes));
  CockpitRender();
  CHECK((CockpitSystemStatusReadouts() & kSysReadoutStarterRun) != 0);
  CHECK(FakeDisplayPixel(296, 0x8a) == 15);  // lit
  CHECK(FakeDisplayPixel(319, 0x95) == 15);  // the lamp's last pixel, 24x12
  CHECK(FakeDisplayPixel(295, 0x8a) == 15);  // beside it: still white
  // Packing the six system lamps again must leave the RUN and ARM bits alone
  // (fly.inc f16f).
  PackReadouts(0, -100, 199, 1000);
  CHECK((CockpitSystemStatusReadouts() & 0xf000) == kSysReadoutStarterRun);

  // Back at 200 it goes out, and the unlit lamp is drawn over it.
  g_flight.engine_thrust = 200;
  CockpitRender();
  CHECK((CockpitSystemStatusReadouts() & kSysReadoutStarterRun) == 0);
  CHECK(FakeDisplayPixel(296, 0x8a) == 0);
  CHECK(FakeDisplayPixel(319, 0x95) == 0);
}

// A system lamp that reads 2 flashes, 16 ticks on and 16 off, and one that
// reads 1 or 3 stays lit. Conformance oracle: b122..b133. What is read here is
// the word each page remembers, which holds the lamps after the flashing
// (b056).
static void CheckSystemReadoutBlinkMask(void) {
  FreshDisplay();
  FreshInputs();
  g_flight.player_state_flags = kPlayerStateMfdsOff;
  // 100 of fuel is below 2000 and 500 but not empty: the fuel lamp reads 2.
  PackReadouts(0, -200, 500, 100);
  CHECK((CockpitSystemStatusReadouts() & 0x0fff) == 0x0002);
  g_cockpit.game_tick_snapshot = 0x00;
  FakeDisplayReset();
  CockpitRender();
  CHECK(g_display.DrawPageStateTable[0].system_readout_state == 0x0002);

  FreshDisplay();
  g_cockpit.game_tick_snapshot = 0x10;
  CockpitRender();
  CHECK(g_display.DrawPageStateTable[0].system_readout_state == 0x0000);

  // An empty tank reads 3 and does not flash.
  PackReadouts(0, -200, 500, 0);
  CHECK((CockpitSystemStatusReadouts() & 0x0fff) == 0x0003);
  FreshDisplay();
  g_cockpit.game_tick_snapshot = 0x10;
  CockpitRender();
  CHECK(g_display.DrawPageStateTable[0].system_readout_state == 0x0003);
}

// The ARM lamp says that a missile can be fired now: the locked target is at
// least 400 units away, within the weapon's range, and a missile is free. It is
// worked out again every frame and drawn only when it changes.
//
// Conformance oracle: DrawWeaponSightAndTargetBox (ace6, ad59..ad6a), and
// b002..b023 for the drawing.
static void CheckArmReadyLampCue(void) {
  uint8_t __far *owner;
  uint8_t __far *aligned;
  EntityPtr target;

  owner = _fmalloc(0x100 + kSegmentBindAlignBytes);
  CHECK(owner != 0);
  if (owner == 0) {
    return;
  }
  aligned = AlignParagraph(owner);
  BindOneSegment(&g_seg3_segment, aligned);
  target = (EntityPtr)0x10;
  {
    uint8_t __based(RETAL_SEG3_SEGMENT) *bytes =
        (uint8_t __based(RETAL_SEG3_SEGMENT) *)(uint16_t)target;
    uint16_t index;

    for (index = 0; index < sizeof(Entity); ++index) {
      bytes[index] = 0;
    }
  }

  FreshDisplay();
  FreshInputs();
  SeedCueArt();
  g_flight.player_state_flags = kPlayerStateMfdsOff;
  // Weapon 0, the AIAAM, has a range of 5600 units.
  g_combat.selected_weapon = 0;
  g_combat.active_target = target;
  g_scene.player_missile_pool.free_list = (EntityPtr)0x10;
  PackReadouts(0, -200, 500, 3000);

  // Exactly 400 units is far enough.
  target->view.z.i = 0x0190;
  FakeDisplayReset();
  CockpitRender();
  CHECK((CockpitSystemStatusReadouts() & kSysReadoutMasterArm) != 0);
  CHECK(FakeDisplayPixel(0, 0x8b) == 15);   // lit
  CHECK(FakeDisplayPixel(31, 0x96) == 15);  // the lamp's last pixel, 32x12
  CHECK(FakeDisplayPixel(32, 0x96) == 0);

  // Still lit in the next frame: not drawn again, although its artwork has
  // gone.
  _fmemset(g_cockpit_art + 0xb680, 0x00, 4 * 4 * 12);
  CockpitRender();
  CHECK(FakeDisplayPixel(0, 0x8b) == 15);
  _fmemset(g_cockpit_art + 0xb680, 0xff, 4 * 4 * 12);

  // One unit closer it goes out.
  target->view.z.i = 0x018f;
  CockpitRender();
  CHECK((CockpitSystemStatusReadouts() & kSysReadoutMasterArm) == 0);
  CHECK(FakeDisplayPixel(0, 0x8b) == 0);

  // Far enough again, but no missile is free.
  target->view.z.i = 0x0190;
  g_scene.player_missile_pool.free_list = 0;
  CockpitRender();
  CHECK((CockpitSystemStatusReadouts() & kSysReadoutMasterArm) == 0);

  // Beyond the weapon's range.
  g_scene.player_missile_pool.free_list = (EntityPtr)0x10;
  target->view.z.i = (int16_t)6000;
  CockpitRender();
  CHECK((CockpitSystemStatusReadouts() & kSysReadoutMasterArm) == 0);

  g_combat.active_target = 0;
  g_scene.player_missile_pool.free_list = 0;
  _ffree(owner);
  BindOneSegment(&g_seg3_segment, 0);
}

// When ammunition is spent, the centre MFD is drawn afresh if it is showing the
// weapons, and only then. Conformance oracle: b4b4..b4c0.
static void CheckRepaintLoadoutMfd(void) {
  CockpitResetMfdPageMasks();
  CockpitMfd(kMfdCenter)->mode = 2;
  CockpitMfd(kMfdCenter)->page_mask = 0x05;
  CockpitMfd(kMfdCenter)->static_seed = 0x1234;
  RepaintLoadoutMfd();
  CHECK(CockpitMfd(kMfdCenter)->page_mask == 0x05);

  CockpitMfd(kMfdCenter)->mode = 1;
  RepaintLoadoutMfd();
  CHECK(CockpitMfd(kMfdCenter)->page_mask == 0);
  CHECK(CockpitMfd(kMfdCenter)->static_seed == 0x1234);
  CockpitMfd(kMfdCenter)->mode = 0;
  CockpitMfd(kMfdCenter)->static_seed = 0;
}

// Posting this way has the strip drawn again on all three pages even if the
// same message wins: each page is made to forget what it shows (0xff matches no
// slot). Conformance oracle: b1b8..b1c8.
static void CheckPostPanelMessageAndForceRepaint(void) {
  uint8_t page;

  FreshDisplay();
  for (page = 0; page < DISPLAY_PAGE_COUNT; ++page) {
    g_display.DrawPageStateTable[page].message_offset = 0;
  }
  g_game_tick = 1000;
  ClearPanelMessages();
  PostPanelMessageAndForceRepaint(kPanelMessageEject, 250);
  CHECK(g_panel_message_expiry[kPanelMessageEject] == 1250);
  for (page = 0; page < DISPLAY_PAGE_COUNT; ++page) {
    CHECK(g_display.DrawPageStateTable[page].message_offset == 0xff);
  }
}

// The right MFD's artificial horizon: sky (13) above ground (11) in a small
// window, columns 240..271 and rows 160..186, under a fixed aircraft symbol of
// 48x43 at (232,152). Level, the horizon is 14 rows down.
//
// Conformance oracle: DrawMfdArtificialHorizon (b65e..b69c). The window's place
// on the screen comes from DrawHorizonBands (view.inc a301..a319).
static void CheckMfdArtificialHorizon(void) {
  FreshDisplay();
  FreshInputs();
  memset(&g_view, 0, sizeof(g_view));
  // It shows the angles of the view and not those of the aircraft, which only
  // the pitch ladder uses. So with a level view it is level here, although the
  // aircraft is banked and pitched.
  g_player.pitch = 0x20;
  g_player.roll = 0x30;
  g_flight.engine_thrust = 500;
  g_flight.fuel = 3000;
  CockpitMfd(kMfdRight)->mode = 2;
  // A symbol that is all masked out, to see the horizon by itself.
  _fmemset(g_cockpit_art + 0x32be, 0x00, 43 * 6 * 5);
  FakeDisplayReset();
  CockpitRender();
  CHECK(FakeDisplayPixel(240, 160) == 13);
  CHECK(FakeDisplayPixel(271, 160) == 13);
  CHECK(FakeDisplayPixel(239, 160) == 0);
  CHECK(FakeDisplayPixel(272, 160) == 0);
  CHECK(FakeDisplayPixel(240, 173) == 13);
  CHECK(FakeDisplayPixel(240, 174) == 11);
  CHECK(FakeDisplayPixel(240, 186) == 11);
  CHECK(FakeDisplayPixel(240, 187) == 0);

  // The symbol is drawn over the horizon.
  FreshDisplay();
  CockpitResetMfdPageMasks();
  CockpitMfd(kMfdRight)->mode = 2;
  _fmemset(g_cockpit_art + 0x32be, 0xff, 43 * 6 * 5);
  FakeDisplayReset();
  CockpitRender();
  CHECK(FakeDisplayPixel(232, 152) == 15);
  CHECK(FakeDisplayPixel(279, 194) == 15);
  CHECK(FakeDisplayPixel(231, 152) == 0);
  CHECK(FakeDisplayPixel(280, 194) == 0);
  CHECK(FakeDisplayPixel(232, 195) == 0);
  CockpitMfd(kMfdRight)->mode = 0;
  g_player.pitch = 0;
  g_player.roll = 0;
  _fmemset(g_cockpit_art + 0x32be, 0x00, 43 * 6 * 5);
}

int main(void) {
  SegmentBindings bindings = {0};

  g_cockpit_art_owner = _fmalloc(kCockpitArtSize + kSegmentBindAlignBytes);
  g_minimap_owner = _fmalloc(kMinimapBankSize + kSegmentBindAlignBytes);
  g_heading_owner = _fmalloc(kHeadingArtBankSize + kSegmentBindAlignBytes);
  if (g_cockpit_art_owner == 0 || g_minimap_owner == 0 ||
      g_heading_owner == 0) {
    puts("retal-c cockpit tests: far allocation failed");
    return 1;
  }
  g_cockpit_art = AlignParagraph(g_cockpit_art_owner);
  g_minimap_bank = AlignParagraph(g_minimap_owner);
  g_heading_art_bank = AlignParagraph(g_heading_owner);
  bindings.seg4 = g_cockpit_art;
  bindings.seg6 = g_cockpit_art;
  bindings.seg5 = g_heading_art_bank;
  bindings.seg7 = g_minimap_bank;
  BindSegments(&bindings);
  _fmemset(g_cockpit_art, 0, kCockpitArtSize);
  _fmemset(g_minimap_bank, 0, kMinimapBankSize);
  _fmemset(g_heading_art_bank, 0, kHeadingArtBankSize);

  CheckGaugeCacheThroughRender();
  CheckGaugeUpPixels();
  CheckGaugeDownErasesPixels();
  CheckGaugeConfigSpillover();
  CheckLadderbarHiddenByInstrumentFault();
  CheckLadderbarGeometry();
  CheckMfdsOffLeavesGaugesAndLadderbarRunning();
  CheckHudOffAndInstrumentDamageSkipHudBlock();
  CheckRwrScopeCachedOutOfWarZone();
  CheckRwrScopeRedrawnInWarZone();
  CheckWriteModeTwoCollapsesToFlatSpan();
  CheckBeginUnmaskedRestoresWriteModeZero();
  CheckMfdBackdropCachedPerPage();
  CheckMfdFlightDataDigits();
  CheckMfdMissileCamera();
  CheckResetMfdPageMasks();
  CheckMfdBackdropSources();
  CheckMfdCycle();
  CheckRadarRangeCycle();
  CheckRadarAllRoundNeedleAndDigits();
  CheckTargetIntelProjection();
  CheckRwrScopeWithoutContacts();
  CheckMfdMapPositionWindow();
  CheckMfdMapPackedColumn();
  CheckMfdMapLeftPartialGroup();
  CheckMfdMapRightPartialGroup();
  CheckMfdMapFullWidthWindow();
  CheckMfdMapClippedRows();
  CheckMfdMapHeadingCursor();
  CheckHudReadouts();
  CheckVectorForWarZonePrompt();
  CheckVectorForWarZoneBearing();
  CheckMfdMapWithHeadingOutOfWarZone();
  CheckHudSectorCode();
  CheckHudGReadout();
  CheckHudFrame();
  CheckHudReadoutBoxes();
  CheckHudFrameSprites();
  CheckPanelLamps();
  CheckControlReadouts();
  CheckFlightControlStatus();
  CheckExternalViewCaptionToggle();
  CheckSatelliteReticlesStayVisible();
  CheckWeaponSightFollowsNoPanelBias();
  CheckNoPanelHudRelocation();
  CheckRearViewCanopyAndPilot();
  CheckDoubleEscEject();
  CheckGroundContactGates();
  CheckEjectMfdBanners();
  CheckEjectedViewOverlay();
  CheckPanelMessages();
  CheckSystemStatusReadoutPacker();
  CheckStarterRunLamp();
  CheckSystemReadoutBlinkMask();
  CheckArmReadyLampCue();
  CheckRepaintLoadoutMfd();
  CheckPostPanelMessageAndForceRepaint();
  CheckMfdArtificialHorizon();
  _ffree(g_cockpit_art_owner);
  _ffree(g_minimap_owner);
  _ffree(g_heading_owner);
  if (failures != 0) {
    printf("retal-c cockpit tests: %u failure(s)\n", failures);
    return 1;
  }
  puts("retal-c cockpit tests passed");
  return 0;
}
