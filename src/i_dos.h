// i_dos.h: What the game needs from DOS: files, the command line, memory and
// text output. Also the test of the machine at start-up, and the machine
// state that is saved then and put back at the end.
//
// The mw_ functions ("miniwatcom") stand in for functions of the Open Watcom
// C library that would bring in much that the game does not need. Each is one
// call to DOS or the BIOS, written in assembly in the mw_*.asm files.
#ifndef RETAL_I_DOS_H
#define RETAL_I_DOS_H

#include <stdint.h>

extern struct PlatformState g_platform;

// DOS services.

// Returns the DOS version packed in a word: the major version in the low
// byte and the minor version in the high byte.
__declspec(__watcall) extern uint16_t mw_dos_get_version(void);

enum MwSeekOrigin {
  MW_SEEK_SET = 0,
  MW_SEEK_CUR = 1,
  MW_SEEK_END = 2
};

// The file functions below return 0 on success and the DOS error code
// otherwise, and store their result through the last argument only on
// success.

// Opens the file at a near, zero-terminated path with a DOS access mode
// (INT 21h function 3Dh) and stores its handle.
__declspec(__watcall) extern unsigned mw_dos_open(const char *path,
                                                  unsigned mode, int *handle);

// Creates the file, or truncates an existing one, with the given DOS file
// attributes and stores its handle.
__declspec(__watcall) extern unsigned mw_dos_creat(const char *path,
                                                   unsigned attributes,
                                                   int *handle);

// Reads up to `count` bytes into a buffer in any segment and stores the
// number read. That is less than `count` at the end of the file, which does
// not count as an error.
__declspec(__watcall) extern unsigned mw_dos_read(int handle,
                                                  void __far *buffer,
                                                  unsigned count,
                                                  unsigned *bytes_read);

// Writes up to `count` bytes from a buffer in any segment and stores the
// number written. That is less than `count` when the disk is full, which
// does not count as an error either, so compare the two. A `count` of 0
// makes DOS cut the file off at its current position.
__declspec(__watcall) extern unsigned mw_dos_write(int handle,
                                                   const void __far *buffer,
                                                   unsigned count,
                                                   unsigned *bytes_written);

// Closes a handle.
__declspec(__watcall) extern unsigned mw_dos_close(int handle);

// Moves a handle's file position relative to `origin` and returns the new
// position from the start of the file, or -1L on failure.
__declspec(__watcall) extern long mw_lseek(int handle, long offset,
                                           enum MwSeekOrigin origin);

// A critical error is a problem with a device in the middle of a DOS call,
// such as an empty drive or a write-protected disk. DOS asks a handler what
// to do (INT 24h), and its own stops the game with "Abort, Retry, Fail?".
// MW_HARDERR_FAIL is the answer that makes the call return an error.
enum {
  MW_HARDERR_FAIL = 3
};

typedef int(__far *MwHardErrorHandler)(unsigned device_error,
                                       unsigned error_code,
                                       unsigned __far *device_header);

// Installs `handler` as the program's critical-error handler. What it
// returns is the answer to DOS. DOS puts its own handler back when the
// program ends.
__declspec(__watcall) extern void mw_harderr(MwHardErrorHandler handler);

// Ends the process with the given exit code. Neither the screen nor the
// interrupts are put back. The game's own way out is PlatformExit.
__declspec(__aborts) __declspec(__watcall) extern void mw_exit(uint8_t code);

// Machine state.

// How start-up went, which is also the program's exit code.
enum PlatformStatus {
  kPlatformOk = 0,
  kPlatformUnsupportedVideo = 1,  // no display adapter the game can use
  kPlatformRestoreFailed = 2,     // the machine's state was not put back; main
                                  // also uses it when the display or the menu
                                  // fails
  kPlatformUnsupportedDos = 3,    // DOS older than 3.30
  kPlatformFileUnreadable = 4     // a game file is missing or cannot be read
};

// What the program found when it started: the DOS version, the display, and
// the machine state that it changes and has to put back before it exits.
typedef struct PlatformState {
  uint8_t dos_major;             // the 3 of DOS 3.30
  uint8_t dos_minor;             // the 30
  uint8_t bios_video_mode;       // the screen's BIOS mode at the start
  uint8_t master_pic_mask;       // interrupt lines 0..7 at the start: bit set,
                                 // line off
  uint8_t slave_pic_mask;        // the same for lines 8..15
  uint16_t VideoDetectResult;    // low byte: the display adapter (enum
                                 // VideoMode, i_video.h), 0 for none; high
                                 // byte: 0xff for a monochrome display
  uint8_t environment_captured;  // 1 once the masks and the mode are saved
} PlatformState;

