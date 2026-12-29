// irq_smoke.c: The interrupt handlers on a machine (i_irq.c, i_mouse.asm): the
// clock, the PS/2 mouse, the joystick, the calls to the sound driver, and that
// everything is put back at the end.
//
// `wmake smoke` runs it in the emulator. Expected values come from the
// original's instructions, except for the joystick's.

#include <i86.h>
#include <stdio.h>

#include "m_sfx.h"
#include "i_input.h"
#include "i_local.h"
#include "i_dos.h"
#include "i_irq.h"

// The way the BIOS calls a mouse handler: status, dx, dy and 0 on the stack.
typedef void(__cdecl __far *Ps2MouseCall)(uint16_t zero, uint16_t dy,
                                          uint16_t dx, uint16_t status);

// The mouse moves the pointer by the right amount in the right direction. The
// signs of dx and dy are in the status, bits 4 and 5. Left goes to bit 1 of the
// button state and right to bit 0, the other bits stay, and without a change
// nothing does. Instruction-derived: HandlePs2MouseEvent (io_drivers.inc
// 2974..29b3).
static int CheckPs2MouseEvent(void) {
  Ps2MouseCall call = (Ps2MouseCall)Ps2MouseEntry;
  InputState *input = &g_input_state;

  input->MouseX = 0;
  input->MouseY = 0;
  input->MouseButtonState = 0x04;
  call(0, 0x05, 0xfe, 0x11);
  if (input->MouseX != -2 || input->MouseY != 5 ||
      input->MouseButtonState != 0x06) {
    return 0;
  }
  call(0, 0x80, 0x03, 0x22);
  if (input->MouseX != 1 || input->MouseY != -123 ||
      input->MouseButtonState != 0x05) {
    return 0;
  }
  input->MouseButtonState = 0;
  call(0, 0, 0, 0x02);
  if (input->MouseButtonState != 0) {
    return 0;
  }
  // The sign comes from the status and not from the byte itself: 0xfe is 254
  // here.
  call(0, 0x90, 0xfe, 0x02);
  return input->MouseX == 255 && input->MouseY == 21;
}

// A sound driver that only counts its calls. The game calls it at every timer
// interrupt for the tones of the cockpit's warnings, and at every tick with an
// odd number for the voices. The voices are held back until the driver is
// ready.
//
// Hardware-boundary conformance check. Oracle: intvect.inc f80e..f8d7, main.inc
// 0034..004e, and the table of vectors 0x08, 0x09, 0x24 and 0x00 (HijackIVT,
// data_cseg.inc fb18). Interrupt 0x24 stays with the C library's handler here.
static volatile uint16_t g_cue_tone_calls;
static volatile uint16_t g_voice_tick_calls;
static volatile uint16_t g_other_driver_calls;

static SfxDriverEntry RecordSfxCall;

static uint32_t __far RecordSfxCall(uint16_t command, uint16_t word) {
  switch (command & kSfxFunctionMask) {
    case kSfxServiceCueTones:
      ++g_cue_tone_calls;
      break;
    case kSfxTickVoices:
      ++g_voice_tick_calls;
      break;
    default:
      ++g_other_driver_calls;
      break;
  }
  return ((uint32_t)word << 16) | command;
}

// How many odd ticks there are after `from`, up to and including `to`.
static uint16_t OddTicksBetween(uint16_t from, uint16_t to) {
  return (uint16_t)((to + 1) / 2 - (from + 1) / 2);
}

// Waits for `count` more interrupts. Returns 0 if the timer stands still.
static uint8_t WaitInterrupts(uint16_t count) {
  TimerState timer;
  unsigned long watchdog = 0;
  uint16_t start;

  IrqServicesSnapshotTimer(&timer);
  start = timer.interrupt_count;
  do {
    IrqServicesSnapshotTimer(&timer);
    ++watchdog;
  } while ((uint16_t)(timer.interrupt_count - start) < count &&
           watchdog != 0xffffffffUL);
  return (uint16_t)(timer.interrupt_count - start) >= count;
}

