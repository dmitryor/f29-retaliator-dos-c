// menu_test.c: The whole menu with real keys (f_menu.c): a new pilot is
// enrolled, chooses aircraft and weapons, flies a mission and Zulu Alert, saves
// the log and quits.
//
// It needs the game's own data files, given as the first argument, and is run
// by `wmake menu-smoke`. The flight itself is a stand-in that reports a
// completed mission.

#include "f_menu.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "a_fly.h"
#include "c_campaign.h"
#include "c_pilot.h"
#include "v_video.h"
#include "i_input.h"
#include "i_pilot.h"
#include "i_local.h"
#include "i_dos.h"
#include "i_irq.h"
#include "i_video.h"
#include "region_fixture.h"
#include "s_condition.h"
#include "s_objects.h"
#include "s_sortie.h"

static unsigned failures;
// MissionObjectiveEvaluate reads the scene; this image never loads one.
SceneRuntime g_scene;
static uint8_t input_index;
InputState g_input_state;
extern uint8_t MenuFlowDisplayConfigured;
static uint8_t pilot_log_read_scratch[PILOT_LOG_LENGTH + 1];
static PilotRecord record;
static uint8_t pilot_name[PILOT_NAME_CAPACITY];
static uint8_t pilot_name_length;
static enum MenuStatus menu_status;
static TimerState timer_state;
static MissionLaunchRequest mission_request;
static MissionLaunchRequest zulu_request;
static uint8_t mission_run_count;

// The keys, in order. Each one belongs to the page that the keys before it lead
// to. The first ones answer the start-up page and enrol the pilot TEST, because
// there is no log yet. He starts with eight service points and six survival
// points (frontend.inc e89c..e8a1). The next ones choose the Pacific theatre
// (option 2, dc05..dc72), the F-29 and one weapon. Then:
//
//   '7'  Mission Control. The theatre is a new one, so the war update page
//        comes first (dc89..dcb4, campaign.inc 74e0..75f9).
//   'A'  leaves it.
//   '1'  CHOOSE MISSION. None of the four Pacific missions of this phase, 54
//        to 57, needs a rank (campaign.inc 8ed5..8ed8), so all are on the list.
//   '1'  chooses mission 54.
//   '6'  ACCEPT: the stand-in flies it, and the debrief follows
//        (frontend.inc e680, debrief.inc f563).
//   'A'  leaves the debrief, back to Mission Control (debrief.inc f56a..f585).
//   '2' 'A'       war update, and leave it.
//   '3' '1' 0x0d  select base 1.
//   '4' 'A'       pilot's log, and leave it.
//   '1' '2' '5'   choose the second mission, 55, and leave Mission Control.
//   '1' 0x0d 'A'  the enrol page, TEST again, and the page that says so.
//   '7' '6' '5'   Mission Control. Loading a pilot forgets the mission chosen,
//                 so ACCEPT is not there and '6' does nothing (frontend.inc
//                 e8f6).
//   '6' 'A' 'A'   Zulu Alert: its briefing, the stand-in's flight, its
//                 debrief, and back to the main menu (frontend.inc e7f0,
//                 debrief.inc f38a..f394).
//   '8'           head to head, which comms_stub.c answers.
//   0x11 'A' 'Y'  save the log and exit, the key that tries the save again,
//                 and yes to quitting.
static const uint8_t kMenuFlowInput[] = {
    'A', 'A', 0x0d, 0x11, 0x08, 0x08, 0x08, 0x08, 0x08, 0x08, 0x08,
    'T', 'E', 'S', 'T', 0x0d, 'Y',
    '1', 0x0d, 'A', '2', '2', '3', '2', '4', '1', 0x0d, '5', 'A',
    '7', 'A', '1', '1', '6', 'A', '2', 'A', '3', '1', 0x0d, '4', 'A',
    '1', '2', '5', '1', 0x0d, 'A', '7', '6', '5',
    '6', 'A', 'A', '8', 0x11, 'A', 'Y'};

#define CHECK(condition)                                                 \
  do {                                                                   \
    if (!(condition)) {                                                  \
      printf("menu flow test failure at line %u\n", (unsigned)__LINE__); \
      ++failures;                                                        \
    }                                                                    \
  } while (0)

// The fake display does not need the BIOS video-mode call that i_dos.c
// makes.
void PlatformSetVideoMode(uint8_t mode) {
  (void)mode;
}

// The scan code of a key, so that the menu's keys go through the game's own
// keyboard code (io_drivers.inc 2a5c..2ad6).
static uint8_t ScanCodeForTestKey(uint8_t key) {
  static const uint8_t kLetterScanCodes[26] = {
      0x1e, 0x30, 0x2e, 0x20, 0x12, 0x21, 0x22, 0x23, 0x17,
      0x24, 0x25, 0x26, 0x32, 0x31, 0x18, 0x19, 0x10, 0x13,
      0x1f, 0x14, 0x16, 0x2f, 0x11, 0x2d, 0x15, 0x2c,
  };

  if (key >= 'A' && key <= 'Z') {
    return kLetterScanCodes[key - 'A'];
  }
  if (key >= '1' && key <= '9') {
    return (uint8_t)(key - '0' + 1);
  }
  if (key == '0') {
    return 0x0b;
  }
  if (key == 0x0d) {
    return 0x1c;
  }
  if (key == 0x08) {
    return 0x0e;
  }
  return 0x01;
}