// Saves the machine state and tests whether the machine can run the game: it
// needs DOS 3.30 and an EGA or a VGA. (With an EGA only the title and the
// menus run; a flight needs a VGA.) The state is saved even if the machine
// fails the test, so PlatformRestore may always be called.
enum PlatformStatus PlatformInitialize(void);

// Puts back the video mode and the interrupt masks that PlatformInitialize
// saved. Does nothing if that has not run.
void PlatformRestore(void);

// Whether the video mode and the interrupt masks are the saved ones again.
// Returns 0 if none were saved.
uint8_t PlatformEnvironmentIsRestored(void);

// Sets a BIOS video mode, which also clears the screen.
void PlatformSetVideoMode(uint8_t mode);

// Stops the motors of the floppy drives. The game calls this once it has read
// what it needs, because the timer of the BIOS that would do it no longer runs.
void FloppyMotorOff(void);

// Quits to DOS with exit code `code`. It puts nothing back, so the caller
// (ShutdownAndExit) restores the machine first. Does not return.
__declspec(__aborts) void PlatformExit(uint8_t code);

// The process: command line, memory, console.

enum {
  kDosCommandArgumentCapacity = 6,  // arguments beyond these are ignored
  kDosCommandTailCapacity = 127     // characters, all that fits in the PSP
};

// The command line, split into arguments. It must not be copied, because
// the arguments point into its own `storage`.
typedef struct DosCommandLine {
  uint8_t count;                                       // arguments found
  const char *arguments[kDosCommandArgumentCapacity];  // each ends with a 0
  char storage[kDosCommandTailCapacity + 1];           // their text
} DosCommandLine;

// The segment of the program segment prefix (PSP), where DOS leaves the
// command line and says how much memory the program has. The project's own
// entry point (i_start.asm) stores it here. An image that starts through
// the Open Watcom startup code uses that code's _psp instead.
extern uint16_t DosPspSegment;

// Returns how much memory the program owns from `segment` on, in paragraphs
// of 16 bytes, or 0 if `segment` is outside the program's memory block.
uint16_t DosOwnedParagraphsFrom(uint16_t segment);

// Splits the command line into arguments, in place of the C library's argc
// and argv. Unlike argv, the first is not the program's name. Spaces and
// tabs separate arguments, except inside double quotes, and the quotes
// themselves are dropped.
void DosReadCommandLine(DosCommandLine *command_line);

// Reads an unsigned decimal number, up to the first character that is not a
// digit. No digits give 0, and a number above 65535 wraps.
uint16_t DosParseUnsigned(const char *text);

// RETAL_DOS_ENTRY is 1 in an image that starts at the project's own entry
// point (i_start.asm) and 0 in one that keeps the Open Watcom startup code.
#ifndef RETAL_DOS_ENTRY
#define RETAL_DOS_ENTRY 0
#endif

// Whether the image has to call DosReclaimProcessMemory (below). It does if
// it starts through the Open Watcom startup code and has the regions linked
// in. The project's own entry never gives memory back, and a test that
// allocates its regions owns them already.
#if !RETAL_DOS_ENTRY && !defined(RETAL_TEST_DYNAMIC_SEGMENTS)
#define RETAL_RECLAIM_PROCESS_MEMORY 1
#else
#define RETAL_RECLAIM_PROCESS_MEMORY 0
#endif

#if RETAL_RECLAIM_PROCESS_MEMORY
// Takes back the memory of the regions (m_segments.h), which the Open Watcom
// startup code has returned to DOS. Call this before anything stores into a
// region, because the first store would otherwise overwrite one of DOS's
// memory control blocks. Prints a message if DOS refuses.
void DosReclaimProcessMemory(void);
#endif

// Prints a string and a line end on standard output. Errors are ignored.
void DosPuts(const char *text);

// Resource files.

// The game's art, maps, models and sound driver are in two files, RETAL.00
// and RETAL.01 (resource.h). They are looked for in the current directory
// unless ResourceIoSetRoot names another one.

// Sets the directory of the resource files, with or without a backslash at
// its end. If it is longer than 70 characters, every later open fails. A file
// that is open already stays the one that is read.
void ResourceIoSetRoot(const char *root);

// Reads `length` bytes at `offset` of resource file `file_id`, 0 or 1. Returns
// 0 if it got them all. The file stays open for the next read, until the other
// one is needed, something fails, or ResourceIoClose closes it.
uint8_t ResourceIoRead(uint8_t file_id, uint32_t offset, uint8_t __far *buffer,
                       uint16_t length);

// Closes the resource file that is open, if there is one.
void ResourceIoClose(void);

#endif  // RETAL_I_DOS_H
