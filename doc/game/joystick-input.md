# Joystick input

The game reads an analog joystick on the PC's game port (`201h`). Two sticks can be connected, which
makes four axes and four buttons, but only the first stick steers. A stick is measured by time: the
port is started, and the time for which each axis stays high gives the position of the stick.

The original is `io_drivers.inc`, with the use of it in `flight.inc` (`ReadFlightControls`) and
`commands.inc` (the buttons and the J and K keys).

## Constraints

- **A stick that does not answer is turned off by its first reading,** and so is each missing axis.
  `EnableJoystickPolling` tries again.
- **The centre is wherever the stick is when the first flight starts.** It is taken again only after
  the J key has reset it.
- **The measurement uses the game's own timer,** with interrupts off. A new timer rate changes the
  readings.

## State

| Original | Port | At the start |
|---|---|---|
| `Smc_JoystickAxisMask` (2d15): the axes still polled, roll and pitch (A) in bits 0 and 1, joystick B's two in bits 2 and 3 | `g_joystick.AxisMask` | 0Fh |
| `JoystickAxes` (2c0f): each axis's time less its centre | `g_joystick.Axes` | 0 |
| the four centres, `StoreJoystickAxes`' immediates | `g_joystick.Centres` | 1800h |
| `JoystickButtonState` (2e60): buttons A1, A2, B1, B2 in bits 0..3; bit 7 while unread | `g_input_state.JoystickButtonState` | 80h |

## Driver

- **`ReadGameportInput` (2c37)** fires the port with interrupts off and times each polled axis on
  PIT counter 0, the game timer, until its bit drops. Counter 0 counts down, so a high byte above
  the last one is a reload, made up with the divisor (952h). An axis still high after 3000h counts,
  about 5 ms, leaves the mask, and its button with it, until `EnableJoystickPolling`. Without a
  stick every axis times out on the first read, so the joystick turns itself off.
- **`StoreJoystickAxes` (2ccb)** turns the times into readings: time less centre, capped at +centre.
  An axis that was not measured reads the cap.
- **`SetMissingJoystickCentres` (2bda)** gives an axis whose centre is still the default the time
  just measured as its centre (if at least 10h), and it reads 0 from then on. Flying calls it at the
  start (fly.inc eccc) and after every frame's read (efd5..efdc), so the first frame after the
  centres are reset calibrates: the stick has to be centred then.
- **`UpdateJoystickButtons` (2cff)** reads the buttons from the timer interrupt every odd game tick
  (50 Hz), through `PollAmstradMouseOrButtons` (2d1a), unless bit 7 says the port has not been read
  since polling was enabled. `ReadGameportInput` also stores them.

## Enabling and disabling

- `EnableJoystickPolling` (2c2c) sets the mask to 0Fh and the buttons to unread. The debrief ends in
  it (`SelectDebriefMusic` f7cd), and so does the head-to-head return (fly.inc f341).
- `DisableJoystickIfNoCarry` (2c27) turns it off when a confirmation did not come from a joystick
  button: the mission start (`ShowBaseAndStartMission` e6e4), Zulu Alert (e7fa, where the two-minute
  timeout counts as not a button) and the head-to-head ready (c776).
- The J key (`KeyRecalibrateJoystick` a0b5) resets the centres and polls every axis again. It sits
  after `KeyEject`, so it still works once ejected.
- The K key jumps straight to `SetJoystickState` (2c2f) with AX = 004Bh, the folded key code: no
  axes, and a button state the next read clears.

## Use in flight

`ReadFlightControls` reads the mouse first. With no mouse movement and roll or pitch still in the
mask, the stick (55a8..561a): each axis is averaged with its last reading, times 7/64 of the frame
step, over its centre, and a rate under 1/64 of the step is 0. Roll is negated. Either rate non-zero
skips the keys. A quotient past 16 bits is a divide overflow, which the vector 00h handler unwinds
to `@@KeyControl` ([`divide-unwind.md`](divide-unwind.md)).

The buttons reach flight as input bits 4..7 (`HandleFlightInput` 9d71), each sending the key
`InputBitKeyCodes` binds to it, as the mouse buttons do in bits 0..2. In the menus and at pause
`WaitKbOrJoystickPressed*` returns AH = 0 and the buttons in AL, ahead of a key or the mouse.

## Defect: axis mask after an early low bit

If an axis bit already reads low right after the port is fired (2c5f), the read ends with AH still
the high byte of the PIT count read at the firing, not the mask of axes left. 2cb7 XORs it into the
mask anyway, so which axes stay polled depends on where counter 0 happened to be, 0..9 for the
divisor 952h.

## In this port

The reading is in `src/i_irq.c` and the centres are in `src/i_input.c`. Everything above is ported,
the defect included, except the Amstrad mouse's half of the timer poll (`2d21..2d33`, D014). For the
overflow of a stick's quotient the port uses a range test instead of the divide fault.

### Behaviour under DOSBox-X

A probe running the port's `ReadGameportInput` under the pinned DOSBox-X:

| `joysticktype` | mask after the first read | centres |
|---|---|---|
| `auto` without a host stick, or `none` | 00h: every axis timed out | untouched |
| `2axis` | 03h: joystick B timed out | 1618 counts at `cycles=fixed 8000`; readings within ±20 after |
| `4axis` | 0Fh | all four |

`tools/dosbox.py` pins `none` for the unattended runs, so no smoke test depends on a stick plugged
into the host. The interactive runs (`wmake run`, `wmake flight-run`) keep `auto`, so a host
joystick steers.

### Tests

- `tests/input_test.c`: `StoreJoystickAxes` and `SetMissingJoystickCentres`, instruction-derived.
- `tests/player_test.c`: the stick rates, the dead zone, the overflow fallback, and the mouse and
  joystick B's axes taking precedence or not.
- `tests/irq_smoke.c`: the timing loop on the emulator's absent stick, through several counter 0
  reloads. It records what the emulator does, not what the original does.

Not verified: a stick that is moved, because no test has a joystick.
