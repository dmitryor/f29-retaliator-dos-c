// i_dos.c: The DOS side of the machine (i_dos.h). In order: finding the
// display adapter, saving and restoring the machine state, memory, the
// command line, text output, and the resource files.

#include "i_dos.h"

#include <conio.h>
#include <dos.h>
#include <fcntl.h>
#include <i86.h>
#include <stdlib.h>
#include <string.h>

#include "m_segments.h"
#include "i_local.h"
#include "i_video.h"

// The calls to the BIOS and DOS, defined further down.
static void PlatformHwQueryDosVersion(uint8_t *major, uint8_t *minor);
static uint8_t PlatformHwReadBiosVideoMode(void);
static void PlatformHwSetBiosVideoMode(uint16_t mode);
static uint8_t PlatformHwQueryVgaDcc(uint8_t *primary, uint8_t *alternate);
static uint8_t PlatformHwQueryEgaSwitches(uint8_t *switches);

// asm: TranslateHwidToVideoMode d646..d660
// Turns the BIOS's code for a kind of display into the game's number for it,
// in the form of PlatformState.VideoDetectResult. A code that is not in the
// table counts as no display, and that includes the MCGA of the small PS/2s.
static uint16_t TranslateHwidToVideoMode(uint8_t hwid) {
  // Bit 7 marks a monochrome display.
  static const uint8_t HwidToModeTable[9] = {
      0x00,                  // 0  no display
      0x81,                  // 1  MDA
      0x03,                  // 2  CGA
      0x00,                  // 3  not used
      kVideoModeEga,         // 4  EGA, colour
      0x80 | kVideoModeEga,  // 5  EGA, monochrome
      0x00,                  // 6  PGA
      0x80 | kVideoModeVga,  // 7  VGA, monochrome
      kVideoModeVga};        // 8  VGA, colour
  uint16_t entry;
  uint16_t high_byte;

  if (hwid >= sizeof(HwidToModeTable)) {
    hwid = 0;
  }
  entry = HwidToModeTable[hwid];
  high_byte = (entry & 0x80) != 0 ? 0xff00 : 0x0000;
  return high_byte | (entry & 0x7f);
}

// asm: DetectVideoHW d5ca..d646 -> none: d643 exits when the Tandy probe's
//   cache shrink underflows; the port has no probe (deliberate D018 below).
// Finds the display adapter. The BIOS of a VGA answers first. It may report
// two displays, and then the better one counts. Without a VGA the BIOS of an
// EGA is asked for the switches on the card, which say what display it has.
// If neither answers, the result is 0 and the game cannot run.
// deliberate D018 d605..d643: no CRTC and B800 probe (@@ProbeCrt,
//   @@ProbeTandyPaging), so no Tandy 1000 or PCjr detection and no 64K cache
//   shrink (d63c). Start-up refuses everything below an EGA, and a flight
//   refuses everything but a VGA.
static __inline uint16_t DetectVideoHW(void) {
  uint8_t primary;
  uint8_t alternate;
  uint8_t switches;
  uint16_t shift_count;
  uint8_t shifted_out_bit;
  uint16_t primary_mode;
  uint16_t alternate_mode;

  if (PlatformHwQueryVgaDcc(&primary, &alternate)) {
    primary_mode = TranslateHwidToVideoMode(primary);
    alternate_mode = TranslateHwidToVideoMode(alternate);
    if ((alternate_mode & 0x00ff) > (primary_mode & 0x00ff)) {
      return alternate_mode;
    }
    return primary_mode;
  }

  if (!PlatformHwQueryEgaSwitches(&switches)) {
    return 0;
  }

  // The switch settings 4, 5, 10 and 11 mean a monochrome display, which
  // counts as an MDA (1) and is refused. Halved, they are 2 and 5, and those
  // are the shifts that move a 1 out of 0x12.
  shift_count = (switches >> 1) & 7;
  shifted_out_bit = 0;
  if (shift_count != 0) {
    shifted_out_bit = (0x12 >> (shift_count - 1)) & 1;
  }
  return shifted_out_bit != 0 ? 0xff01 : kVideoModeEga;
}

// DOS 3.30 or later. The minor version counts in hundredths.
static __inline uint8_t IsSupportedDos(uint8_t major, uint8_t minor) {
  return major > 3 || (major == 3 && minor >= 30);
}

PlatformState g_platform;

