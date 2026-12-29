// i_irq.c: The hardware behind input and timing (i_irq.h): the interrupt
// handlers for the timer and the keyboard, the reading of the joystick, the
// PS/2 mouse, and the routines that install and remove them all. What the
// keys and the times mean is worked out in i_input.c.

#include "i_irq.h"

#include <conio.h>
#include <i86.h>

#include "m_math.h"
#include "m_sfx.h"
#include "i_input.h"
#include "i_local.h"

// I/O ports.
#define PIT_CHANNEL_0_PORT 0x40    // timer channel 0 count
#define PIT_CONTROL_PORT 0x43      // timer mode and latch commands
#define KEYBOARD_DATA_PORT 0x60    // scancodes in, commands out
#define KEYBOARD_ACK_PORT 0x61     // bit 7 pulses the keyboard acknowledge
#define KEYBOARD_STATUS_PORT 0x64  // bit 0 answer waiting, bit 1 still busy
#define GAMEPORT 0x201             // joystick axes and buttons

static volatile uint8_t g_installed;
static MwInterruptHandler g_old_timer_handler;
static MwInterruptHandler g_old_keyboard_handler;
static TimerState g_timer_state;

// asm: SetTimerDivisor f861..f87e
// Sets how often the timer interrupt comes: 1193182 / `divisor` times a
// second. A divisor of 0 counts as 65536, the 18.2 times of the BIOS. Mode 3
// (square wave, in the 0x36) makes the counter count by twos, which
// ReadGameportInput relies on.
static __inline void ProgramPit(uint16_t divisor) {
  outp(PIT_CONTROL_PORT, 0x36);
  outp(PIT_CHANNEL_0_PORT, (uint8_t)divisor);
  outp(PIT_CHANNEL_0_PORT, HiU8(divisor));
}

// asm: WaitKbInputEmpty 2a4e..2a5c
// Waits until the keyboard can take a byte. Returns 0 if it is still busy
// after 65535 looks.
static __inline uint8_t WaitKeyboardInputBuffer(void) {
  uint16_t remaining = 65535u;

  do {
    if ((inp(KEYBOARD_STATUS_PORT) & 2) == 0) {
      return 1;
    }
    --remaining;
  } while (remaining != 0);
  return 0;
}

// asm: SendKeyboardCommands 2a0f..2a4e
// Sends one byte to the keyboard and waits for the answer: 0xfa for yes, or
// 0xfe for "again". Sends it three times at most. Returns 1 if the keyboard
// took it.
static uint8_t SendKeyboardByte(uint8_t value) {
  uint8_t retries;

  for (retries = 0; retries < 3; ++retries) {
    uint16_t remaining = 16384;

    if (!WaitKeyboardInputBuffer()) {
      return 0;
    }
    outp(KEYBOARD_DATA_PORT, value);
    do {
      if ((inp(KEYBOARD_STATUS_PORT) & 1) != 0) {
        uint8_t reply = inp(KEYBOARD_DATA_PORT);
        if (reply == 0xfa) {
          return 1;
        }
        if (reply == 0xfe) {
          break;
        }
      }
      --remaining;
    } while (remaining != 0);
  }
  return 0;
}

// asm: SendKeyboardCommands 2a0f..2a4e
// Sends the repeat rate (0xf3, with 0 for the fastest: 30 a second after a
// quarter of a second) and the lamps (0xed, with 0 for all off). A keyboard
// that does not answer to one of them, as on an XT, is sent no more.
static void SendKeyboardSetup(void) {
  static const uint8_t kCommands[4] = {0xf3, 0, 0xed, 0};
  uint16_t index;

  for (index = 0; index < 4; ++index) {
    if (!SendKeyboardByte(kCommands[index])) {
      return;
    }
  }
}

// These two run in the timer interrupt, on whatever stack is in use then.
// The debug build's stack check would fail there, so it is off.
#pragma off (check_stack)

// Stores the joystick buttons. They are the high four bits of `port`, the
// byte from the game port with its bits inverted, so that 1 means pressed.
// A button counts only while the axis with its number is in use.
// (StoreJoystickButtons, 2d0c.)
static __inline void StoreJoystickButtons(uint8_t port) {
  g_input_state.JoystickButtonState = (port >> 4) & g_joystick.AxisMask;
}

