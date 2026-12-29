# Collision, landing and flight termination

This document describes the collision of the player's aircraft with objects and missiles, the
evaluation of ground contact, and the events that end a flight. The original is in `fly.inc`,
`collision.inc` and `commands.inc`.

## Constraints

- **All flight terminations use one mechanism**: the code calls `RaiseFlightExitEvent` with a code,
  and the loop looks at the largest code once a frame.
- **Random numbers are shared by the whole game.** Whether a path draws one is part of its
  behaviour, because every later draw depends on it. The table at the end counts them.
- **The collisions run after the frame is drawn.** An explosion or a damaged system shows on the
  next frame.
- **The landing strip is a rectangle in a table, not the runway that is drawn.** The comment above
  `AirstripUnderPlayer` in `src/s_player.c` has its size in real units.

## Order within the frame

This is `@@FrameLoop` of `fly.inc`. The test for the end of the flight is the last step, right after
the keys.

| Address | Work | Runs when |
|---|---|---|
| `efdf..efe8` | `ReadFlightControls`, `FlightModelUpdate` | `Smc_PlayerAliveFlag` is not 0 |
| `eff6..f031` | the world, with the player's body and shadow | the flag is 1, for the body and shadow |
| `f09f..f0f5` | the player's collisions | the flag is 1, inside the war zone |
| `f0f6..f0f9` | what the player's rounds and missiles hit | the same |
| `f0fc` | `UpdateDamageEffects` | the flag is 1 |
| `f263` | the cockpit or the view's text | always |
| `f267` | `CheckGroundContact` | always; it tests the flag itself |
| `f26a` | `HandleFlightInput`, the keys | always |
| `f26d` | the test for the end of the flight | always |

## Player collision detection

`CombatCheckPlayerCollision` (`f09f..f0f5`) sweeps the aircraft along the path it flew this frame,
from its old position to the new one. The flight model records the old position one axis at a time,
just before each new high word lands (`5169`, `5187`, `51a3`).

1. The aircraft does no damage to what it hits: `f0a7` clears the strength that the player's rounds
   and missiles, which use the same sweep, leave in place. Only an Entity that already has exactly 0
   hit points moves on a damage stage.
2. SAMs come first, then the enemy fighters' missiles (`ScanPoolForSweptHit`, `9788..980b`). A
   missile counts as a hit within 40 units (`28h`) on each axis, whatever its model, among those
   within 256 units (`100h`). The first one in the tree's order is taken, which need not be the
   newest. It disappears without an explosion of its own, damages the aircraft and ends the search.
   So a missile hit alone never ends the flight.
3. Then the eight groups of `collision_scan_roots` within 1024 units (`400h`,
   `ScanRootsForSweptHit`, `96af..9787`). An object counts as three quarters of its size in X and Z
   and its whole size in Y. One without height is not solid, except a runway (class `2ah`) hit by an
   MRASM (class `3efh`). Entities with flag `40h`, already waiting for damage, are skipped. The
   first hit wins.

| Hit by | Flight ends | MFD may fail | Damage word |
|---|---|---|---|
| an enemy fighter (class `52h`, `53h`) | no | yes | the random word, whole |
| any other object | event 9 | only if damaged before | see below |
| a SAM or an enemy missile | no | only if damaged before | see below |

An aircraft whose low damage byte is still 0 takes only `low & high & 7eh` of the random word into
that byte, so its radio is spared and no fire breaks out. One that was damaged before takes the
whole word. The high byte, the temporary faults, is always merged whole, because `f0f2` is one `or`
of a word. `src/s_condition.h` says what each bit does.

## Ground contact

`CheckGroundContact` (`9460..9592`) runs every frame and does nothing unless the player is alive and
on the ground, which is a world Y of -20 (`-14h`), an altitude of 20 units. In the air it clears
`PlayerState_OnRunway`. On the ground it goes through the tests of a safe landing in a fixed order;
a failure raises event 7, a crash, or event 15, a landing fault.

- The touchdown sound comes before the brake, gear and top-speed tests (`9507`), so it can be heard
  in a frame that turns out to be a crash.
- Once down, a pitch outside its window is allowed, and that frame skips the tests after it.
- There is no test of how fast the aircraft sinks.
- Passing every test sets `PlayerState_OnRunway`. When the aircraft then stops, `SharedScratchByte`
  goes from `ffh` to 0, and Esc ends the flight.

