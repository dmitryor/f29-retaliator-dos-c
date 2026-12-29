// pilot_dos_test.c: The pilot log as a file, RETAL.LOG, written and read
// through DOS (i_pilot.c).

#include <fcntl.h>
#include <stdio.h>
#include <string.h>

#include "c_pilot.h"
#include "i_pilot.h"
#include "i_dos.h"

static unsigned failures;
static PilotLogImage expected;
static uint8_t bytes[PILOT_LOG_LENGTH + 1];

#define CHECK(condition)                                                 \
  do {                                                                   \
    if (!(condition)) {                                                  \
      printf("pilot DOS test failure at line %u\n", (unsigned)__LINE__); \
      ++failures;                                                        \
    }                                                                    \
  } while (0)

// What is written comes back. If the file is longer than a log, only the log is
// replaced, and the rest is left alone and never used. The original runs that
// rest as code (frontend.inc d892..d943 and dbf8..dc01).
static void CheckStandardImageAndIgnoredTail(void) {
  static const char kLogPath[] = "LOGTAIL.DAT";
  uint8_t tail = 0xc3;
  unsigned count;
  int handle;

  (void)remove(kLogPath);
  g_pilot_log.bytes[0x005b] = 4;
  PilotLogUpdateCrc();
  CHECK(PilotLogWriteDos(kLogPath, g_pilot_log.bytes, PILOT_LOG_LENGTH, 0) ==
        kPilotLogIoOpenFailed);
  CHECK(mw_dos_open(kLogPath, O_RDONLY, &handle) != 0);
  CHECK(PilotLogWriteDos(kLogPath, g_pilot_log.bytes, PILOT_LOG_LENGTH, 1) ==
        kPilotLogIoOk);
  expected = g_pilot_log;

  CHECK(mw_dos_open(kLogPath, O_RDONLY, &handle) == 0);
  count = 0;
  CHECK(mw_dos_read(handle, bytes, sizeof(bytes), &count) == 0);
  CHECK(mw_dos_close(handle) == 0);
  CHECK(count == PILOT_LOG_LENGTH);
  CHECK(memcmp(bytes, expected.bytes, PILOT_LOG_LENGTH) == 0);

  CHECK(mw_dos_open(kLogPath, O_WRONLY, &handle) == 0);
  CHECK(mw_lseek(handle, 0L, MW_SEEK_END) != -1L);
  CHECK(mw_dos_write(handle, &tail, sizeof(tail), &count) == 0);
  CHECK(count == sizeof(tail));
  CHECK(mw_dos_close(handle) == 0);

  memset(&g_pilot_log, 0, sizeof(g_pilot_log));
  CHECK(PilotLogReadDos(kLogPath, bytes, PILOT_LOG_LENGTH) ==
        kPilotLogIoTrailingIgnored);
  PilotLogAdopt(bytes);
  CHECK(memcmp(&g_pilot_log, &expected, sizeof(expected)) == 0);

  g_pilot_log.bytes[0x005b] = 3;
  PilotLogUpdateCrc();
  CHECK(PilotLogWriteDos(kLogPath, g_pilot_log.bytes, PILOT_LOG_LENGTH, 1) ==
        kPilotLogIoOk);
  expected = g_pilot_log;
  CHECK(mw_dos_open(kLogPath, O_RDONLY, &handle) == 0);
  count = 0;
  CHECK(mw_dos_read(handle, bytes, sizeof(bytes), &count) == 0);
  CHECK(mw_dos_close(handle) == 0);
  CHECK(count == sizeof(bytes));
  CHECK(memcmp(bytes, expected.bytes, PILOT_LOG_LENGTH) == 0);
  CHECK(bytes[PILOT_LOG_LENGTH] == tail);
}

int main(void) {
  InstallCriticalErrorHandler();
  CheckStandardImageAndIgnoredTail();
  if (failures != 0) {
    printf("retal-c pilot DOS tests: %u failure(s)\n", failures);
    return 1;
  }
  puts("retal-c pilot DOS tests passed");
  return 0;
}