// asm: UpdateJoystickButtons 2cff..2d1a
// asm: PollAmstradMouseOrButtons 2d1a..2d34
// Reads the joystick buttons again, so that they are at most 20 ms old when the
// game looks at them. ReadGameportInput has to run first, to find out which
// axes, and so which buttons, there are.
// deliberate D014 2d21..2d33: no Amstrad mouse counters. In the original
//   this reads them instead of the buttons if that mouse is installed
//   (InstalledDrivers bit 0x20).
static __inline void PollAmstradMouseOrButtons(void) {
  if ((g_input_state.JoystickButtonState & kJoystickButtonsUnread) == 0) {
    StoreJoystickButtons(~inp(GAMEPORT));
  }
}
#pragma pop (check_stack)

// asm: Int08hTimerHandler f87e..f8d8
// The timer interrupt, 500 times a second. Each one moves the sound effects
// on. Every fifth one is a tick of the game clock, and on the odd ticks, 50
// times a second, it also reads the joystick buttons and plays the music.
// The BIOS's own handler is never called, so the time of day of DOS stands
// still while the game runs.
// settled src/s_player.h f8b3: IntegrateGStrain runs from the frame
//   loop, and from a_fly.c's WaitPausedInput on a paused odd tick.
// deliberate doc/game/irq-input.md f888: every interrupt also counts in
//   interrupt_count, from which WaitPausedInput replays a paused odd tick's
//   g strain; one increment per interrupt.
static void __interrupt __far TimerInterruptHandler(void) {
  g_sfx_driver_far_ptr(kSfxServiceCueTones, 0);
  // The busy bit is the original's. It guards against a second start, but no
  // timer interrupt can come before this one has ended.
  if (TimerStateAdvance(&g_timer_state) &&
      (g_timer_state.GameTickLow & 1) != 0) {
    PollAmstradMouseOrButtons();
    if (g_timer_state.VoiceTickInhibit == 0) {
      g_timer_state.VoiceTickInhibit |= kVoiceTickBusy;
      g_sfx_driver_far_ptr(kSfxTickVoices, 0);
      g_timer_state.VoiceTickInhibit = 0;
    }
  }
  outp(MASTER_PIC_COMMAND_PORT, PIC_END_OF_INTERRUPT);
}

// Turns interrupts off and returns the flags from before. RestoreFlags puts
// them back, which turns interrupts on again only if they were on.
static uint16_t SaveFlagsAndDisable(void);
#pragma aux SaveFlagsAndDisable = \
    "pushf"                        \
    "cli"                          \
    "pop ax"                       \
    value [ax] modify exact [ax];

static void RestoreFlags(uint16_t flags);
#pragma aux RestoreFlags = \
    "push ax"               \
    "popf"                  \
    parm [ax] modify exact [];

// asm: ReadPitCounter0 2d5a..2d6b
// Returns the present count of the timer. It runs from RETAL_PIT_DIVISOR
// down to 0, by twos, and starts again.
static uint16_t ReadPitCounter0(void) {
  uint8_t low;

  outp(PIT_CONTROL_PORT, 6);
  low = inp(PIT_CHANNEL_0_PORT);
  return low | (uint16_t)inp(PIT_CHANNEL_0_PORT) << 8;
}

