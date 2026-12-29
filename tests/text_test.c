// text_test.c: The text scripts and the fonts (m_script.c, v_text.c): a letter
// is drawn in its two colours, numbers have no zeros in front, and one script
// can call another.
//
// Expected values come from the original's instructions in texteng.inc.

#include <stdio.h>

#include "i_dos.h"
#include "i_video.h"
#include "m_script.h"
#include "v_text.h"
#include "v_video.h"

static unsigned failures;

#define CHECK(condition)                                            \
  do {                                                              \
    if (!(condition)) {                                             \
      printf("text test failure at line %u\n", (unsigned)__LINE__); \
      ++failures;                                                   \
    }                                                               \
  } while (0)

// A script sets the place and the colours, draws a letter and moves on by the
// letter's width (5b51..5b78).
static void CheckScriptStateAndGlyphLayerOrder(void) {
  static uint8_t font[0x2882];
  static const uint8_t script[] = {
      10, 8, 6, 5, 13, (uint8_t)('A' | 0x80)};
  uint16_t offset;
  uint8_t plane;

  font[0x2878] = 0x10;
  font[0x2879] = 0x10;
  CHECK(PlatformInitialize() == kPlatformOk);
  CHECK(SetupVideoAndBuildScanlineTable(
            (uint8_t)g_platform.VideoDetectResult) == kDisplayOk);
  ClearDrawPage();
  g_text.font_resource = font;
  g_text.font_resource_length = sizeof(font);
  (void)TextVmRunScriptInProportionalFont(script);
  CHECK(g_text.cursor_x == 24);
  CHECK(g_text.cursor_y == 10);
  CHECK(g_text.glyph_colors == 0x0d05);

  // The second layer of the letter is drawn over the first (59f1..5a11).
  offset = 10 * DISPLAY_ROW_BYTES + 2;
  for (plane = 0; plane < DISPLAY_PLANE_COUNT; ++plane) {
    uint8_t expected = (0x0d & (1u << plane)) != 0 ? 0x10 : 0;

    DisplayHwSelectReadPlane(plane);
    CHECK(DisplayHwReadByte(0xa000, offset) == expected);
  }
  PlatformRestore();
  CHECK(PlatformEnvironmentIsRestored());
}

// Draws nothing: it only notes the letters, and counts each as one wide.
static char g_glyphs[16];
static uint8_t g_glyph_count;

static void RecordGlyph(uint8_t character) {
  if (g_glyph_count < sizeof(g_glyphs) - 1) {
    g_glyphs[g_glyph_count++] = (char)character;
    g_glyphs[g_glyph_count] = '\0';
  }
  ++g_text.cursor_x;
}

static void StartRecording(void) {
  g_glyph_count = 0;
  g_glyphs[0] = '\0';
  g_text.cursor_x = 0;
  g_text.glyph = RecordGlyph;
}

static uint8_t Recorded(const char *expected) {
  uint8_t index;

  for (index = 0; expected[index] != '\0'; ++index) {
    if (g_glyphs[index] != expected[index]) {
      return 0;
    }
  }
  return g_glyphs[index] == '\0';
}

// Numbers have no zeros in front, and zero is one "0" (5888..58a6).
static void CheckDrawNumberNoLeadingZeros(void) {
  StartRecording();
  TextVmDrawNumberNoLeadingZeros(1005);
  CHECK(Recorded("1005"));
  CHECK(g_text.glyph == RecordGlyph);
  StartRecording();
  TextVmDrawNumberNoLeadingZeros(0);
  CHECK(Recorded("0"));
  StartRecording();
  TextVmDrawNumberNoLeadingZeros(900000);
  CHECK(Recorded("900000"));
}

// A script can take the next piece of another text, each time from where the
// last one ended. It can also use words kept in one place, here "THE "
// (5ba4..5bab, 5b94..5ba3).
static void CheckCallBxAndNestedPhrases(void) {
  static const uint8_t pool[] = "A\xc2" "C\xc4";
  static const uint8_t chunk[] =
      TEXT_VM_CALL_BX TEXT_VM_THE TEXT_VM_END_CALL_BX;

  StartRecording();
  g_text.call_bx = pool;
  CHECK(TextVmRunChunk(chunk) == chunk + 3);
  CHECK(Recorded("ABTHE CD"));
  CHECK(g_text.call_bx == pool + 4);
}

int main(void) {
  CheckScriptStateAndGlyphLayerOrder();
  CheckDrawNumberNoLeadingZeros();
  CheckCallBxAndNestedPhrases();

  if (failures != 0) {
    printf("retal-c text tests: %u failure(s)\n", failures);
    return 1;
  }
  puts("retal-c text tests passed");
  return 0;
}