uint8_t IrqServicesReadKeyboardInput(void) {
  uint8_t scan_code;
  uint8_t translated;

  if (input_index == sizeof(kMenuFlowInput)) {
    puts("menu flow input exhausted");
    exit(1);
  }
  scan_code = ScanCodeForTestKey(kMenuFlowInput[input_index++]);
  KeyboardHandleScanCode(&g_input_state, scan_code);
  translated = ReadKeyboardInput(&g_input_state);
  KeyboardHandleScanCode(&g_input_state, (uint16_t)(scan_code | 0x80));
  return translated;
}

// Stands in for a_fly.c: notes what was to be flown and reports a completed
// mission.
int RunCampaignMission(const MissionLaunchRequest *request,
                       MissionFlightResult *result) {
  if (request->mission_id == kMissionZuluAlert) {
    zulu_request = *request;
    result->mission_kills = 5;
  } else {
    mission_request = *request;
    result->mission_kills = 3;
  }
  ++mission_run_count;
  // What fly.inc hands to the debrief (f291). A landing after a completed
  // objective keeps the pilot in service.
  result->debrief.player_state_flags = kPlayerStateMissionComplete;
  result->debrief.objective_score = 0;
  result->debrief.camera_pos_x_hi = 0;
  result->debrief.camera_pos_z_hi = 0;
  result->debrief.mission_score_delta = 0;
  // The debrief reads the way the flight ended by itself (debrief.inc f3a9).
  g_flight_exit_event = kFlightExitEndedOnGround;
  return kMissionRunOk;
}

void IrqServicesSnapshotTimer(TimerState *snapshot) {
  timer_state.GameTickLow = (uint16_t)(timer_state.GameTickLow + 0x1000);
  *snapshot = timer_state;
}

// Stands in for the sound driver, which this image does not load.
void IrqServicesReleaseVoiceTick(void) {
}

void ApplySoundModeFromOptions(void) {
}

// No joystick: every axis times out, and that switches the buttons off too.
void ReadGameportInput(void) {
  SetJoystickState(0);
}

uint16_t IrqServicesGameTickLow(void) {
  timer_state.GameTickLow = (uint16_t)(timer_state.GameTickLow + 0x1000);
  return timer_state.GameTickLow;
}

int main(int argc, char **argv) {
  enum VideoMode video_mode = kVideoModeVga;

  if (argc != 2 && argc != 3) {
    puts("usage: MENUTEST resource-root [EGA]");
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
    puts("menu flow: region allocation failed");
    return 1;
  }
  (void)remove("RETAL.LOG");
  InputStateInitialize(&g_input_state);
  CHECK(SetupVideoAndBuildScanlineTable(video_mode) == kDisplayOk);
  ResourceIoSetRoot(argv[1]);
  // The title loads the artwork that stays in memory (main.inc 0105).
  LoadResidentArt();
  menu_status = RunMainMenuAndGame();
  CHECK(menu_status == kMenuOk);
  CHECK(input_index == sizeof(kMenuFlowInput));
  CHECK(MenuFlowDisplayConfigured != 0);
  CHECK(PilotLogReadDos("RETAL.LOG", pilot_log_read_scratch,
                        PILOT_LOG_LENGTH) == kPilotLogIoOk);
  PilotLogAdopt(pilot_log_read_scratch);
  CHECK(memcmp(g_pilot_log.bytes, pilot_log_read_scratch, PILOT_LOG_LENGTH) ==
        0);
  PilotLogReadRecord(0, &record);
  CHECK(record.status == kPilotActive);
  CHECK(PilotLogDecodePilotName(record.pilot_name, pilot_name,
                                &pilot_name_length));
  CHECK(pilot_name_length == 4);
  CHECK(memcmp(pilot_name, "TEST", pilot_name_length) == 0);
  CHECK(mission_run_count == 2);
  // Zulu Alert is flown in the pilot's theatre and aircraft, at rank 1.
  // Afterwards the pilot is loaded from the log again, so nothing of it is kept
  // (frontend.inc e806..e818, debrief.inc f38d).
  CHECK(zulu_request.mission_id == kMissionZuluAlert);
  CHECK(zulu_request.theatre == 1);
  CHECK(zulu_request.aircraft == kPilotAircraftF29);
  CHECK(zulu_request.pilot_rank == 1);
  // The three kills of the mission are kept, the five of Zulu Alert are not
  // (combat.inc 36d1, debrief.inc f560, f38d).
  CHECK(record.aircraft_kills == 3);
  // The mission was the first Pacific one, with the choices made above and the
  // rank that the pilot has from the start.
  CHECK(mission_request.mission_id == 54);
  CHECK(mission_request.theatre == 1);
  CHECK(mission_request.base_index == 0);
  CHECK(mission_request.aircraft == kPilotAircraftF29);
  CHECK(mission_request.pilot_rank == 0);
  CHECK(record.rank == 0);
  {
    uint8_t mission_state[PILOT_LOG_MISSION_COUNT];

    g_pilot_log.layout.active_slot = 0;

    PilotLogLoadMissionBits(mission_state);
    CHECK((mission_state[53] & 0x80) != 0);
  }
  // Coming back from a completed mission adds one to both counters (debrief.inc
  // f3b0..f3c5).
  CHECK(record.service_points == 9);
  CHECK(record.survival_points == 7);
  // Only the name LET DAY=1 turns cheating on, and TEST does not. Conformance
  // oracle: CheckForCheatName (frontend.inc e3a6..e3b5).
  CHECK(g_cheat_mode_flag == 0);
  (void)remove("RETAL.LOG");

  if (failures != 0) {
    printf("retal-c menu flow tests: %u failure(s)\n", failures);
    return 1;
  }
  puts("retal-c menu flow passed");
  return 0;
}
