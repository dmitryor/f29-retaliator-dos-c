# Source reading guide

This document is an introduction to the source for a first reading. It names the main functions in
the order in which they are best read. Every name below can be searched for in `src/`, and the
comment above each function has the details.

Read "Shared conventions" in [`../src/README.md`](../src/README.md) first. It defines the units (4
feet), the angles (2048 to a circle) and the clock (100 ticks a second) on which all numbers in the
code depend.

## Source conventions

- **`// asm: Name 5571..571e`** says which part of the original program a function was translated
  from. So does a name in brackets at the end of a comment. Both matter only for a comparison with
  the assembly.
- **`SubI16`, `AddI16`, `Imul16Hi`** are ordinary arithmetic that wraps or keeps the high half as
  the 8086 does. Read them as `-`, `+` and "multiply by a fraction".
- **Original defects are kept.** The port does what the 1990 game did, defects included, and a
  comment says so where it matters.
- **The order of calls is significant.** All of the game shares one sequence of random numbers
  (`Random`), so an extra call anywhere changes everything after it.

## Program start to flight

1. `main` (`a_main.c`) reads the options, sets the machine up, shows the title
   (`RunBootTitleSequence`) and calls the menu.
2. `RunMainMenuAndGame` (`f_menu.c`) is the main menu. A campaign goes on to `MissionControlPage`,
   the hub between flights, whose pages are in `f_campaign.c`.
3. `ShowBaseAndStartMission` leads to `LoadMissionAndFly`, which is the whole of a mission in a few
   lines: fly it, count the kills, debrief.
4. `RunFlight` (`a_fly.c`) loads the theatre (`LoadMissionScene`), puts the player on the runway or
   in the air (`InitializePlayerFlight`) and runs the loop.

## Flight frame sequence

`RunInteractiveFrames` (`a_fly.c`) is the main loop of a flight and the most important function to
read. Each iteration does the following:

| Step | Function | File |
|---|---|---|
| Read the mouse, the stick or the keys | `ReadFlightControls` | `s_player.c` |
| Fly the aircraft | `FlightModelStep` | `s_player.c` |
| Sound the engine | `UpdateEngineSound` | `s_combat.c` |
| Place the camera | `ViewSetup` | `r_view.c` |
| Draw the ground and list what is in sight | `FlightFrameCullCombat` | `r_frame.c` |
| Move traffic, missiles, shells and decoys | `TickAnimatedGroups`, `CombatIntegrate` | `s_combat.c` |
| Let a missile site fire | `TryLaunchSam` | `s_combat.c` |
| Draw what was listed, and the explosions | `FlightFrameDrawCombat` | `r_frame.c` |
| Find what hit what | `CombatCheckPlayerCollision`, `CombatResolveHits` | `s_combat.c` |
| Pick the target, and fly the enemy fighters | `CombatAcquireTarget`, `UpdateAiFighters` | `s_combat.c`, `a_fly.c` |
| Ask whether the mission is done | `MissionObjectiveMet` | `s_mission.c` |
| Draw the instruments | `CockpitRenderView` | `cockpit.c` |
| Has the aircraft landed or crashed? | `CheckGroundContact` | `s_player.c` |
| Act on the keys | `HandleFlightInput` | `a_fly.c` |

The world is drawn between two parts of its update, so the picture combines two states: objects are
drawn where they were before this frame's move, and the explosion of a hit by the player appears one
frame later.

## Main execution paths

**Aircraft control.** `ReadFlightControls` turns the keys or the stick into a roll rate and a pitch
rate. `FlightModelStep` works out from them, and from the thrust, the attitude, the speed and the
position. [`flight-model.md`](game/flight-model.md) explains the physics.

**Missile launch and impact.** The fire key calls `CombatFireSelectedWeapon`. `CombatIntegrate`
moves the missile each frame, and `GuideMissile` steers it. `CombatResolveHits` finds the object it
hit, `SceneApplyDamage` applies the damage, and `DispatchImpactByClass` creates the explosion.
[`combat.md`](game/combat.md) has the weapons and [`collision.md`](game/collision.md) the search.

**Rendering of an object.** `SceneRenderCullAndOrder` (`r_render3d.c`) finds the objects in sight
and sorts them, far ones first. `SceneRenderDraw` draws each with its own function, and for a model
that ends in `RunMeshFaceStream`, which runs the drawing commands of the face stream.
[`geometry-renderer.md`](game/geometry-renderer.md) has the details. This code is optimised for
speed and is best read last.

**Mission result.** Whatever ends the flight calls `RaiseFlightExitEvent` (`s_sortie.c`), and the
loop stops at the end of that frame. `DebriefMapOutcome` (`c_campaign.c`) turns the event into one
of sixteen outcomes and adds up the score. `DebriefCampaignMission` (`f_debrief.c`) applies the
consequences to the pilot's record and shows the page. [`debrief.md`](game/debrief.md) has the
rules.

## Entry points for changes

- Mission objectives: the scripts at the top of `s_mission.c`.
- Key assignments: `KeyActionTable` (`a_fly.c`).
- Weapon properties: the weapon tables in `s_combat.c`.
- Consequences of a flight for the pilot: `DebriefCampaignMission`
  (`f_debrief.c`).

[`../README.md`](../README.md) says how to build, and [`command-line.md`](port/command-line.md) has
the command line that starts a flight directly.
