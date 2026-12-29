// main_test.c: The title sequence (a_main.c): it goes round until a key is
// pressed, the credits are always shown once, and a missing file ends the
// program.
//
// It needs the game's own data files, given as the first argument, and is run
// by `wmake title-smoke`.

#include <stdio.h>
#include <setjmp.h>
#include <string.h>

#include "resource.h"
#include "a_fly.h"
#include "i_input.h"
#include "a_main.h"
#include "f_menu.h"
#include "i_dos.h"
#include "i_irq.h"
#include "i_video.h"
#include "v_video.h"
#include "region_fixture.h"

static unsigned failures;
static const uint8_t *input;
static uint8_t input_count;
static uint8_t input_index;
static uint16_t input_reads;
InputState g_input_state;
static TimerState timer_state;

// The first round without a key, then a key on the second title. The last two
// entries are the pages Cheyenne Mountain and Tactical Air Command, which
// follow. Conformance oracle: @@AttractLoop (main.inc 00eb..01b0).
static const uint8_t kRetryThenSkipInput[] = {
    KEYBOARD_NO_KEY, KEYBOARD_NO_KEY, KEYBOARD_NO_KEY, KEYBOARD_NO_KEY,
    'A',             KEYBOARD_NO_KEY, KEYBOARD_NO_KEY,
};

// A key on the very first title does not skip the credits. The key pressed
// there does. A port that let the first key skip them would read one key less.
// Conformance oracle: main.inc 00f8..0105.
static const uint8_t kFirstTitleKeyInput[] = {
    KEYBOARD_NO_KEY, 'A', 'A', KEYBOARD_NO_KEY, KEYBOARD_NO_KEY,
};

#define CHECK(condition)                                                  \
  do {                                                                    \
    if (!(condition)) {                                                   \
      printf("title flow test failure at line %u\n", (unsigned)__LINE__); \
      ++failures;                                                         \
    }                                                                     \
  } while (0)

void PlatformSetVideoMode(uint8_t mode) {
  (void)mode;
}

// a_main.c also starts the menu, the flights and the interrupts. The title does
// not get that far, so they are empty here.
FlightSessionOptions g_flight_session;

int RunZuluAlert(void) {
  return 0;
}

void PrintInsertDiskAndResumeLoading(uint16_t selector) {
  (void)selector;
}

enum MenuStatus RunMainMenuAndGame(void) {
  return kMenuOk;
}

void LoadResidentArt(void) {
}

void IrqServicesInitialize(void) {
}

void IrqServicesShutdown(void) {
}

void IrqServicesReleaseVoiceTick(void) {
}

uint8_t IrqServicesReadKeyboardInput(void) {
  ++input_reads;
  if (input_index == input_count) {
    puts("title flow input exhausted");
    return KEYBOARD_NO_KEY;
  }
  return input[input_index++];
}

// Each wait of the title takes one entry of the scenario: a key, or none for a
// wait that times out. (The game's own is in f_menu.c.)
uint16_t WaitKbOrJoystickNonSticky(uint16_t ticks) {
  uint8_t key = IrqServicesReadKeyboardInput();

  (void)ticks;
  return key == KEYBOARD_NO_KEY ? kWaitTimedOut : (uint16_t)(0x0100 | key);
}

void IrqServicesSnapshotTimer(TimerState *snapshot) {
  timer_state.GameTickLow = (uint16_t)(timer_state.GameTickLow + 0x1000);
  *snapshot = timer_state;
}

static void RunScenario(const char *name, enum VideoMode video_mode,
                        const uint8_t *scenario, uint8_t scenario_length) {
  input = scenario;
  input_count = scenario_length;
  input_index = 0;
  input_reads = 0;
  memset(&g_input_state, 0, sizeof(g_input_state));
  memset(&timer_state, 0, sizeof(timer_state));

  CHECK(SetupVideoAndBuildScanlineTable(video_mode) == kDisplayOk);
  RunBootTitleSequence();
  if (input_index != input_count) {
    printf("title flow %s used %u of %u inputs\n", name, (unsigned)input_index,
           (unsigned)input_count);
    ++failures;
  }
}

// If a file cannot be read, the title ends at the first one, before it waits
// for a key. The original leaves the program there. Here a longjmp takes its
// place. Conformance oracle: system.inc d2e3..d2ec and main.inc 00a5.
static jmp_buf g_resource_failure_exit;
static uint16_t g_failed_selector;

static void RecordResourceFailure(uint16_t selector) {
  g_failed_selector = selector;
  longjmp(g_resource_failure_exit, 1);
}

static void CheckResourceFailure(const char *root) {
  ResourceIoClose();  // or the open file would be read, wherever the root is
  ResourceIoSetRoot("Q:\\NO_SUCH");
  g_resource_error_handler = RecordResourceFailure;
  g_failed_selector = 0xffff;
  input = 0;
  input_count = 0;
  input_index = 0;
  input_reads = 0;
  if (setjmp(g_resource_failure_exit) == 0) {
    RunBootTitleSequence();
  }
  // The first thing read is resource 0, the ocean.
  CHECK(g_failed_selector == 0);
  CHECK(input_reads == 0);
  ResourceIoSetRoot(root);
}

int main(int argc, char **argv) {
  enum VideoMode video_mode = kVideoModeVga;

  if (argc != 2 && argc != 3) {
    puts("usage: MAINTEST resource-root [EGA]");
    return 1;
  }
  if (argc == 3) {
    if (strcmp(argv[2], "EGA") != 0) {
      puts("unknown video mode");
      return 1;
    }
    video_mode = kVideoModeEga;
  }
  if (!RegionFixtureBind()) {
    puts("title flow: region allocation failed");
    return 1;
  }
  ResourceIoSetRoot(argv[1]);
  RunScenario("retry", video_mode, kRetryThenSkipInput,
              sizeof(kRetryThenSkipInput));
  RunScenario("first-title", video_mode, kFirstTitleKeyInput,
              sizeof(kFirstTitleKeyInput));
  CheckResourceFailure(argv[1]);

  if (failures != 0) {
    printf("retal-c title flow tests: %u failure(s)\n", failures);
    return 1;
  }
  puts("retal-c title flow passed");
  return 0;
}
