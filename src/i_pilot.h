// i_pilot.h: Reading and writing the pilot log, the file with the saved
// pilots, and telling the player's disk troubles apart. What is in the file
// is up to the caller.
#ifndef RETAL_I_PILOT_H
#define RETAL_I_PILOT_H

#include <stdint.h>

enum PilotLogIoStatus {
  kPilotLogIoOk = 0,
  kPilotLogIoTrailingIgnored,  // read: all there, but the file is longer
  kPilotLogIoOpenFailed,       // it cannot be opened; write: nor made
  kPilotLogIoShortFile,        // read: the file is shorter than `length`
  kPilotLogIoWriteFailed,      // some other failure
  kPilotLogIoDiskFull,         // write: not every byte fitted
  kPilotLogIoWriteProtected,   // the disk is write-protected
  kPilotLogIoDiskMissing       // no disk, or the drive is not ready
};

// Has a DOS call fail, with an error the caller sees, when there is a problem
// with a disk. Without it DOS stops the game and asks the player what to do.
// Call it once, before the first file is read. DOS puts its own handler back
// when the program ends.
void InstallCriticalErrorHandler(void);

// Reads the first `length` bytes of the file at `path`. The buffer
// `transient_image` must have room for one more, which is asked for to find
// out whether the file goes on. A problem with the disk when the file is
// opened has a result of its own. A read that fails gives kPilotLogIoShortFile.
enum PilotLogIoStatus PilotLogReadDos(const char *path,
                                      uint8_t __far *transient_image,
                                      uint16_t length);

// Writes `length` bytes of `image` to the start of the file at `path`. What
// an existing file has after that stays there. A file that does not exist is
// created only if `create_missing` is nonzero. Otherwise, or if there is no
// such directory, the result is kPilotLogIoOpenFailed. A problem with the disk
// itself has a result of its own.
enum PilotLogIoStatus PilotLogWriteDos(const char *path, const uint8_t *image,
                                       uint16_t length,
                                       uint16_t create_missing);

#endif  // RETAL_I_PILOT_H
