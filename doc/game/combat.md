# Combat

This document describes the weapons, missiles, decoys, damage, explosions, the enemy fighters, SAMs,
and the animation scripts of the other objects of a mission. The original is `combat.inc`, with the
collision and damage parts of `collision.inc` and the script interpreter of `scene.inc`.

It covers how the parts work together and the details that are easily overlooked. The comments of
`src/s_combat.c` explain the rules themselves. Two related subjects have documents of their own: the
player's collisions ([`collision.md`](collision.md)) and the game for two players
([`head-to-head.md`](head-to-head.md)).

## Constraints

- **All objects are `Entity` records in one arena** in segment 3, at fixed addresses. The program
  relies on what lies next to what, and in two places its defects write into the neighbouring record
  (the area-damage ring and the first patrol point, below). Moving a pool changes them.
- **The order of the lists matters.** New missiles go to the head, fighters are walked newest first,
  and trees are rebuilt in the lists' order. Random numbers are drawn along the way, from one
  generator that the whole game shares.
- **Search trees belong to a frame.** The world is drawn from the trees of the frame before; the hit
  tests use the ones the missiles' own update has just built. See "Missile update".
- **Damage does not come from the drawing.** Hit tests use the models' extents and the path flown.

## Entity views

An `Entity` keeps its last bytes for different things, depending on what it is. The views below have
names in `src/s_entity.h`, after `structs.inc`:

| View | Bytes | Used for |
|---|---|---|
| `SteerView` | `51h..57h` | how the Entity answers to steering |
| `MissileNav` | `58h..5bh` | a missile's target, and the tick from which it steers |
| `FighterView` | sixteen bytes of state | a fighter; `PatrolNav` and `CrashNav` share `58h..5dh` |
| `AnimView` | `51h..5bh` | the place in a script, and the home position |

A crashing fighter's destination has an X and a Z only. Which view is right follows from the pool
the Entity is in, or from what updates it; nothing checks it at run time. The player's Entity is at
offset `0c00h`.

## Missile update

Every guided missile is an Entity in a pool: a list of free ones, then the ones in use with their
search tree. `ActivatePoolEntity` (`30fa`) puts the newest at the head. `RetirePoolEntity` (`310b`)
takes one out without disturbing the others.

| Pool | Made by | How many |
|---|---|---|
| the player's missiles | `AllocPlayerMissilesAndDecoys` (`3b85`), as the flight starts | 8; in head to head 1, 3 or 4, by the speed of the link |
| the player's chaff and flares | the same | 9 of each |
| the enemy fighters' missiles | each fighter, as the scene loads (`351b`) | 1 to 4 per fighter, by rank |
| the fighters' decoys | the same (`3573`) | 4 per fighter |
| SAMs | nothing: a launcher becomes its missile | one per launcher |

One routine moves all missiles (`TickMissiles`, `3be4`). The pools differ in one number, the shift
that makes them turn: 4 for the player's, 3 for the enemy's while ECM is on and else 4, and for SAMs
the value last set for the enemy's missiles, because it is not set again.

For each pool a frame empties the tree, moves, hits and retires the missiles in list order, and
builds a new tree. This happens at `f022..f028`: after the player's own Entity is refreshed
(`f01c`), while the world is being drawn, and before the hit tests (`f0ad`). So the drawing of this
frame used the tree of the last one, and the hit tests use this one.

- **The player as a target** is recognised by the address `0c00h` (`3c6d`). That is why
  `UpdatePlayerEntityAndShadow` writes the player's position and matrix there before it tests
  whether to draw anything.
- **Lead.** Aircraft are aimed at ahead of their nose, from the signed bytes of their matrix
  (`3c64..3c90`): the player and the two fighter classes, `52h` and `53h`.
- **A random draw without effect.** A missile that turns at its limit draws a number once every 128
  ticks before it tests a chance that is 0 for missiles (`3d03`). The number is discarded, but it
  must be drawn.

**The cannon** has no pool. Its four rounds are fixed Entities of `51h` bytes at Seg3 `0ca2`, after
the player and its shadow, which `InitCannonAndExplosionPools` (`38ae`) prepares. Flag bit 7 says
that a round is ready to fire (`3900..3924`). `TickCannonRounds` (`3af8`) builds their tree anew
every frame. A round past its time is marked ready again but still moves and joins the tree in that
frame. The renderer walks that tree first, inside and outside the war zone.