int main(void) {
  MwInterruptHandler old_timer;
  MwInterruptHandler old_keyboard;
  MwInterruptHandler old_divide;
  TimerState timer;
  unsigned long watchdog;
  uint16_t expected_ticks;

  if (PlatformInitialize() != kPlatformOk) {
    return 1;
  }
  g_sfx_driver_far_ptr = RecordSfxCall;
  old_timer = mw_dos_getvect(0x08);
  old_keyboard = mw_dos_getvect(0x09);
  old_divide = mw_dos_getvect(0x00);
  IrqServicesInitialize();
  if (!IrqServicesAreInstalled()) {
    PlatformRestore();
    return 2;
  }
  if (mw_dos_getvect(0x00) == old_divide) {
    IrqServicesShutdown();
    PlatformRestore();
    return 8;
  }
  // Installing twice must change nothing. If it saved its own handlers as the
  // old ones, the check at the end would fail.
  IrqServicesInitialize();
  if (!CheckPs2MouseEvent()) {
    IrqServicesShutdown();
    PlatformRestore();
    return 9;
  }
  // Emulator characterization, not a fidelity oracle: DOSBox-X has no joystick
  // here, so every axis times out and is switched off, and the buttons with it.
  // An axis that was not timed reads as its limit.
  ReadGameportInput();
  if (g_joystick.AxisMask != 0 || g_input_state.JoystickButtonState != 0 ||
      g_joystick.Axes[0] != 0x1800) {
    IrqServicesShutdown();
    PlatformRestore();
    return 11;
  }

  watchdog = 0;
  do {
    IrqServicesSnapshotTimer(&timer);
    ++watchdog;
  } while (timer.interrupt_count < 50 && watchdog != 0xffffffffUL);
  if (timer.interrupt_count < 50) {
    IrqServicesShutdown();
    PlatformRestore();
    return 4;
  }
  expected_ticks = 1 + (timer.interrupt_count - 1) / 5;
  if (timer.GameTickLow != expected_ticks || timer.GameTickHi != 0 ||
      timer.Tick5Counter != (uint8_t)(5 - ((timer.interrupt_count - 1) % 5))) {
    IrqServicesShutdown();
    PlatformRestore();
    return 5;
  }
  {
    uint16_t cue_tones;
    uint16_t voice_ticks;
    uint16_t start_tick;
    uint16_t end_tick;

    // Voices still held back. The counters are read with the interrupts off,
    // and taking the snapshot turns them on again.
    _disable();
    cue_tones = g_cue_tone_calls;
    voice_ticks = g_voice_tick_calls;
    IrqServicesSnapshotTimer(&timer);
    if (cue_tones != timer.interrupt_count || voice_ticks != 0 ||
        g_other_driver_calls != 0) {
      IrqServicesShutdown();
      PlatformRestore();
      return 9;
    }
    // Voices released: one call at each odd tick (main.inc 00a1).
    _disable();
    IrqServicesReleaseVoiceTick();
    start_tick = IrqServicesGameTickLow();
    voice_ticks = g_voice_tick_calls;
    _enable();
    if (!WaitInterrupts(50)) {
      IrqServicesShutdown();
      PlatformRestore();
      return 4;
    }
    _disable();
    end_tick = IrqServicesGameTickLow();
    voice_ticks = g_voice_tick_calls - voice_ticks;
    _enable();
    if (voice_ticks == 0 ||
        voice_ticks != OddTicksBetween(start_tick, end_tick) ||
        g_other_driver_calls != 0) {
      IrqServicesShutdown();
      PlatformRestore();
      return 10;
    }
  }

  IrqServicesShutdown();
  IrqServicesShutdown();
  if (IrqServicesAreInstalled() || mw_dos_getvect(0x08) != old_timer ||
      mw_dos_getvect(0x09) != old_keyboard ||
      mw_dos_getvect(0x00) != old_divide) {
    PlatformRestore();
    return 6;
  }
  PlatformRestore();
  if (!PlatformEnvironmentIsRestored()) {
    return 7;
  }

  printf("irq %u ticks %u divider 5 divisor %04x\n", timer.interrupt_count,
         timer.GameTickLow, RETAL_PIT_DIVISOR);
  puts("retal-c IRQ smoke passed");
  return 0;
}
