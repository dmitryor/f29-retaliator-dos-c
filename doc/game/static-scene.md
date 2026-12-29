# Scene loading

This document describes scene loading: before a flight, the loader reads the models and places every
object of the mission. The original is `scene.inc`. `src/s_objects.h` describes the lists and trees
that the objects join.

## Constraints

- **The order of loading matters.** Four containers of models load one after another at the same
  place in Seg2, and each keeps only the models that something uses. What refers to a model must
  therefore be read before its container.
- **An Entity's size depends on its kind.** The loader takes them one after another from one arena
  in Seg3, and nothing checks for its end. The data is trusted.
- **An object joins its list and its tree where the file puts it.** Only then does its own set-up
  routine run, which may move it (`45ef..45fb`).
- **The scene draws random numbers.** Each tank of a battle takes one, so the order of the objects
  is part of the game's random sequence.

## Model containers

| Resource | Models | What is placed |
|---|---|---|
| `208h` | both planes and their shadows, the cloud, chaff, flare, missiles, cannon round; all are kept | the clouds |
| `209h` | those of the theatre | the objects that are there in every mission |
| `20ah` | those of the mission | the mission's own objects, or Zulu Alert's fighters |
| `20bh` | wrecks | nothing; kept when a loaded model names one as its next damage stage |

The scene file of the theatre is a list of objects, then the clouds, then a list for each mission.
An object is seven bytes: its model, then X, Y and Z, with the top bit of X and Z flipped. The
clouds are a count, then X, Y and Z of each as they are.

## Object spawning

`MissionSpawnLists` (`4603`) names, for each mission, the classes of object that take part in it.
Each name is a record of `ObjectDispatchTable` (`4dec..4e81`), with the group to join and the set-up
routine. An object whose class is not in the mission's list is scenery.

| Size | Used for |
|---:|---|
| `33h` | clouds and scenery |
| `5ch` | an object that takes part |
| `61h` | a fighter |

| Set-up routine | What it does |
|---|---|
| `InitAiFighterSpawn` `34f4` | a fighter: 500 mph, ten decoys, missiles by the pilot's rank, and four points to patrol: 1,024 units north and south, and 1,024 east and west, the last two 512 higher |
| `NoOpSpawnInit` | nothing, for the missile launcher |
| `SpawnOnConvoyRouteHeat` to `SpawnOnSquareRoute` `4d6f..4da8` | starts the script of a route. A train takes `TrainRunTestRange` in mission `2eh` and `TrainRun` in every other |
| `SpawnFriendlyBattleTank`, `SpawnEnemyBattleTank` `4dca..4dea` | moves the tank to the current position of the battle, then picks one of six routes at random |

The routes end in `InstallAnimScript` (`4da9..4dc9`): the script takes the place of the update
routine, the object's position becomes its home, and it starts at once. [`combat.md`](combat.md)
describes the execution of the scripts.

Zulu Alert has no list in the scene file. `LoadZuluAlertTemplate` writes 23 fighters from a table
(`43e0..4469`) into the file's place in memory and has them placed like any other objects.
[`zulu-alert.md`](zulu-alert.md) describes that flight.

## In this port

The code is `SceneLoad` in `src/s_objects.c`, and the table in `src/a_catalogue.c` assigns a group
and a set-up routine to each class of object.

### Entity table

`SceneRuntime` has a table of 512 records, one for each Entity, with its address, its group and
whether it is falling. The original has no such table; it finds everything through the lists. The
Entities themselves are the original's records, linked by the original's `next`, and addressed
within Seg3 by the two-byte `EntityPtr` ([`pointer-kinds.md`](../port/pointer-kinds.md)). Nothing
counts them against the 512 entries of the table.

### Tests

`tests/objects_test.c` loads small containers built in the test and checks the lists, the sizes and
Zulu Alert's fighters.