enum {
  // Where the BIOS keeps the state of the Shift and lock keys, which floppy
  // motors run (bits 0 to 3), and the number of the current video mode.
  kBiosDataAreaSegment = 0x0040,
  kBiosShiftStateOffset = 0x0017,
  kBiosFloppyMotorStatusOffset = 0x003f,
  kBiosDataAreaVideoModeOffset = 0x0049,
  // Every bit but Scroll Lock, Num Lock and Caps Lock.
  kBiosShiftStateWithoutLocks = 0x8f,
  // The floppy controller's output register, and the value that leaves the
  // controller on with all four motors off.
  kFloppyControlPort = 0x03f2,
  kFloppyMotorsOff = 0x0f
};

// asm: InitHardware d552..d5a1
// deliberate D002 d552..d5a1: DOS 3.30 or later, not 2.0.
// deliberate D025 d58c..d596: the memory refresh keeps the BIOS's rate. The
//   original halves it to gain speed (timer channel 1, reloaded with 0x22).
// gap d55f: no free-memory check, so no exit code 2 for too little memory.
//   The port's 2 means something else (enum PlatformStatus).
// Emptying the resource cache (d596) is ResourceCacheReset, which main calls
// after this.
enum PlatformStatus PlatformInitialize(void) {
  PlatformHwQueryDosVersion(&g_platform.dos_major, &g_platform.dos_minor);

  g_platform.bios_video_mode = PlatformHwReadBiosVideoMode();
  g_platform.slave_pic_mask = PlatformHwReadPicMask(SLAVE_PIC_MASK_PORT);
  g_platform.master_pic_mask = PlatformHwReadPicMask(MASTER_PIC_MASK_PORT);
  g_platform.environment_captured = 1;

  if (!IsSupportedDos(g_platform.dos_major, g_platform.dos_minor)) {
    return kPlatformUnsupportedDos;
  }
  *(uint8_t __far *)MK_FP(kBiosDataAreaSegment, kBiosShiftStateOffset) &=
      kBiosShiftStateWithoutLocks;

  g_platform.VideoDetectResult = DetectVideoHW();
  if ((uint8_t)g_platform.VideoDetectResult < kVideoModeTandy) {
    return kPlatformUnsupportedVideo;
  }
  return kPlatformOk;
}

// asm: RestoreVideoModeAndTerminate d5a1..d5ca
// gap d5bc..d5c4: the original overwrites its own code before it quits
//   (with INT 96h), so that none of it stays in memory. The port does not.
void PlatformRestore(void) {
  if (!g_platform.environment_captured) {
    return;
  }

  PlatformHwSetBiosVideoMode(g_platform.bios_video_mode);
  PlatformHwWritePicMask(MASTER_PIC_MASK_PORT, g_platform.master_pic_mask);
  PlatformHwWritePicMask(SLAVE_PIC_MASK_PORT, g_platform.slave_pic_mask);
}

uint8_t PlatformEnvironmentIsRestored(void) {
  if (!g_platform.environment_captured) {
    return 0;
  }
  return PlatformHwReadBiosVideoMode() == g_platform.bios_video_mode &&
         PlatformHwReadPicMask(MASTER_PIC_MASK_PORT) ==
             g_platform.master_pic_mask &&
         PlatformHwReadPicMask(SLAVE_PIC_MASK_PORT) ==
             g_platform.slave_pic_mask;
}

void PlatformSetVideoMode(uint8_t mode) {
  PlatformHwSetBiosVideoMode(mode);
}

// asm: FloppyMotorOff d53d..d552
void FloppyMotorOff(void) {
  _disable();
  outp(kFloppyControlPort, kFloppyMotorsOff);
  // Tell the BIOS, so that it starts them again for the next read.
  *(uint8_t __far *)MK_FP(kBiosDataAreaSegment, kBiosFloppyMotorStatusOffset) &=
      0xf0;
  _enable();
}

// port-only: the original quits to DOS in RestoreVideoModeAndTerminate. This
//   is a routine of its own because an image with the Open Watcom startup
//   code has to end through that library's exit.
void PlatformExit(uint8_t code) {
#if RETAL_DOS_ENTRY
  mw_exit(code);
#else
  exit(code);
#endif
}

