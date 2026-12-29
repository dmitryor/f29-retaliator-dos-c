// i_local.h: What the i_ files share among themselves and the rest of the
// game should not use: what the interrupt handlers do with keys, ticks and
// joystick times, the entry for the PS/2 mouse, and the interrupt masks.
#ifndef RETAL_I_LOCAL_H
#define RETAL_I_LOCAL_H

#include <stdint.h>

#include "i_input.h"

// The ports of the two interrupt controllers. A bit set in a mask turns that
// line off.
#define MASTER_PIC_COMMAND_PORT 0x20  // takes PIC_END_OF_INTERRUPT
#define MASTER_PIC_MASK_PORT 0x21     // lines 0..7
#define SLAVE_PIC_MASK_PORT 0xa1      // lines 8..15

// What every interrupt handler sends when it is done. Until then no other
// interrupt of its kind comes through.
#define PIC_END_OF_INTERRUPT 0x20

// Records a key: a press, or a release if bit 7 of the scancode is set.
void KeyboardHandleScanCode(InputState *state, uint16_t scan_code);

// Resets the input state: no key held or pressed, the mouse at 0, the
// joystick not read yet.
void InputStateInitialize(InputState *state);

// Takes the key pressed last and returns its code (i_input.h) with Shift and
// Ctrl applied. Returns KEYBOARD_NO_KEY if there is none, or if the key has no
// code.
uint8_t ReadKeyboardInput(InputState *state);

// Moves the game clock on by one tick (or by none while the game is paused)
// and notes which bits of it changed. Always returns 1. TimerStateAdvance
// calls it at every fifth interrupt.
static __inline uint8_t TimerStateStep(TimerState *state) {
  uint16_t old_tick;
  uint16_t new_tick;

  state->Tick5Counter = 5;
  old_tick = state->GameTickLow;
  new_tick = old_tick + state->GameTickStep;
  state->GameTickLow = new_tick;
  if (new_tick < old_tick) {
    ++state->GameTickHi;
  }
  state->game_tick_periods_elapsed_pending |= old_tick ^ new_tick;
  return 1;
}

// Counts a timer interrupt, and at every fifth one moves the game clock on.
// Returns 1 at that fifth one and 0 at the others.
//
// Both functions are inline so that the interrupt handler makes no call. The
// call had cost about 9 cycles an interrupt, 4.3k DOSBox cycles per emulated
// second. (Int08hTimerHandler, f87e.)
static __inline uint8_t TimerStateAdvance(TimerState *state) {
  ++state->interrupt_count;
  if (--state->Tick5Counter != 0) {
    return 0;
  }
  return TimerStateStep(state);
}

// Resets the timer state: the clock at 0 and running, with its first tick at
// the next interrupt, and the music held.
void TimerStateInitialize(TimerState *state);

// Turns the times of the four axes into stick positions (g_joystick.Axes).
// A time is what was left of kJoystickRange when the axis answered, in timer
// counts, or 0 if it did not.
void StoreJoystickAxes(const uint16_t times[4]);

// Adds the movement in one packet of the PS/2 mouse to MouseX and MouseY
// and takes the buttons from it. Called only by Ps2MouseEntry. It runs in an
// interrupt, on whatever stack is in use then, so it must not take the address
// of a local variable.
void HandlePs2MouseEvent(uint8_t status, uint8_t dx, uint8_t dy);

// What the BIOS calls when the PS/2 mouse has sent a packet (i_mouse.asm).
extern void __far Ps2MouseEntry(void);

// Read and write the mask of an interrupt controller: a bit set turns that
// interrupt line off. The ports are 0x21 for lines 0..7 and 0xa1 for 8..15.
uint8_t PlatformHwReadPicMask(uint16_t port);
void PlatformHwWritePicMask(uint16_t port, uint16_t mask);

#endif  // RETAL_I_LOCAL_H
