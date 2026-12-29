// pilot_test.c: The pilots (c_pilot.c, f_pilot.c): a new pilot's record, the
// log's default contents and checksum, the table of top guns, and the page on
// which a pilot is chosen, promoted or retired.
//
// Expected values come from the original's instructions and data, in
// frontend.inc unless said otherwise. With the argument DUMP the program writes
// the default log to a file, to be compared with the one in the original.

#include "c_pilot.h"

#include <stdio.h>
#include <string.h>

#include "m_math.h"
#include "f_pilot.h"

// The log as the program starts with it (session.inc).
static PilotLogImage default_log;
static unsigned failures;

static void ResetLog(void) {
  g_pilot_log = default_log;
}

#define CHECK(condition)                                             \
  do {                                                               \
    if (!(condition)) {                                              \
      printf("pilot test failure at line %u\n", (unsigned)__LINE__); \
      ++failures;                                                    \
    }                                                                \
  } while (0)

// The checksum of the log and of packets. Conformance oracle: CalculateCRC16
// (comms.inc cfb3..cfdd). The same value comes from the usual CRC-CCITT with
// polynomial 0x1021 and an initial 0, so it is not the port's own output.
static void CheckCrc(void) {
  static const uint8_t bytes[16] = {
      0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15};

  CHECK(CalculateCRC16(bytes, sizeof(bytes)) == 0x513d);
}

// A new pilot's record. The five arrays at its end hold one byte per theatre
// each. Grouped by theatre instead, the wrong ones would be set here.
// Conformance oracle: PilotRecord (structs.inc) and InitPilotRecord
// (e890..e8c1).
static void CheckRecordInitialization(void) {
  static const uint8_t pilot_name[] = "ACE";
  PilotRecord record;
  uint8_t index;

  memset(&g_pilot_log, 0xff, sizeof(g_pilot_log));
  PilotRecordInitialize(&record, pilot_name, sizeof(pilot_name) - 1, 2);
  CHECK(record.pilot_name[0] == 'A');
  CHECK(record.pilot_name[1] == 'C');
  CHECK(record.pilot_name[2] == (uint8_t)('E' | 0x80));
  CHECK(record.status == kPilotActive);
  CHECK(record.service_points == 8);
  CHECK(record.survival_points == 6);
  for (index = 0; index < 4; ++index) {
    CHECK(record.campaign_phase[index] == 0);
    CHECK(record.campaign_phase_seen[index] == 0);
    CHECK(record.war_update_variant[index] == 0);
    CHECK(record.war_outcome[index] == 7);
    CHECK(record.war_outcome_seen[index] == 7);
  }
  for (index = 0; index < PILOT_LOG_MISSION_COUNT; ++index) {
    CHECK(g_pilot_log.bytes[PILOT_LOG_MISSION_BITS_OFFSET + index] == 0xfb);
  }
}

// The top guns are sorted by score, and a newcomer with the same score goes
// above. The scores need more than 16 bits, so comparing only the low word
// would sort them wrongly. Conformance oracle: InsertPilotIntoTopGunList
// (d803..d84b).
static void CheckTopGunOrdering(void) {
  PilotRecord record;
  PilotTopGunEntry entries[PILOT_LOG_TOP_GUN_COUNT];

  ResetLog();
  memset(g_pilot_log.bytes + PILOT_LOG_TOP_GUN_OFFSET, 0,
         PILOT_LOG_TOP_GUN_COUNT * PILOT_TOP_GUN_SIZE);
  memset(&record, 0, sizeof(record));
  PilotLogEncodePilotName(record.pilot_name, (const uint8_t *)"LOW", 3);
  record.score_lo = 0xffff;
  PilotLogInsertTopGun(&record, 1);

  PilotLogEncodePilotName(record.pilot_name, (const uint8_t *)"HIGH", 4);
  record.score_lo = 0;
  record.score_hi = 1;
  PilotLogInsertTopGun(&record, 4);

  PilotLogEncodePilotName(record.pilot_name, (const uint8_t *)"TIE", 3);
  PilotLogInsertTopGun(&record, 2);

  memcpy(entries, g_pilot_log.bytes + PILOT_LOG_TOP_GUN_OFFSET,
         sizeof(entries));
  CHECK(entries[0].score_hi == 1);
  CHECK(entries[0].rank == 2);
  CHECK(entries[1].score_hi == 1);
  CHECK(entries[1].rank == 4);
  CHECK(entries[2].score_lo == 0xffff);
}