// asm: ReadGameportInput 2c37..2ccb
// Writing to the game port sets a bit for each of the four axes. The bit
// stays on for longer the further the stick is over, so the loop watches the
// port and the timer until every axis in use has gone off, or until
// kJoystickRange counts (5 ms) have passed.
//
// `elapsed` is what is left of that time, in timer counts. It runs down from
// kJoystickRange, and below 0 the time is up. The timer counts down as well,
// so `elapsed` is simply its count plus `base`. But the counter starts again
// every millisecond (twice per interrupt, because it counts by twos). That
// shows as a high byte above the one before, and then RETAL_PIT_DIVISOR is
// taken off `base` to make up for it. `pending` has the axes that are still
// on. Those left in it at the end are not there, and go out of AxisMask.
void ReadGameportInput(void) {
  uint16_t times[4] = {0, 0, 0, 0};
  uint8_t pending = g_joystick.AxisMask;

  if (pending != 0) {
    uint16_t base = kJoystickRange;
    uint16_t elapsed;
    uint16_t count;
    uint16_t flags;
    uint8_t port;

    flags = SaveFlagsAndDisable();
    outp(GAMEPORT, 0);
    count = ReadPitCounter0();
    base -= count;
    port = ~inp(GAMEPORT);
    RestoreFlags(flags);
    if ((port & 0x0f) != 0) {
      // An axis that is off right after the start ends the reading at once.
      // A bug of the original decides which axes are in use after that: the
      // high byte of the timer's count flips their bits, which is chance.
      // (2c5f, 2cb7.)
      pending = HiU8(count);
    } else {
      StoreJoystickButtons(port);
      pending = g_joystick.AxisMask;
      elapsed = count + base;
      for (;;) {
        // The count of the last time round. Once the time is up `elapsed` is
        // 0, and this is no longer a count at all.
        uint8_t previous_high = HiU8(elapsed - base);
        uint8_t finished;

        count = ReadPitCounter0();
        port = inp(GAMEPORT);
        if (HiU8(count) > previous_high) {
          base -= RETAL_PIT_DIVISOR;
        }
        elapsed = count + base;
        finished = ~port & pending;
        if ((int16_t)elapsed < 0) {
          // The time is up. An axis that went off just now still counts, with
          // a time of 0, and then the loop goes on. If none did, the rest are
          // not there.
          if (finished == 0) {
            break;
          }
          elapsed = 0;
        } else if (finished == 0) {
          continue;
        }
        pending ^= finished;
        if ((finished & 1) != 0) {
          times[0] = elapsed;
        }
        if ((finished & 2) != 0) {
          times[1] = elapsed;
        }
        if ((finished & 4) != 0) {
          times[2] = elapsed;
        }
        if ((finished & 0x08) != 0) {
          times[3] = elapsed;
        }
        if (pending == 0) {
          break;
        }
      }
    }
  }
  StoreJoystickAxes(times);
  g_joystick.AxisMask ^= pending;
  g_input_state.JoystickButtonState &= g_joystick.AxisMask;
}

// asm: KbIsr 2b58..2bda
// The keyboard interrupt, at each press and each release of a key. Takes the
// scancode and tells the keyboard so, with a pulse on bit 7 of port 0x61.
// deliberate doc/game/irq-input.md 2b92..2bb3: no Amstrad PC1512 mouse probe
//   (ports 0x78 and 0x7a), so the scancodes 0x7d and 0x7e set and clear
//   MouseButtonState bits 0 and 1 whether or not the probe would have found
//   the mouse.
static void __interrupt __far KeyboardInterruptHandler(void) {
  uint16_t scan_code = inp(KEYBOARD_DATA_PORT);
  uint16_t acknowledge = inp(KEYBOARD_ACK_PORT);

  outp(KEYBOARD_ACK_PORT, acknowledge | 0x80);
  outp(KEYBOARD_ACK_PORT, acknowledge);
  KeyboardHandleScanCode(&g_input_state, scan_code);
  outp(MASTER_PIC_COMMAND_PORT, PIC_END_OF_INTERRUPT);
}

// The mouse buttons at the last packet. (@@Smc_Ps2LastButtons, 299a.)
static uint8_t g_ps2_buttons;

// This runs in the mouse interrupt, on whatever stack is in use then, so the
// debug build's stack check is off here too.
#pragma off (check_stack)

