// input_test.c: The keyboard, the joystick and the game's clock (i_input.c),
// without real interrupts.
//
// Expected values come from the original's instructions, in io_drivers.inc
// unless said otherwise. irq_smoke.c checks the same with the real interrupts.

#include "i_input.h"

#include <stdio.h>

#include "i_local.h"

static unsigned failures;

#define CHECK(condition)                                             \
  do {                                                               \
    if (!(condition)) {                                              \
      printf("input test failure at line %u\n", (unsigned)__LINE__); \
      ++failures;                                                    \
    }                                                                \
  } while (0)

// Every fifth timer interrupt is a tick of the game, 100 a second, and the
// first interrupt is one too. When the low word of the count overflows, the
// high word goes up. Conformance oracle: Int08hTimerHandler (intvect.inc
// f87e..f8d7).
static void CheckTimerDividerAndWrap(void) {
  TimerState state;
  uint8_t index;

  TimerStateInitialize(&state);
  TimerStateAdvance(&state);
  CHECK(state.interrupt_count == 1);
  CHECK(state.GameTickLow == 1);
  CHECK(state.Tick5Counter == 5);

  for (index = 0; index < 5; ++index) {
    TimerStateAdvance(&state);
  }
  CHECK(state.interrupt_count == 6);
  CHECK(state.GameTickLow == 2);
  CHECK(state.Tick5Counter == 5);

  state.GameTickLow = 0xffff;
  state.GameTickHi = 0x1234;
  state.Tick5Counter = 1;
  TimerStateAdvance(&state);
  CHECK(state.GameTickLow == 0);
  CHECK(state.GameTickHi == 0x1235);

  // While the game is paused the count stands still, also at zero (f899..f8a0).
  state.GameTickStep = 0;
  for (index = 0; index < 10; ++index) {
    TimerStateAdvance(&state);
  }
  CHECK(state.GameTickLow == 0);
  CHECK(state.GameTickHi == 0x1235);
}

// A key goes down, is read once as a character, and comes up again. Then Shift,
// the function keys, Ctrl and the keypad. Conformance oracle: KbIsr
// (2b58..2bd9), ReadKeyboardInput (2a5c..2ad6) and the tables at 2d8d..2e3e.
static void CheckKeyboardTransitions(void) {
  InputState state;

  InputStateInitialize(&state);
  KeyboardHandleScanCode(&state, 0x1e);
  CHECK((state.KbKeysDown[3] & 0x02) != 0);
  CHECK(ReadKeyboardInput(&state) == 'a');
  CHECK(ReadKeyboardInput(&state) == KEYBOARD_NO_KEY);
  KeyboardHandleScanCode(&state, 0x9e);
  CHECK((state.KbKeysDown[3] & 0x02) == 0);

  KeyboardHandleScanCode(&state, 0x2a);
  KeyboardHandleScanCode(&state, 0x1e);
  CHECK(ReadKeyboardInput(&state) == 'A');
  KeyboardHandleScanCode(&state, 0x9e);
  KeyboardHandleScanCode(&state, 0xaa);

  KeyboardHandleScanCode(&state, 0x2a);
  KeyboardHandleScanCode(&state, 0x3b);
  CHECK(ReadKeyboardInput(&state) == 0x90);
  KeyboardHandleScanCode(&state, 0xbb);
  KeyboardHandleScanCode(&state, 0x44);
  CHECK(ReadKeyboardInput(&state) == 0x99);
  KeyboardHandleScanCode(&state, 0xc4);
  KeyboardHandleScanCode(&state, 0xaa);

  KeyboardHandleScanCode(&state, 0x1d);
  KeyboardHandleScanCode(&state, 0x2e);
  CHECK(ReadKeyboardInput(&state) == 3);
  KeyboardHandleScanCode(&state, 0xae);
  KeyboardHandleScanCode(&state, 0x9d);

  // The keypad gives its own codes, and other ones with Ctrl
  // (KbCtrlKeypadCodes).
  KeyboardHandleScanCode(&state, 0x48);
  CHECK(ReadKeyboardInput(&state) == 0x05);
  KeyboardHandleScanCode(&state, 0xc8);
  KeyboardHandleScanCode(&state, 0x50);
  CHECK(ReadKeyboardInput(&state) == 0x18);
  KeyboardHandleScanCode(&state, 0xd0);
  KeyboardHandleScanCode(&state, 0x1d);
  KeyboardHandleScanCode(&state, 0x48);
  CHECK(ReadKeyboardInput(&state) == 0x14);
  KeyboardHandleScanCode(&state, 0xc8);
  KeyboardHandleScanCode(&state, 0x9d);
}