// A pilot who enters the table again loses the old row further down, but only
// if it is marked active. A retired pilot of the same name keeps his. If there
// is no such row, the last one drops out. Removing the first row with that name
// would take the retired one here.
//
// Conformance oracle: InsertPilotIntoTopGunList (d81f..d83b).
static void CheckTopGunSqueeze(void) {
  static const char kNames[PILOT_LOG_TOP_GUN_COUNT][3] = {
      "R0", "R1", "R2", "R3", "R4", "AC", "R6", "AC", "R8", "R9"};
  PilotTopGunEntry entries[PILOT_LOG_TOP_GUN_COUNT];
  PilotRecord record;
  uint8_t index;

  memset(entries, 0, sizeof(entries));
  for (index = 0; index < PILOT_LOG_TOP_GUN_COUNT; ++index) {
    PilotLogEncodePilotName(entries[index].pilot_name,
                            (const uint8_t *)kNames[index], 2);
    entries[index].score_lo = (uint16_t)(100 - 10 * index);
    entries[index].status = kPilotActive;
  }
  entries[5].status = kPilotRetired;
  memcpy(g_pilot_log.bytes + PILOT_LOG_TOP_GUN_OFFSET, entries,
         sizeof(entries));
  memset(&record, 0, sizeof(record));
  PilotLogEncodePilotName(record.pilot_name, (const uint8_t *)"AC", 2);
  record.score_lo = 60;
  PilotLogInsertTopGun(&record, 3);
  memcpy(entries, g_pilot_log.bytes + PILOT_LOG_TOP_GUN_OFFSET,
         sizeof(entries));
  CHECK(entries[4].score_lo == 60 && entries[4].rank == 3);
  CHECK(entries[5].score_lo == 60);
  CHECK(entries[6].score_lo == 50 && entries[6].status == kPilotRetired);
  CHECK(entries[7].score_lo == 40);
  CHECK(entries[8].score_lo == 20);

  // No active row of that name from row 1 on: the last row drops out.
  PilotLogEncodePilotName(record.pilot_name, (const uint8_t *)"NEW", 3);
  record.score_lo = 95;
  PilotLogInsertTopGun(&record, 1);
  memcpy(entries, g_pilot_log.bytes + PILOT_LOG_TOP_GUN_OFFSET,
         sizeof(entries));
  CHECK(entries[1].score_lo == 95);
  CHECK(entries[9].score_lo == 20);
}

// A pilot's score has 24 bits, a word and a byte, and the byte must wrap as a
// byte does. Conformance: debrief.inc f377..f37b and f5c4..f5c8, which add to
// both, and f5cc..f5da for the most a pilot can have, 999999.
static void CheckScoreIsTwentyFourBit(void) {
  PilotRecord record;

  memset(&record, 0, sizeof(record));
  record.score_lo = 0x423f;
  record.score_hi = 0x0f;
  CHECK(PilotRecordScore(&record) == 999999UL);
  // What overflows the word goes into the byte.
  record.score_lo = 0xffff;
  record.score_hi = 0;
  PilotRecordAddScore(&record, 1);
  CHECK(record.score_lo == 0);
  CHECK(record.score_hi == 1);
  // What overflows the byte is lost.
  record.score_lo = 0xffff;
  record.score_hi = 0xff;
  PilotRecordAddScore(&record, 1);
  CHECK(record.score_lo == 0);
  CHECK(record.score_hi == 0);
}

// The names and scores that a new log starts with, in their order. Conformance
// oracle: session.inc eaf3..eb9c.
static void CheckDefaultTopGuns(void) {
  PilotTopGunEntry entries[PILOT_LOG_TOP_GUN_COUNT];
  uint8_t name[PILOT_NAME_CAPACITY];
  uint8_t length;

  ResetLog();
  memcpy(entries, g_pilot_log.bytes + PILOT_LOG_TOP_GUN_OFFSET,
         sizeof(entries));
  CHECK(entries[0].rank == 4);
  CHECK(entries[0].score_lo == 0x86a0);
  CHECK(entries[0].score_hi == 1);
  CHECK(entries[0].status == kPilotRetired);
  CHECK(PilotLogDecodePilotName(entries[0].pilot_name, name, &length));
  CHECK(length == 12);
  CHECK(memcmp(name, "CHARLES GARN", length) == 0);
  CHECK(PilotLogDecodePilotName(entries[1].pilot_name, name, &length));
  CHECK(length == 12);
  CHECK(memcmp(name, "MIKE GUNSTON", length) == 0);
  CHECK(entries[9].rank == 0);
  CHECK(entries[9].score_lo == 1000);
  CHECK(entries[9].status == kPilotCourtMartial);
}