// asm: HandlePs2MouseEvent 296c..29b8
// `dx` and `dy` are the low 8 bits of signed 9-bit numbers. Their signs are
// in `status`, bit 4 for X and bit 5 for Y. The buttons are in its bits 0
// (left) and 1 (right), the other way round than in MouseButtonState, and
// are stored only when they change.
void HandlePs2MouseEvent(uint8_t status, uint8_t dx, uint8_t dy) {
  uint8_t buttons;

  g_input_state.MouseY += (status & 0x20) != 0 ? dy | 0xff00 : dy;
  g_input_state.MouseX += (status & 0x10) != 0 ? dx | 0xff00 : dx;
  buttons = status & 3;
  if (buttons != g_ps2_buttons) {
    g_ps2_buttons = buttons;
    g_input_state.MouseButtonState = (g_input_state.MouseButtonState & 0xfc) |
                                     (buttons & 1) << 1 | buttons >> 1;
  }
}
#pragma pop (check_stack)

// The mouse drivers that are installed, one bit each. (InstalledDrivers,
// 25a9.)
// deliberate D014 29ef..2a0f: only the PS/2 driver (0x01) is ported, not the
//   serial (0x10, 0x08), InPort (0x04) or Logitech bus (0x02) ones.
#define INPUT_DRIVER_PS2 0x01
static uint8_t g_installed_drivers;

// The DOS major version, the 3 of DOS 3.30.
static uint8_t DosMajorVersion(void);
#pragma aux DosMajorVersion = \
    "mov ah,30h"               \
    "int 21h"                  \
    value [al] modify exact [ax bx cx];

// The BIOS's list of what is in the machine, low byte. Bit 2 is the PS/2
// mouse.
static uint8_t BiosEquipmentLow(void);
#pragma aux BiosEquipmentLow = \
    "int 11h"                   \
    value [al] modify exact [ax];

// Asks the BIOS to do something with the PS/2 mouse. Returns 0 if it worked
// and 0xff if not. InstallPs2Mouse has the functions.
static uint8_t Ps2MouseBiosCall(uint8_t function, uint16_t bx_value);
#pragma aux Ps2MouseBiosCall = \
    "mov ah,0c2h"               \
    "int 15h"                   \
    "sbb al,al"                 \
    parm [al] [bx] value [al] modify exact [ax bx];

// Has the BIOS call `handler` whenever the mouse has moved or a button has
// changed. Returns 0 if it worked and 0xff if not.
static uint8_t Ps2MouseSetHandler(void(__far *handler)(void));
#pragma aux Ps2MouseSetHandler = \
    "mov ax,0c207h"               \
    "int 15h"                     \
    "sbb al,al"                   \
    parm [es bx] value [al] modify exact [ax bx];

// asm: InstallPs2Mouse 2928..296c
// Installs the PS/2 mouse, if the machine can have one and the BIOS has found
// one. It counts as installed even if one of the calls fails, which ends the
// sequence.
static __inline void InstallPs2Mouse(void) {
  // The BIOS's code for the kind of machine: 0xfc an AT, 0xfa a PS/2 model
  // 30, 0xf8 and below later ones.
  uint8_t model = *(const uint8_t __far *)MK_FP(0xf000, 0xfffe);

  if (model != 0xfc && model != 0xfa && model > 0xf8) {
    return;
  }
  if (DosMajorVersion() < 3 || (BiosEquipmentLow() & 4) == 0) {
    return;
  }
  g_installed_drivers |= INPUT_DRIVER_PS2;
  // In this order: packets of 3 bytes, 8 counts to the millimetre, 60
  // packets a second, the handler, and on.
  (void)(Ps2MouseBiosCall(0x05, 0x0300) == 0 &&
         Ps2MouseBiosCall(0x03, 0x0300) == 0 &&
         Ps2MouseBiosCall(0x02, 0x0300) == 0 &&
         Ps2MouseSetHandler(Ps2MouseEntry) == 0 &&
         Ps2MouseBiosCall(0x00, 0x0100) == 0);
}

// asm: InstallInputDrivers 29e0..2a0f
// Installs the drivers in `drivers` that are not installed yet.
static __inline void InstallInputDrivers(uint8_t drivers) {
  drivers &= ~g_installed_drivers;
  if ((drivers & INPUT_DRIVER_PS2) != 0) {
    InstallPs2Mouse();
  }
}

