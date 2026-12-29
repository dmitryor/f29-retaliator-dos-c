# Timer and keyboard interrupts

The game replaces four interrupt handlers while it runs: the timer (`08h`), the keyboard (`09h`),
the divide fault (`00h`) and DOS's critical error (`24h`). This document describes the first two.
The timer gives the game its clock, runs the sound driver and polls the joystick buttons. The
keyboard handler records which keys are down and translates each new one. The original is
`intvect.inc` and `io_drivers.inc`.

The others have documents of their own: [`divide-unwind.md`](divide-unwind.md) and, for the critical
error, [`pilot-log.md`](pilot-log.md). The rest of the input is in
[`mouse-input.md`](mouse-input.md) and [`joystick-input.md`](joystick-input.md).

## Constraints

- **The old vectors must be restored on every exit path.** If the program ends without it, the
  machine hangs at the next tick.
- **The timer runs at 500 interrupts a second** (divisor `0952h`), and every fifth is a game tick,
  100 a second. The first interrupt already counts one, since the counter starts at 1.
- **The DOS clock does not advance during the game.** The timer is not passed on to the BIOS.
- **An interrupt handler runs on whatever stack it finds.**
- **The keys that are down are bits in the 16 bytes of `KbKeysDown`,** one for each scancode. Ctrl,
  Shift and the throttle keys have no flags of their own: the code that asks for them reads their
  bits.

## Assembly sources

| Part | Original |
|---|---|
| installing and restoring the vectors | `HijackIVT`, `RestoreBiosVectors`, `f80e..f859` |
| the timer's rate | `SetTimerDivisor`, `f861..f87d` |
| the timer interrupt | `Int08hTimerHandler`, `f87e..f8d7` |
| the keyboard interrupt, and the bits of the keys | `KbIsr`, `2b58..2bd9` |
| translating a key: Shift, Ctrl, the keypad | `ReadKeyboardInput`, `2a5c..2ae2`, with the tables at `2d8d..2e49` |
| commands to the keyboard | `SendKeyboardCommands`, `2a0f..2a5b` |

## In this port

`src/i_irq.c` owns the hardware access, and `src/i_input.c` has the parts that a test can run
without the hardware. Watcom's check for stack overflow is off for the timer's and the mouse's
handlers in `i_irq.c`, because of the stack that they find. `KeyboardHandleScanCode` still has it in
the debug and test builds.

### Installation and removal

`IrqServicesInitialize` does nothing when it has already run. With interrupts off it saves the timer
and keyboard vectors, puts in its own and the divide handler, sets the timer and lets its interrupts
through. Then it installs the mouse, with interrupts on, because the BIOS needs them for that, and
sends the keyboard its repeat rate and its lights. A keyboard that does not answer is skipped after
three attempts.

`IrqServicesShutdown` works in the reverse order: the mouse, then the timer's normal rate (a divisor
of 0, which means 65536), then interrupt `09h`, `08h` and `00h`. It does not put back the interrupt
controller's masks. `PlatformRestore` owns those, together with the video mode. It may be called
more than once.

DOS's critical error interrupt, `24h`, is not part of this. `main` installs the handler that is in
`i_pilot.c` ([`pilot-log.md`](pilot-log.md)).

### Differences from the original

**The timer interrupt also counts itself** (`f888`). `TimerState.interrupt_count` exists because of
the g strain. The original adds to the strain in the interrupt, on odd ticks (`f8b3`). When a pause
stops the clock at an odd tick, the strain therefore continues to change. The port works out the
strain in the frame loop instead. So that a pause has the same effect, `WaitPausedInput` in
`src/a_fly.c` uses the count to make up the missed steps when the pause ends: one for every five
interrupts, at most 200, after which the strain has reached its limit from anywhere. The profile
build and `tests/irq_smoke.c` read the count too. It costs one increment an interrupt.

**The Amstrad PC1512's mouse is not detected** (`2b92..2bb3`). That machine sends its two mouse
buttons as scan codes `7dh` and `7eh`. The original first tests whether the mouse is there. The port
does not, and takes the two codes as buttons on any machine.

### Tests

- `tests/input_test.c` sends scan codes through the real code: keys going down and up, both Shift
  keys, Ctrl, Caps Lock (which changes no letter), the keypad, unknown codes; and it checks the
  division by five and the clock's wrap.
- `tests/irq_smoke.c` uses the real interrupts in DOSBox-X. It waits for 50 timer interrupts, checks
  that they make 10 ticks, and that everything is restored afterwards, also after a second shutdown.
  `wmake irq-smoke` runs only this.

A real key press is checked by hand (D009 in [`design.md`](../port/design.md)). Run
`wmake title-run` or `wmake run`, hold and release both Shift keys and Ctrl, press Caps Lock,
letters, arrows and the keypad, and leave the game. DOS must then take input normally. No such
session has been compared with the original's.