enum {
  // What the BIOS of a VGA leaves in AL when asked for the displays. Any
  // other value means that it does not know the question.
  kVgaDccSupportedSignature = 0x1a,
  // What is in BL when the EGA is asked for its settings. Still there
  // afterwards, it means that there is no EGA.
  kEgaInfoUnsupportedSignature = 0x10
};

static __inline void PlatformHwQueryDosVersion(uint8_t *major, uint8_t *minor) {
  uint16_t version = mw_dos_get_version();

  *major = version;
  *minor = version >> 8;
}

static uint8_t PlatformHwReadBiosVideoMode(void) {
  const uint8_t __far *video_mode = (const uint8_t __far *)MK_FP(
      kBiosDataAreaSegment, kBiosDataAreaVideoModeOffset);
  return *video_mode;
}

static __inline void PlatformHwSetBiosVideoMode(uint16_t mode) {
  mw_bios_set_video_mode(mode);
}

uint8_t PlatformHwReadPicMask(uint16_t port) {
  return inp(port);
}

void PlatformHwWritePicMask(uint16_t port, uint16_t mask) {
  outp(port, mask);
}

// Asks a VGA which displays there are. Stores the codes of the active one
// and the other one and returns 1, or returns 0 if there is no VGA.
static __inline uint8_t PlatformHwQueryVgaDcc(uint8_t *primary,
                                              uint8_t *alternate) {
  uint32_t result = mw_bios_get_display_combination_code();

  if ((uint8_t)result != kVgaDccSupportedSignature) {
    return 0;
  }
  // The high word is the BIOS's BX: BL the active display, BH the other.
  *primary = result >> 16;
  *alternate = result >> 24;
  return 1;
}

// Stores the setting of the switches on an EGA and returns 1, or returns 0
// if there is no EGA.
static __inline uint8_t PlatformHwQueryEgaSwitches(uint8_t *switches) {
  uint32_t result = mw_bios_get_ega_info();

  if ((uint8_t)result == kEgaInfoUnsupportedSignature) {
    return 0;
  }
  // The high word is the BIOS's CX, with the switches in CL.
  *switches = result >> 16;
  return 1;
}

enum {
  // The command line in the PSP: a byte for its length, then the text.
  kPspCommandTailLengthOffset = 0x80,
  kPspCommandTailTextOffset = 0x81,
  // The file handle of standard output, which DOS opens for every program.
  kDosStandardOutput = 1
};

#if !RETAL_DOS_ENTRY
uint16_t DosPspSegment;
#endif

#if RETAL_RECLAIM_PROCESS_MEMORY
void DosReclaimProcessMemory(void) {
  union REGS registers;
  struct SREGS segment_registers;
  // CSCRATCH has to stay the last region that the linker places
  // (tools/dos_arena.lnk), because the program is taken to end behind it.
  uint16_t arena_end = FP_SEG(ScratchFar(0)) + (kScratchBytes >> 4);

  segread(&segment_registers);
  segment_registers.es = _psp;
  // DOS: resize the memory block at ES to BX paragraphs. If DOS refuses it
  // offers a size in BX, but do not try again with that. It would be too
  // small for the regions.
  registers.x.ax = 0x4a00;
  registers.x.bx = arena_end - _psp;
  int86x(0x21, &registers, &registers, &segment_registers);
  if (registers.x.cflag) {
    DosPuts("retal-c: cannot reclaim the region arena");
  }
}
#endif  // RETAL_RECLAIM_PROCESS_MEMORY

// port-only: the original takes the top of memory DOS passes at entry.
// The size comes from the memory control block that DOS keeps one paragraph
// below the PSP. The top of memory would be wrong here for an image with the
// Open Watcom startup code, which owns nothing above its regions, and for a
// test that has its regions on the heap.
uint16_t DosOwnedParagraphsFrom(uint16_t segment) {
#if RETAL_DOS_ENTRY
  uint16_t psp = DosPspSegment;
#else
  uint16_t psp = _psp;
#endif
  uint16_t end = psp + *(const uint16_t __far *)MK_FP(psp - 1, 3);

  if (segment <= psp || segment >= end) {
    return 0;
  }
  return end - segment;
}

static __inline uint8_t IsArgumentSpace(char character) {
  return character == ' ' || character == '\t';
}