// Caps Lock gives its own code and changes no letter. Conformance oracle:
// ReadKeyboardInput (2a7d), with the operand that Main clears
// (Smc_CapsLockKeyCode).
static void CheckCapsLock(void) {
  InputState state;

  InputStateInitialize(&state);
  KeyboardHandleScanCode(&state, 0x3a);
  CHECK(ReadKeyboardInput(&state) == 0x8d);
  KeyboardHandleScanCode(&state, 0xba);
  KeyboardHandleScanCode(&state, 0x1e);
  CHECK(ReadKeyboardInput(&state) == 'a');
}

// Ctrl alone gives the code of Ctrl-F12, and Shift makes no difference to Ctrl
// and an F key. Conformance oracle: KbTranslateCtrlSpecialKey (2ab2..2ac6).
static void CheckCtrlFunctionKeys(void) {
  InputState state;

  InputStateInitialize(&state);
  KeyboardHandleScanCode(&state, 0x1d);
  CHECK(ReadKeyboardInput(&state) == 0xab);
  KeyboardHandleScanCode(&state, 0x3b);
  CHECK(ReadKeyboardInput(&state) == 0xa0);
  KeyboardHandleScanCode(&state, 0x2a);
  KeyboardHandleScanCode(&state, 0x3b);
  CHECK(ReadKeyboardInput(&state) == 0xa0);
  KeyboardHandleScanCode(&state, 0x58);
  CHECK(ReadKeyboardInput(&state) == 0xab);
}

// A joystick axis is a time: the longer it takes, the further the stick is
// over. The centre is taken off, and the result is limited to plus the centre.
// An axis that was not timed gives that limit.
//
// SetMissingJoystickCentres takes the centre from the reading, once, for the
// axes asked for. ResetJoystickCentres puts the default back.
//
// Instruction-derived: StoreJoystickAxes (2ccb..2cfe) and
// SetMissingJoystickCentres (2bda..2c0e).
static void CheckJoystickAxes(void) {
  static const uint16_t kTimes[4] = {0x3000 - 0x1000, 0, 0x3000 - 0x2f00,
                                     0x3000 - 0x0008};

  StoreJoystickAxes(kTimes);
  CHECK(g_joystick.Axes[0] == -0x0800);
  CHECK(g_joystick.Axes[1] == 0x1800);
  CHECK(g_joystick.Axes[2] == 0x1700);
  CHECK(g_joystick.Axes[3] == 0x0008 - 0x1800);
  SetMissingJoystickCentres(0x0d);
  CHECK(g_joystick.Centres[0] == 0x1000 && g_joystick.Axes[0] == 0);
  CHECK(g_joystick.Centres[1] == 0x1800 && g_joystick.Axes[1] == 0x1800);
  CHECK(g_joystick.Centres[2] == 0x2f00 && g_joystick.Axes[2] == 0);
  // A reading of eight is below the least centre, 0x10, so the default stays.
  CHECK(g_joystick.Centres[3] == 0x1800);
  StoreJoystickAxes(kTimes);
  SetMissingJoystickCentres(0x0f);
  CHECK(g_joystick.Centres[0] == 0x1000 && g_joystick.Axes[0] == 0);
  CHECK(g_joystick.Centres[1] == 0x3000);
  ResetJoystickCentres();
  CHECK(g_joystick.Centres[0] == 0x1800 && g_joystick.Centres[2] == 0x1800);
}

int main(void) {
  CheckTimerDividerAndWrap();
  CheckKeyboardTransitions();
  CheckCapsLock();
  CheckCtrlFunctionKeys();
  CheckJoystickAxes();

  if (failures != 0) {
    printf("retal-c input tests: %u failure(s)\n", failures);
    return 1;
  }
  puts("retal-c input tests passed");
  return 0;
}