// The log that is used when there is no RETAL.LOG. Its checksum is still zero,
// because that is only worked out when it is saved (d914..d924). Conformance
// oracle: session.inc e996..eaf2 and PilotRecord (structs.inc).
static void CheckDefaultLogImage(void) {
  PilotRecord record;
  uint8_t index;

  ResetLog();
  CHECK(memcmp(g_pilot_log.bytes + PILOT_LOG_LOADOUT_SIZE - 7, "0000000", 7) ==
        0);
  CHECK(g_pilot_log.bytes[PILOT_LOG_HUD_COLOR_MASK_OFFSET] == 0x0f);
  CHECK(g_pilot_log.bytes[PILOT_LOG_FLIGHT_OPTIONS_OFFSET] == 0x41);
  CHECK(memcmp(g_pilot_log.bytes + PILOT_LOG_INPUT_KEY_CODES_OFFSET, "T    T T",
               PILOT_LOG_INPUT_KEY_CODE_COUNT) == 0);
  CHECK(g_pilot_log.bytes[PILOT_LOG_COMMS_PORT_OFFSET] == 0xff);
  CHECK(g_pilot_log.bytes[PILOT_LOG_COMMS_BAUD_OFFSET] == 2);
  CHECK(g_pilot_log.bytes[PILOT_LOG_COMMS_DEFAULT_OFFSET] == 'H');
  CHECK(g_pilot_log.bytes[PILOT_LOG_COMMS_DEFAULT_OFFSET + 8] == 0xa1);
  CHECK(g_pilot_log.bytes[PILOT_LOG_TOP_GUN_OFFSET - 10] == '!');
  CHECK(g_pilot_log.bytes[PILOT_LOG_TOP_GUN_OFFSET - 9] == ' ');
  CHECK(g_pilot_log.bytes[PILOT_LOG_CRC_OFFSET] == 0);
  CHECK(g_pilot_log.bytes[PILOT_LOG_CRC_OFFSET + 1] == 0);
  for (index = 0; index < PILOT_LOG_RECORD_COUNT; ++index) {
    PilotLogReadRecord(index, &record);
    CHECK(record.status == kPilotMissing);
    record.status = 0;
    CHECK(memcmp(&record,
                 "\0\0\0\0\0\0\0\0\0\0\0\0\0\0\0\0"
                 "\0\0\0\0\0\0\0\0\0\0\0\0\0\0\0\0"
                 "\0\0\0\0\0\0\0\0\0\0\0",
                 sizeof(record)) == 0);
  }
}

// The keys that go from pilot to pilot skip the empty places, and the page
// opens at the first pilot from the saved place on. Conformance oracle:
// e828..e87b.
static void CheckPilotSelectionNavigation(void) {
  PilotRecord record;

  ResetLog();
  PilotRecordInitialize(&record, (const uint8_t *)"ONE", 3, 1);
  PilotLogWriteRecord(1, &record);
  PilotRecordInitialize(&record, (const uint8_t *)"FOUR", 4, 4);
  PilotLogWriteRecord(4, &record);
  g_pilot_log.layout.active_slot = 2;

  PilotSelectionInitialize();
  CHECK(g_pilot_log.layout.active_slot == 4);
  PilotSelectionSelectSlotByStep(-1);
  CHECK(g_pilot_log.layout.active_slot == 1);
  PilotSelectionSelectSlotByStep(1);
  CHECK(g_pilot_log.layout.active_slot == 4);

  PilotSelectionSelectSlotByStep(-1);
  PilotSelectionLoadCurrentSlot();
  CHECK(g_pilot_log.layout.active_slot == 1);
  CHECK(PilotSelectionHandleKey(0x89) == kPilotSelectionConfirmRetire);
  CHECK(g_pilot_log.layout.active_slot == 1);
  CHECK(PilotSelectionAnswer(1) == kPilotSelectionEditing);
  CHECK(g_pilot_log.layout.active_slot == 4);
}

// Choosing a pilot who already exists shows his service file, as long as no
// higher rank was picked. Conformance oracle: e33b..e376.
static void CheckExistingPilotAcknowledgement(void) {
  PilotRecord record;

  ResetLog();
  PilotRecordInitialize(&record, (const uint8_t *)"ACE", 3, 2);
  PilotLogWriteRecord(2, &record);
  PilotSelectionInitialize();
  g_pilot_selection.input[0] = 'A';
  g_pilot_selection.input[1] = 'C';
  g_pilot_selection.input[2] = 'E';
  g_pilot_selection.input_length = 3;
  CHECK(PilotSelectionHandleKey(0x0d) == kPilotSelectionServiceFile);
  CHECK(g_pilot_log.layout.active_slot == 2);
}

