// i_irq.h: The hardware behind input and timing. It takes over the timer and
// the keyboard interrupt, and the one that the processor raises when a
// divide overflows, installs the PS/2 mouse, and reads the joystick.
#ifndef RETAL_I_IRQ_H
#define RETAL_I_IRQ_H

#include <stdint.h>

#include "i_input.h"

// The address of an interrupt handler, as an interrupt vector holds it.
typedef void(__interrupt __far *MwInterruptHandler)(void);

// Returns the handler installed for `vector` (INT 21h function 35h).
__declspec(__watcall) extern MwInterruptHandler mw_dos_getvect(unsigned vector);

// Installs `handler` for `vector` (INT 21h function 25h).
__declspec(__watcall) extern void mw_dos_setvect(unsigned vector,
                                                 MwInterruptHandler handler);

// How often the timer interrupt comes: 1193182 Hz / 2386 is 500 times a
// second. Do not change this alone. It also sets the speed of the game
// clock, which counts every fifth interrupt, and how long a sound effect
// lasts, because the sound driver moves its effects on at each interrupt.
#define RETAL_PIT_DIVISOR 2386

// Takes over the interrupts, starts the game clock, installs the PS/2 mouse
// if there is one and sets up the keyboard. A second call does nothing.
void IrqServicesInitialize(void);

// Removes the mouse and gives the interrupts and the timer rate back to the
// BIOS. This has to run before the program ends. Does nothing if nothing is
// installed. The timer and the keyboard stay off until PlatformRestore.
void IrqServicesShutdown(void);

// Returns 1 between IrqServicesInitialize and IrqServicesShutdown.
uint8_t IrqServicesAreInstalled(void);

// Copies the timer's counters, all from the same moment. GameTickStep and
// VoiceTickInhibit are not counters, and those of `snapshot` stay as they
// were.
void IrqServicesSnapshotTimer(TimerState *snapshot);

// The low word of the game clock, in ticks of 10 ms.
uint16_t IrqServicesGameTickLow(void);

// Returns which bits of the game clock have changed since the last call, and
// starts afresh (game_tick_periods_elapsed_pending, i_input.h).
uint16_t IrqServicesTakeGameTickPeriodsElapsed(void);

// Sets the low word of the game clock to 0. The high word stays.
void IrqServicesResetGameTick(void);

// Stops the game clock (0) or lets it run (1).
void IrqServicesSetGameTickStep(uint16_t step);

// Hold the music, and let it go again. These count, so every Inhibit needs
// its Release. The first Release belongs to the hold that is there from the
// start, until the sound driver is loaded.
void IrqServicesInhibitVoiceTick(void);
void IrqServicesReleaseVoiceTick(void);

// Returns the code of the key pressed since the last call (i_input.h), or
// KEYBOARD_NO_KEY.
uint8_t IrqServicesReadKeyboardInput(void);

// Reads the joystick into g_joystick.Axes and JoystickButtonState. This can
// take 5 ms. An axis that does not answer by then is taken out of
// g_joystick.AxisMask, with the button of the same number, until
// EnableJoystickPolling.
void ReadGameportInput(void);

// Install and remove the handler for a divide that overflows. If that
// happens while a mesh is drawn, the rest of the mesh is left out and the
// game goes on (i_divide.asm, doc/game/divide-unwind.md).
void DivideUnwindInstall(void);
void DivideUnwindShutdown(void);

// port-only: counts DivideOverflowHandler entries so a test can prove vector
//   00h ran rather than inferring it from a mesh that simply returned. The
//   original has no counter.
uint16_t DivideUnwindCount(void);
void DivideUnwindResetCount(void);

#endif  // RETAL_I_IRQ_H