void DosReadCommandLine(DosCommandLine *command_line) {
#if RETAL_DOS_ENTRY
  uint16_t psp = DosPspSegment;
#else
  uint16_t psp = _psp;
#endif
  const char __far *source =
      (const char __far *)MK_FP(psp, kPspCommandTailTextOffset);
  const char __far *end;
  char *out = command_line->storage;
  uint8_t length =
      *(const uint8_t __far *)MK_FP(psp, kPspCommandTailLengthOffset);

  if (length > kDosCommandTailCapacity) {
    length = kDosCommandTailCapacity;
  }
  // `source` stops at `end` in every loop below. The text in the PSP has no
  // 0 at its end.
  end = source + length;
  command_line->count = 0;
  *out = '\0';
  while (command_line->count < kDosCommandArgumentCapacity) {
    uint16_t quoted = 0;

    while (source != end && IsArgumentSpace(*source)) {
      ++source;
    }
    if (source == end) {
      break;
    }
    command_line->arguments[command_line->count++] = out;
    for (; source != end; ++source) {
      char character = *source;

      if (character == '"') {
        quoted = !quoted;
      } else if (!quoted && IsArgumentSpace(character)) {
        break;
      } else {
        *out++ = character;
      }
    }
    *out++ = '\0';
  }
}

uint16_t DosParseUnsigned(const char *text) {
  uint16_t value = 0;

  while (*text >= '0' && *text <= '9') {
    value = value * 10 + (uint16_t)(*text - '0');
    ++text;
  }
  return value;
}

void DosPuts(const char *text) {
  static const char kCrLf[] = "\r\n";
  uint16_t length = 0;
  unsigned written;

  while (text[length] != '\0') {
    ++length;
  }
  (void)mw_dos_write(kDosStandardOutput, text, length, &written);
  (void)mw_dos_write(kDosStandardOutput, kCrLf, sizeof(kCrLf) - 1, &written);
}

// The size of the path below, with the 0 at its end.
#define RESOURCE_PATH_CAPACITY 80

// The path of the resource file, and where in it the digit is that makes it
// RETAL.00 or RETAL.01. (ResourcePath d395, FilenameDigits d3a2.)
static char g_resource_path[RESOURCE_PATH_CAPACITY] = "RETAL.00";
static char *g_resource_digit = g_resource_path + 7;

void ResourceIoSetRoot(const char *root) {
  static const char kFilename[] = "RETAL.00";
  size_t root_length = strlen(root);
  char *out = g_resource_path;

  // Too long: with an empty path every open fails.
  if (root_length + sizeof(kFilename) >= sizeof(g_resource_path)) {
    g_resource_path[0] = '\0';
    return;
  }
  memcpy(out, root, root_length);
  out += root_length;
  if (root_length != 0 && out[-1] != '\\') {
    *out++ = '\\';
  }
  memcpy(out, kFilename, sizeof(kFilename));
  g_resource_digit = out + sizeof(kFilename) - 2;
}

// The resource file that is open, 0 or 1, or none.
// (Smc_OpenResourceFile, d236.)
enum {
  kNoResourceFile = 0xff
};
static uint8_t g_resource_file = kNoResourceFile;
static int g_resource_handle;

// asm: CloseActiveResource d32a..d33f
void ResourceIoClose(void) {
  if (g_resource_file != kNoResourceFile) {
    g_resource_file = kNoResourceFile;
    (void)mw_dos_close(g_resource_handle);
  }
}

// asm: LoadResourceFromFile d22e..d27f
// asm: LoadResourceFromFile d2e3..d2e8
// asm: CallDosFailOnCriticalError d3a9..d3be
// deliberate D024 d22e..d27f: the original finds the files only in \RETAL on
//   the current drive (ResourcePath, d395), the port only in the current
//   directory or the one named on the command line.
uint8_t ResourceIoRead(uint8_t file_id, uint32_t offset, uint8_t __far *buffer,
                       uint16_t length) {
  unsigned observed;

  if (file_id != g_resource_file) {
    ResourceIoClose();
    *g_resource_digit = '0' + file_id;
    if (mw_dos_open(g_resource_path, O_RDONLY, &g_resource_handle) != 0) {
      return 1;
    }
    g_resource_file = file_id;
  }
  if (mw_lseek(g_resource_handle, offset, MW_SEEK_SET) < 0 ||
      mw_dos_read(g_resource_handle, buffer, length, &observed) != 0 ||
      observed != length) {
    ResourceIoClose();
    return 1;
  }
  return 0;
}