// Picking a higher rank for an existing pilot asks whether to promote him, and
// a yes does it. Assembly reference: e225..e230 for the keys F1 to F5, and
// e33e..e3a4 for the question.
static void CheckRankSelectionPromotesOnEnter(void) {
  PilotRecord record;

  ResetLog();
  PilotRecordInitialize(&record, (const uint8_t *)"ACE", 3, 2);
  record.rank = 0;
  PilotLogWriteRecord(2, &record);
  PilotSelectionInitialize();
  g_pilot_selection.input[0] = 'A';
  g_pilot_selection.input[1] = 'C';
  g_pilot_selection.input[2] = 'E';
  g_pilot_selection.input_length = 3;
  CHECK(g_pilot_selection.selected_rank == 0);
  g_pilot_selection.selected_rank = 2;
  CHECK(PilotSelectionHandleKey(0x0d) == kPilotSelectionConfirmPromotion);
  CHECK(PilotSelectionAnswer(1) == kPilotSelectionDone);
  PilotLogReadRecord(2, &record);
  CHECK(record.rank == 2);
}

// The first letter that is typed replaces the name shown and sets the lowest
// rank. The letters after it do not, nor do F1 to F5. Conformance: e1bd..e1f1.
static void CheckFirstTextKeyResetsRank(void) {
  PilotRecord record;

  ResetLog();
  PilotRecordInitialize(&record, (const uint8_t *)"ABCDEFGHIJKL",
                        PILOT_NAME_CAPACITY, 0);
  record.rank = 1;
  PilotLogWriteRecord(0, &record);
  PilotSelectionInitialize();
  CHECK(g_pilot_selection.next_key_starts_new_name != 0);
  // As F3 does it: the rank is set, and the next letter is still the first.
  g_pilot_selection.selected_rank = 2;
  PilotSelectionAppendKey('X');
  CHECK(g_pilot_selection.selected_rank == 0);
  CHECK(g_pilot_selection.next_key_starts_new_name == 0);
  CHECK(g_pilot_selection.input_length == 1);
  CHECK(g_pilot_selection.input[0] == 'X');
  g_pilot_selection.selected_rank = 3;
  PilotSelectionAppendKey('Y');
  CHECK(g_pilot_selection.selected_rank == 3);
  CHECK(g_pilot_selection.input_length == 2);
  CHECK(g_pilot_selection.input[1] == 'Y');
}

// Which keys can be part of a name. The backtick and what lies above the small
// z cannot. Conformance: ClassifyKeyInput (e414..e43c).
static void CheckTextKeyClassification(void) {
  uint8_t key;

  key = '`';
  CHECK(!PilotNormalizeTextKey(&key));
  key = '{';
  CHECK(!PilotNormalizeTextKey(&key));
  key = 'z';
  CHECK(PilotNormalizeTextKey(&key));
  CHECK(key == 'Z');
  key = '[';
  CHECK(PilotNormalizeTextKey(&key));
  key = 0x9c;
  CHECK(PilotNormalizeTextKey(&key));
  CHECK(key == '#');
}

// Esc leaves the page only if the active pilot is still in the log.
// Conformance: e238..e247 and d84c..d871.
static void CheckEscapeRequiresActivePilot(void) {
  PilotRecord record;

  ResetLog();
  PilotRecordInitialize(&record, (const uint8_t *)"ACE", 3, 0);
  PilotLogWriteRecord(0, &record);
  PilotSelectionInitialize();
  memset(&g_pilot_selection.active, 0, sizeof(g_pilot_selection.active));
  CHECK(PilotSelectionHandleKey(0x11) == kPilotSelectionEditing);
  g_pilot_selection.active = record;
  CHECK(PilotSelectionHandleKey(0x11) == kPilotSelectionCancelled);
}

// Without a name, Esc is the only command key that does anything. Conformance
// oracle: e254..e25a.
static void CheckCommandKeysNeedAName(void) {
  PilotRecord record;

  ResetLog();
  PilotRecordInitialize(&record, (const uint8_t *)"ACE", 3, 0);
  PilotLogWriteRecord(0, &record);
  PilotSelectionInitialize();
  g_pilot_selection.input_length = 0;
  CHECK(PilotSelectionHandleKey(0x89) == kPilotSelectionEditing);
  CHECK(PilotSelectionHandleKey(0x0d) == kPilotSelectionEditing);
  CHECK(g_pilot_selection.pending_slot == 0xff);
}