While the aircraft stands there, the view shows `HIT ESC TO QUIT MISSION` at column `70h`, or
`WELL DONE. HIT ESC TO END MISSION` at column `5ch` once the objective is met. It is at row `17h` in
view 0 and row `6bh` in view 10, and in no other view.

## Flight termination

`RaiseFlightExitEvent` (`a02b..a034`) keeps the largest code raised, unsigned, so the worst one of a
frame is the one that counts.

| Code | Raised by |
|---|---|
| 1 | the parachute coming down (`a8ec`), Esc under the parachute, or ejecting in head to head |
| 5 | Esc while stopped on a strip (`a029`) |
| 7 | a crash on the ground, or ground that is no strip (`94a6`) |
| 9 | hitting an object that is not a fighter (`f0d5`) |
| 12 | a cruise missile reaching its target, a step of its script (`4784`) |
| 15 | a landing fault: brakes against thrust, or too fast (`94b9`) |

Head to head adds bit 7 when the opponent has answered, and leaves by its own path at `f2a1`,
`HandleHeadToHeadExit` ([`head-to-head.md`](head-to-head.md)). Every other flight goes on to the
debrief ([`debrief.md`](debrief.md)), with one exception.

**The abandoned aircraft.** Under the parachute, an event from 5 to 10 is the crash of the abandoned
aircraft (`f276..f28e`). It explodes, the event is cleared, and the flight continues with
`Smc_PlayerAliveFlag` at 0. That stops its physics, its collisions, the ground test, its body and
shadow, and the enemy fighters' attack runs (`377f`), while the pilot comes down.

**The Esc key** (`KeyEject`, `9fb9..a037`) makes these tests in order:

1. Stopped on a strip: the flight ends with event 5, except in head to head before its last target.
2. Already under the parachute: event 1.
3. Left MFD not yet showing the prompt: all three show EJECT, and the pilot has 256 ticks to press
   again.
4. Head to head: event 1.
5. Otherwise the damage and the half of the map are recorded for the debrief, and the pilot ejects.
   The half comes from bit 0 of each byte of `Smc_PlayerPosXZTopBytes`.

## Random number consumption

| Case | Draws |
|---|---|
| no hit | 0 |
| a fighter | 2: the damage (`f0d0`), then `FailRandomMfd` |
| a missile or another object, damaged before | 2 |
| a missile or another object, healthy | 1 |
| anything on the ground | 0 |

`FailRandomMfd` always draws, even when its number spares the MFDs. `SpawnExplosionAtPlayer` and
`RaiseFlightExitEvent` draw nothing.

## In this port

The collision rules are in `src/s_combat.c` (`CombatCheckPlayerCollision`), the landing and ejection
rules in `src/s_player.c` (`CheckGroundContact`, `EjectKeyEndsFlight`), and the loop that calls them
is `RunInteractiveFrames` in `src/a_fly.c`. The old position is `old_pos`, which `FlightModelStep`
records. `CockpitDrawGroundedBanner` in `src/cockpit.c` draws the banner of a stopped aircraft apart
from the rules, as [D022](../port/design.md) permits.

### Deliberate difference: source class

The sweep reads the class of what is moving from the player's Entity at `SS:0c30`. Nothing in the
original ever writes it there, so the original reads whatever the loader left. The port takes the
class from the aircraft's body model, the way `AttachModelToEntity` (`44f8`) fills every other
Entity. The value matters only for objects without height, which also need the source class `3efh`,
so neither reading makes flat ground solid to the player. The source's
`deliberate doc/game/collision.md 9769` tag cites this paragraph.

### Port-only switch `/N`

`/N` on the command line turns off collisions with objects, hits by enemy missiles, and the two
ground events. The aircraft can then fly through scenery and land anywhere. A proper landing, the
stopped banner and the levelling of the roll still work. The original has no equivalent. The flags
are `kCollisionDisable*` in `src/s_sortie.h`, off by default (D015 in
[`design.md`](../port/design.md)).

### Tests

| Test | What it holds |
|---|---|
| `tests/combat_test.c`, `CheckPlayerCollisionBlock` | the event, the draws and the damage of each kind of hit, the cleared strength, and `/N` |
| the same file, `CheckAiMissilesAndPlayerDamage` | the missiles' margin, at both sides of `28h` |
| `tests/cockpit_test.c`, `CheckGroundContactGates` | every landing test at both sides of its limit, and where the banner is |
| the same file, `CheckDoubleEscEject` | arming, confirming, what is noted for the debrief, and the largest code winning |
| `tests/player_test.c` | `old_pos`, against a step recorded on the original machine |
