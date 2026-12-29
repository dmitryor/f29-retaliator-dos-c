# Flight model

This document describes the flight model of the player's aircraft: the computation of position,
attitude, speed, load factor and fuel from the controls, once a frame. The original is `flight.inc`,
with parts of `fly.inc` and `commands.inc`.

## Constraints

- **Widths and the order of the steps are part of the behaviour.** Position is 16.16, altitude and
  airspeed have a fraction word, turns are raw 16-bit angles with a separate index into the
  `0x800`-step circle, and the G-load is a signed byte in tenths of g. Each step works on what the
  one before it left.
- **The state is coupled.** Pitch drives the G-load and the lift, roll turns the heading, and
  attitude and airspeed move all three axes. A change to one of them moves the rest.
- **Damage and the ground come from elsewhere.** The combat code sets the damage flags that this
  code reads, and landing is judged in `CheckGroundContact` ([`collision.md`](collision.md)). The
  collision sweep needs `old_pos`, which this code records one axis at a time as it moves.
- **Ejected, the model still runs** while the aircraft is alive, but the test for the edge of the
  world does not (`5214..5219`).

## Assembly sources

| Behaviour | Original |
|---|---|
| the start: attitude, position, fuel, controls, the constants of the aircraft | `flight.inc` `InitPlayerFlightState`, `4e86..4ea8`; `fly.inc` `edc4..eddc`, `ee67..ee7b`, `eea9..efb7` |
| pitch, heading, position, roll, airspeed, lift, stall, warnings, supercruise | `flight.inc` `FlightModelUpdate`, `4eb6..5211`, and its helpers `5260..5570` |
| keyboard, mouse and joystick, smoothed | `flight.inc` `ReadFlightControls`, `5571..571e` |
| g strain | `intvect.inc` `f8ab..f8b6`; `flight.inc` `IntegrateGStrain`, `571e..575c` |
| the keys for thrust, autopilot, brakes, flaps, gear, wings and supercruise | `commands.inc` `9e4a..9f34`, `9f6e..9f82` |
| when the autopilot works the brakes | `intvect.inc` `f894..f8a7`; `fly.inc` `f036..f03c`; `flight.inc` `4f14..4f3a` |
| the edge of the war zone | `flight.inc` `5214..525f` |

The joystick has a document of its own, [`joystick-input.md`](joystick-input.md), and so has the
mouse, [`mouse-input.md`](mouse-input.md).

## Initial state

On a runway the aircraft stands with brakes and gear out, flaps in and no thrust. Zulu Alert starts
in the air: 3000 units (12000 feet) up over the map's centre, 22.5 degrees nose down, at full thrust
and 400 mph, with brakes and gear in.

Fuel is four loads of 2090, and one more for each fuel pod in a campaign mission. Zulu Alert and
head to head (mission ids `62h` and up) ignore the pods and start with 8360 (`20a8h`).

The two aircraft differ in three numbers, set at the start: the drag, the braking (153 or 159) and
how often the autopilot works the brakes.

## Controls

Flaps, gear, brakes and autopilot each keep three bits: out, too fast, and jammed. "Too fast" is
worked out afresh before each step. "Jammed" stays for the rest of the flight, and the key then does
nothing.

- **Flaps** add 15 to the drag and lower the stall speed by `23 * 32`. A jam takes away both, since
  the original tests for "out and not jammed".
- **Gear** adds no drag. It only has a warning speed (`790h`) and a speed that tears it off
  (`a28h`).
- **Thrust** runs from 0 to `1f4h`, in steps of 5 or 20 by key. There is no spool-up: the thrust,
  the gauge and the fuel burn use the same number at once.
- **Supercruise** needs fuel. It adds four times the frame's ticks to the thrust until that is full,
  and then ends. A thrust key ends it too, before the test for fuel.
- **Autopilot** keeps the speed it was switched on at, with the brakes alone and only in the air: in
  below that speed, out at or above it. Switching it on also levels the wings, and switching it off
  lets the brakes in.
- **L** starts the same levelling, pitch first and then roll. The strain of high g does so too; see
  "Load factor".

## Load factor

The load factor (`Smc_PlayerGLoad`) is in tenths of g, the figure on the HUD. The stick commands g
directly, and the pitch rate follows from it and the airspeed. `AeroMaxGLoadTable` caps it where the
wing would stall, at `(V / Vs)^2`. The model has no angle of attack: a stall speed that grows with
g, `Vs * sqrt(n)`, stands for it, and dividing the thrust by the G-load stands for induced drag. At
+5.0 g and up, or -2.4 g and down, strain builds up that ends in a blackout or a redout. When it
reaches its maximum of 100, the aircraft returns to level by itself (`4f08`), as with the L key.

## War-zone boundary

The world is not a torus. X and Z each have one bit above their 16.16 value, bit 0 of a byte in
`Smc_PlayerPosXZTopBytes`, kept by the `adc` at `5192` and `51ae`. The other seven bits of each byte
are leftovers of how it was set up. `FlightModelUpdateWarZoneFlag` (`5244..525f`) sets
`PlayerState_OutOfWarZone` whenever that bit and the coordinate's own top bit differ, which is
outside -32768 to 32767 on either axis. It does so every frame.

The effects of the flag are in several places:

| Effect | Where |
|---|---|
| only the cannon rounds, the player's missiles and the player's decoys are drawn; clouds still are | `src/r_render3d.c` (`CullAndSortScene`, `343e..34f3`) |
| the `OUT OF WAR ZONE` message, every frame | `src/a_fly.c` (`3449..344e`) |
| nothing collides and nothing is hit | `src/a_fly.c` (`f098`) |
| the return bearing on the HUD, no sector, an empty scope and no map | [`cockpit-rendering.md`](cockpit-rendering.md) |

The clouds are still tested with the original's 16-bit distances, which wrap.

## In this port

The model is `src/s_player.c`. The flight's start is `FlightModelInitialize` there and
`InitializePlayerFlight` in `src/a_fly.c`. The state is `FlightModelState`, with the load factor in
`load_factor`.

### Evidence and tests

`tests/player_test.c` holds the model to the original in two ways.

**Recorded steps.** Three steps were run in the original's machine code from one airborne state,
with a frame time of `0500h`: controls centred, a pitch input of `1800h` and a roll input of
`0500h`. The test compares the whole state after each, fractions included. It tells apart the path
through G-load and lift from the roll. The program that captured them was removed afterwards. It
first checked that `AngleToSinCosIndex(0x8000)` gave `0x0400`, and it dropped the emulator's
translated code after writing the operands that the original patches.

**Cases read from the instructions.** Thrust limits and cancelling, refused controls, the four
warning speeds, the exact drag of brakes and flaps, the flaps' lower stall speed, supercruise,
autopilot, levelling, and the war-zone flag in all four combinations of the two bits on both axes.
The keyboard's smoothing has been checked less than the physics.

The flag's effects have tests of their own: `CheckOutOfWarZonePassList` in `tests/frame_test.c`, and
`CheckVectorForWarZoneBearing` and `CheckMfdMapWithHeadingOutOfWarZone` in `tests/cockpit_test.c`.
The bearing is tested on the exact diagonal, where `AtanQuadrant` returns `0x0100` without its
table, so 225 and 045 follow from the circle alone. Its second case lies one unit past the
south-west corner, where the 16-bit words alone would point to the opposite corner.