// If the log has no pilots, the page makes one up: F.YOUNG, missing in action.
// Conformance oracle: e845..e862.
static void CheckEmptyRosterPlaceholder(void) {
  PilotRecord record;
  uint8_t name[PILOT_NAME_CAPACITY];
  uint8_t length;

  ResetLog();
  PilotSelectionInitialize();
  CHECK(g_pilot_log.layout.active_slot == 0);
  CHECK(g_pilot_selection.input_length == 7);
  CHECK(memcmp(g_pilot_selection.input, "F.YOUNG",
               g_pilot_selection.input_length) == 0);
  PilotLogReadRecord(0, &record);
  CHECK(record.status == kPilotMissing);
  CHECK(record.service_points == 8);
  CHECK(record.survival_points == 6);
  CHECK(PilotLogDecodePilotName(record.pilot_name, name, &length));
  CHECK(length == 7);
  CHECK(memcmp(name, "F.YOUNG", length) == 0);
}

// Retiring a pilot puts his name and score in the table of top guns, but with
// the rank of the pilot who is active. That is how the original does it.
// Conformance oracle: d81f..d84b and e317..e339.
static void CheckRetirementTopGunRankSource(void) {
  PilotRecord current;
  PilotRecord retiring;
  PilotTopGunEntry entries[PILOT_LOG_TOP_GUN_COUNT];

  ResetLog();
  memset(g_pilot_log.bytes + PILOT_LOG_TOP_GUN_OFFSET, 0,
         PILOT_LOG_TOP_GUN_COUNT * PILOT_TOP_GUN_SIZE);
  PilotRecordInitialize(&current, (const uint8_t *)"CURRENT", 7, 0);
  current.rank = 1;
  PilotLogWriteRecord(0, &current);
  PilotRecordInitialize(&retiring, (const uint8_t *)"RETIRE", 6, 1);
  retiring.rank = 4;
  retiring.score_lo = 1;
  PilotLogWriteRecord(1, &retiring);
  PilotSelectionInitialize();
  g_pilot_selection.active = current;
  memcpy(g_pilot_selection.input, "RETIRE", 6);
  g_pilot_selection.input_length = 6;
  CHECK(PilotSelectionHandleKey(0x89) == kPilotSelectionConfirmRetire);
  CHECK(PilotSelectionAnswer(1) == kPilotSelectionEditing);
  memcpy(entries, g_pilot_log.bytes + PILOT_LOG_TOP_GUN_OFFSET,
         sizeof(entries));
  CHECK(entries[0].rank == current.rank);
  CHECK(entries[0].score_lo == retiring.score_lo);
  CHECK(entries[0].status == kPilotRetired);
}

int main(int argc, char **argv) {
  FILE *output;

  default_log = g_pilot_log;
  if (argc == 2) {
    if (strcmp(argv[1], "DUMP") != 0) {
      puts("usage: PILOTEST [DUMP]");
      return 1;
    }
    output = fopen("PILOTDEF.BIN", "wb");
    if (output == 0 ||
        fwrite(g_pilot_log.bytes, 1, sizeof(g_pilot_log.bytes), output) !=
            sizeof(g_pilot_log.bytes) ||
        fclose(output) != 0) {
      puts("retal-c pilot default dump failed");
      return 1;
    }
    puts("retal-c pilot default image dumped");
    return 0;
  }
  if (argc != 1) {
    puts("usage: PILOTEST [DUMP]");
    return 1;
  }
  CheckCrc();
  CheckRecordInitialization();
  CheckTopGunOrdering();
  CheckTopGunSqueeze();
  CheckScoreIsTwentyFourBit();
  CheckDefaultTopGuns();
  CheckDefaultLogImage();
  CheckPilotSelectionNavigation();
  CheckExistingPilotAcknowledgement();
  CheckRankSelectionPromotesOnEnter();
  CheckFirstTextKeyResetsRank();
  CheckTextKeyClassification();
  CheckEscapeRequiresActivePilot();
  CheckCommandKeysNeedAName();
  CheckEmptyRosterPlaceholder();
  CheckRetirementTopGunRankSource();

  if (failures != 0) {
    printf("retal-c pilot tests: %u failure(s)\n", failures);
    return 1;
  }
  puts("retal-c pilot tests passed");
  return 0;
}