**Firing with nothing free.** When no missile is left in the pool, the launch does not happen and no
ammunition is spent. Decoys behave differently; see below.

## Chaff and flares

C and V pick the store, the pool and the model. They then tell the opponent (in head to head), spend
one, repaint the loadout display and play the sound, all before they look for a free decoy
(`3e20..3e6c`). An empty store does nothing at all. An empty pool still costs one.

`SpawnDecoy` (`3e6c..3e94`) leaves the decoy where the aircraft is, for 256 ticks, and does not set
its class. It becomes the target of the first missile that is chasing that aircraft and is not of
the class that resists it (`3e94..3eb0`). Chaff searches the enemy's missiles and then the SAMs,
sparing class `3ebh`; a flare searches the enemy's missiles only, sparing `3e9h`.

The second search, at `3e3a`, is made without a test whether a decoy was free. This has no effect:
the pool has nine, and one life has nine chaff. In head to head a new life can begin while the last
one's still falls, but there are no SAMs.

## Target acquisition

The routine is `TickTargetAcquisition` (`9593..9672`). T looks for another target, Backspace
releases it. The search takes only Entities that the last draw has given view coordinates
(`f0ff..f105`): those in view and, for the Backwinder, which fires backwards, first those that the
draw left out. The search of each frame sees this frame's draw. T acts before it and sees the one
before. All other Entities hold old or zeroed view coordinates, and would produce a lock on an
object that is not in view.

## SAM launch

`TryLaunchSam` (`3ef1`) contains the complete launch logic. It fires at most one missile every 128
ticks, and only if four tests allow it. Two details have to be kept:

- The launcher's own Entity leaves its group and becomes the missile. It never goes back, so a site
  fires once in a mission. Which site fires is the first in the tree's order, and nothing random is
  drawn.
- The height test is one unsigned compare that turns away world Y from -75 to -1. A player on or
  under the ground passes it, like one higher up.

Afterwards two trees are rebuilt, because one group lost an Entity and the other gained it. SAMs are
tested against the player before the fighters' missiles, and show on the all-round radar but not on
the radar warning scope.

## Hit detection and damage

`ScanPlayerMissilesForHits` (`3dfd`) finds what a missile flew through, and `TickMissiles` (`3c2b`)
whether it reached the ground. Both go on to `DispatchImpactByClass` (`3f62`):

| Weapon | Effect |
|---|---|
| MRASM (`3efh`) | a stick of seven explosions along Z |
| ASALM (`3f0h`) | a ring of eight explosions |
| CSW (`3eeh`) | 210 points for every Entity within 1000 units among the enemy armour, the route traffic and the trains, through a queue; if that adds nothing new, five explosions in a half ring |
| the others | one explosion |

`ApplyDamageStageCore` (`9824..98e9`) applies damage to an object. A model's `damage_stage` word,
inverted, is the number of the model it turns into. Bit 15 of the inverted word says that there is
none, and bit 14 that the new model keeps the height. The remaining damage is applied to it, a
negative strength leaves a wreck for good, and after the last stage the object is gone from the
picture and from the hit tests.

**The area-damage queue** is a ring of 20 records at Seg3 `0f8e..1005`, between the explosions and
the first pooled Entity. It holds 19, since equal cursors mean empty. `ApplyQueuedAreaDamage`
(`401c`) takes one entry every 16 ticks. While an Entity waits, flag bit 6 keeps it from being
queued twice.

*A defect.* A full ring drops its oldest record and should clear that Entity's flag. The instruction
at `4007`, `and byte ptr [bp+032h],0bfh`, runs while BP is still the ring's cursor. It clears bit 6
of the byte `32h` past the new cursor: part of a pointer eight records on while the cursor is in
slots 0 to 11, or a byte of the first pooled Entities from slot 12. The dropped Entity keeps its
flag and is never queued again.

**Explosions** are a ring of eight that holds at most seven, each for 63 ticks (`40a6..412c`). Each
new one clears the fractions of its position. An ordinary one and a cannon hit set the two size bits
of the slot's flags; a shell burst leaves them as the slot's last user had them (`40fb`).
`RenderExplosion` (`ba77..bb3d`) picks one of eight sizes by distance and one of six pictures by
age.

