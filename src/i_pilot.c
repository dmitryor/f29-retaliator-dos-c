// i_pilot.c: Reads and writes the pilot log (i_pilot.h). DOS's "Abort, Retry,
// Fail?" is replaced by a handler that lets the call fail, so that the game can
// tell the player to put in a disk or to remove the write protection.

#include "i_pilot.h"

#include <fcntl.h>
#include <string.h>

#include "i_dos.h"

// What DOS tells the handler about a problem with the disk, as far as the
// game tells them apart, and a value of our own for "no problem yet".
enum PilotLogCriticalError {
  kPilotLogCriticalNone = 0xff,
  kPilotLogCriticalWriteProtected = 0,
  kPilotLogCriticalDiskMissing = 2
};

// The same two problems as the failed call itself reports them.
enum {
  kDosErrorWriteProtected = 19,
  kDosErrorNotReady = 21
};

// The last problem the handler was told of (enum PilotLogCriticalError, or
// some other code of DOS).
static uint8_t g_pilot_log_critical_error = kPilotLogCriticalNone;

// asm: CriticalErrorHandler d3be..d3e4
// Notes the problem and has DOS fail the call. The original tells a fourth kind
// of problem from the third, by whether DOS was writing, but both get the same
// page (DiskErrorDispatch, da09).
static int __far PilotLogCriticalErrorHandler(unsigned device_error,
                                              unsigned error_code,
                                              unsigned __far *device_header) {
  (void)device_error;
  (void)device_header;
  g_pilot_log_critical_error = error_code;
  return MW_HARDERR_FAIL;
}

// Finds the reason why a step of a load or a save failed, from what the handler
// was told, if anything, and the error code `error` that DOS returned. (da09.)
static enum PilotLogIoStatus PilotLogClassifySaveError(unsigned error) {
  if (g_pilot_log_critical_error == kPilotLogCriticalWriteProtected ||
      error == kDosErrorWriteProtected) {
    return kPilotLogIoWriteProtected;
  }
  if (g_pilot_log_critical_error == kPilotLogCriticalDiskMissing ||
      error == kDosErrorNotReady) {
    return kPilotLogIoDiskMissing;
  }
  return kPilotLogIoWriteFailed;
}

// Whether a step of a load or a save failed because of the disk, and not
// because DOS did not find the file.
static uint8_t PilotLogDiskFailed(unsigned error) {
  return g_pilot_log_critical_error != kPilotLogCriticalNone ||
         PilotLogClassifySaveError(error) != kPilotLogIoWriteFailed;
}

// (Main, 0030. The original installs it with its other interrupt handlers.)
void InstallCriticalErrorHandler(void) {
  mw_harderr(PilotLogCriticalErrorHandler);
}

// asm: RunLogFileExtension dbfc..dc02
// deliberate doc/game/pilot-log.md dbfc..dc02: bytes in the file past the saved
//   pilots (offset 0x30b) are reported as kPilotLogIoTrailingIgnored. The
//   original runs them as code.
enum PilotLogIoStatus PilotLogReadDos(const char *path,
                                      uint8_t __far *transient_image,
                                      uint16_t length) {
  int handle;
  unsigned observed;
  unsigned error;

  g_pilot_log_critical_error = kPilotLogCriticalNone;
  error = mw_dos_open(path, O_RDONLY, &handle);
  if (error != 0) {
    return PilotLogDiskFailed(error) ? PilotLogClassifySaveError(error)
                                     : kPilotLogIoOpenFailed;
  }
  // A read that fails counts as a file that is too short.
  if (mw_dos_read(handle, transient_image, length + 1, &observed) != 0) {
    observed = 0;
  }
  (void)mw_dos_close(handle);
  if (observed < length) {
    return kPilotLogIoShortFile;
  }
  return observed > length ? kPilotLogIoTrailingIgnored : kPilotLogIoOk;
}

enum PilotLogIoStatus PilotLogWriteDos(const char *path, const uint8_t *image,
                                       uint16_t length,
                                       uint16_t create_missing) {
  int handle;
  unsigned observed;
  unsigned error;

  // Try to open the file before creating it, because creating it would throw
  // away what is in it after the saved pilots. If opening fails without a
  // problem with the disk, the file is taken not to exist.
  g_pilot_log_critical_error = kPilotLogCriticalNone;
  error = mw_dos_open(path, O_WRONLY, &handle);
  if (error != 0) {
    if (PilotLogDiskFailed(error)) {
      return PilotLogClassifySaveError(error);
    }
    if (!create_missing) {
      return kPilotLogIoOpenFailed;
    }
    g_pilot_log_critical_error = kPilotLogCriticalNone;
    error = mw_dos_creat(path, 0, &handle);
    if (error != 0) {
      return PilotLogDiskFailed(error) ? PilotLogClassifySaveError(error)
                                       : kPilotLogIoOpenFailed;
    }
  }
  g_pilot_log_critical_error = kPilotLogCriticalNone;
  error = mw_dos_write(handle, image, length, &observed);
  (void)mw_dos_close(handle);
  if (error != 0) {
    return PilotLogClassifySaveError(error);
  }
  if (observed != length) {
    return kPilotLogIoDiskFull;
  }
  return kPilotLogIoOk;
}