// asm: RemovePs2Mouse 29b8..29c0
// asm: RemoveInputDrivers 29c0..29e0
// Removes the drivers in `drivers` that are installed. For the PS/2 mouse
// the BIOS is told to turn it off.
static __inline void RemoveInputDrivers(uint8_t drivers) {
  drivers &= g_installed_drivers;
  g_installed_drivers ^= drivers;
  if ((drivers & INPUT_DRIVER_PS2) != 0) {
    (void)Ps2MouseBiosCall(0x00, 0x0000);
  }
}

// asm: HijackIVT f80e..f837
void IrqServicesInitialize(void) {
  uint16_t master_mask;

  if (g_installed) {
    return;
  }
  TimerStateInitialize(&g_timer_state);
  InputStateInitialize(&g_input_state);

  _disable();
  g_old_timer_handler = mw_dos_getvect(0x08);
  g_old_keyboard_handler = mw_dos_getvect(0x09);
  mw_dos_setvect(0x08, TimerInterruptHandler);
  mw_dos_setvect(0x09, KeyboardInterruptHandler);
  DivideUnwindInstall();
  ProgramPit(RETAL_PIT_DIVISOR);
  // Let the timer and the keyboard interrupt through (lines 0 and 1).
  master_mask = PlatformHwReadPicMask(MASTER_PIC_MASK_PORT);
  PlatformHwWritePicMask(MASTER_PIC_MASK_PORT, master_mask & 0xfc);
  g_installed = 1;
  // The BIOS needs interrupts to set up the mouse. The keyboard is sent its
  // commands with interrupts off, or the handler above would take the
  // answers.
  _enable();
  InstallInputDrivers(0xff);
  _disable();
  SendKeyboardSetup();
  _enable();
}

// asm: RestoreBiosVectors f837..f85a
// asm: RestoreBiosTimerRate f85f..f861 -> SetTimerDivisor
void IrqServicesShutdown(void) {
  uint16_t master_mask;

  if (!g_installed) {
    return;
  }
  // The mouse goes first, while the interrupts still work.
  RemoveInputDrivers(0xff);
  _disable();
  // Hold back the timer and the keyboard interrupt. PlatformRestore lets them
  // through again, with the masks from the start.
  master_mask = PlatformHwReadPicMask(MASTER_PIC_MASK_PORT);
  PlatformHwWritePicMask(MASTER_PIC_MASK_PORT, master_mask | 3);
  ProgramPit(0);
  mw_dos_setvect(0x09, g_old_keyboard_handler);
  mw_dos_setvect(0x08, g_old_timer_handler);
  DivideUnwindShutdown();
  g_installed = 0;
  _enable();
}

uint8_t IrqServicesAreInstalled(void) {
  return g_installed;
}

void IrqServicesSnapshotTimer(TimerState *snapshot) {
  _disable();
  snapshot->interrupt_count = g_timer_state.interrupt_count;
  snapshot->GameTickLow = g_timer_state.GameTickLow;
  snapshot->GameTickHi = g_timer_state.GameTickHi;
  snapshot->game_tick_periods_elapsed_pending =
      g_timer_state.game_tick_periods_elapsed_pending;
  snapshot->Tick5Counter = g_timer_state.Tick5Counter;
  _enable();
}

uint16_t IrqServicesGameTickLow(void) {
  return g_timer_state.GameTickLow;
}

void IrqServicesResetGameTick(void) {
  _disable();
  g_timer_state.GameTickLow = 0;
  _enable();
}

void IrqServicesSetGameTickStep(uint16_t step) {
  g_timer_state.GameTickStep = step;
}

void IrqServicesInhibitVoiceTick(void) {
  ++g_timer_state.VoiceTickInhibit;
}

void IrqServicesReleaseVoiceTick(void) {
  --g_timer_state.VoiceTickInhibit;
}

uint16_t IrqServicesTakeGameTickPeriodsElapsed(void) {
  uint16_t elapsed;

  _disable();
  elapsed = g_timer_state.game_tick_periods_elapsed_pending;
  g_timer_state.game_tick_periods_elapsed_pending = 0;
  _enable();
  return elapsed;
}

uint8_t IrqServicesReadKeyboardInput(void) {
  uint8_t value;

  _disable();
  value = ReadKeyboardInput(&g_input_state);
  _enable();
  return value;
}