## AI fighters

Patrol, attack and crash are at `34f4..38ad` and `3664..36d6`. No fighter attacks before tick 2000
of the flight (`ed26`), the same tick that holds back the SAMs.

- **The first patrol point is overwritten.** A fighter writes its four patrol points at the arena's
  cursor without moving it, and then takes four decoys from the same place (`3573`). So the first
  decoy holds the points. Linking it into the free list writes over the X of point 0, and a decoy
  dropped into it later writes over the points themselves.
- **Decoys.** Every 128 ticks a fighter with one of the player's missiles behind it may drop chaff
  or a flare in turn, with a chance of (rank + 1) in 8 (`3618..365d`). Its chaff draws off the first
  missile chasing it; its flare does nothing.
- **Following a leader.** A patrol point whose Y has bit 0 clear makes the fighter follow the leader
  of the scripted flight, if the mission has one (`370a..372b`).

### Attack speed limits

The limits on a fighter's speed come from one signed byte that is read from the wrong place,
`CS:((fighter + 3985h) & ffffh)`: a byte of the program that depends on where the fighter's Entity
lies. The floor is `0c00h + 16 * byte` and the ceiling `2100h - floor`, both wrapping to 16 bits and
compared unsigned. A negative byte can let a fighter pass 800 or 900 mph, and a positive one can put
the floor above the ceiling.

**Turning depends on the frame rate.** A fighter's heading takes half its roll once in every frame,
whatever the frame's length (`3d74..3d9b`), while its pitch, roll and movement go by time. So a
slower machine gives fighters that turn more slowly.

## Animation scripts

`TickAnimatedGroups` (`4809`) steps each Entity of five groups once a frame and rebuilds the group's
tree. The scripts are at `48b7..4d56`, and the Entity holds its script's address where others have
that of their update routine. The comment above the scripts in `src/s_combat.c` lists the opcodes.
Three details are easily overlooked:

- **`anim_resetpos` ends its group's turn.** For the first Entity of a group it sends every Entity
  with the same script home and leaves the loop (`46f5`): no other Entity of the group moves in that
  frame, but the tree is still rebuilt. For any later Entity it does nothing.
- **The tank battle's roll may not be random.** With a burst it is the burst's random byte. Without
  one it is what the range test left in `AL`: the low byte of the squared distance, or of the
  player's altitude when the player is too high. A tank that loses goes through the damage stages
  with 10000 points and no score.
- **A burst near the player sets both size bits of the player's own flags** (`4101`), a defect. They
  stay set, and one of them draws the landing gear and goes to the opponent in head to head
  (`33be..343e`, `cee5`). Each flight sets the flags anew (`eeb2`, `ef9e`), and the G key flips the
  bit apart from `LandingGearFlags` (`9f11..9f1c`), so the gear that is drawn and the gear that
  flies can disagree.

## In this port

The code is `src/s_combat.c`, on the scene that `src/s_objects.c` loads and keeps. All pools are at
the original's addresses, and all defects described above are kept, with the one exception below.

| Part | Port |
|---|---|
| the views of an Entity | small typed pointers from `src/s_entity.h`, not offsets |
| the player's Entity | `PlayerEntity()` |
| a pool of missiles or decoys | `SceneEntityPool` |
| the target acquisition | `CombatAcquireTarget` |
| the damage stages | `SceneApplyDamage` |
| the enemy fighters | `CombatUpdateAiFighters` |
| the animation scripts | the original's bytes, in `src/s_combat.c`; `Entity.update_fn` holds the script's original address |

### Difference: attack speed limits

This is `gap 384a` in the source. The port gives every fighter the byte 0 for the limits of its
speed: a floor of `0c00h` (384 mph) and a ceiling of `1500h` (672 mph), before the frame's step.
Some of the addresses that the original reads are operands that it rewrites as it runs, so reading
its program once, as the fighter appears, would not be the same either.

### Tests

`tests/combat_test.c` covers all of this, with numbers derived from the assembly. Zulu Alert at the
rank that gives two missiles a fighter has 46 enemy missiles, which it counts.
