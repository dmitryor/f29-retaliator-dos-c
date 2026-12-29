# F29 Retaliator in C, for MS-DOS

The complete program of **F29 Retaliator** (Digital Image Design, 1990), translated from its
original assembly to C. It is still a DOS program, for a PC with a 286 and a VGA, and it runs in
16-bit real mode as the original does.

It contains the whole game: the title, the menus, the pilot log, the campaigns in all four theatres,
combat, music and sound effects, and the game for two players over a serial cable. The C follows the
original procedure for procedure, down to its random numbers and its defects, and the comments are
written for a reader who wants to know how a 3-D flight simulator of 1990 worked.

The working name of this program is retal-c. Its messages and the comments of the SDL version use
that name.

**You need your own copy of the original game for DOS.** If you do not have it, please
[buy it on Steam](https://store.steampowered.com/app/1302270/F29_Retaliator/). Its pictures, models,
music and theatres of war are read from `RETAL.00` and `RETAL.01`, which are not in this repository.
You can [check that you have the right files](#game-files).

There is no compiled program here. The build takes a few seconds. To play the game on Linux, macOS
or Windows without an emulator, use its other version,
[f29-retaliator-sdl](https://github.com/dmitryor/f29-retaliator-sdl).

## Quick start

The program is built on Linux x86-64, also under WSL on Windows. The build needs Open Watcom 2 and
Python 3, and the program runs in DOSBox-X or on a PC with DOS.

1. Install Open Watcom. The code fills its segment almost completely, so another version of the
   compiler may make it too large. This is the version that `toolchain.lock` names:

   ```bash
   mkdir -p ~/openwatcom
   releases=https://github.com/open-watcom/open-watcom-v2/releases/download
   curl -L $releases/2026-08-01-Build/ow-snapshot.tar.xz | tar -xJ -C ~/openwatcom
   ```

2. Set its variables, in every shell in which you build:

   ```bash
   export WATCOM=~/openwatcom
   export PATH="$WATCOM/binl64:$WATCOM/binl:$PATH"
   export INCLUDE="$WATCOM/h"
   ```

3. Get the source, and build it in its directory:

   ```bash
   wmake
   ```

   The result is `build/RETALC.EXE`.

4. Copy `RETALC.EXE` to the directory with your `RETAL.00` and `RETAL.01`, and start it there under
   DOS or in an emulator.

   With DOSBox-X installed (`sudo apt install dosbox-x` on Ubuntu 24.04 or Debian 13, whose versions
   are in `emulator.lock`), you can also start it from the repository. `DIRECTORY` is the one with
   the game's files, which is not written to:

   ```bash
   RETAL_ORIGINAL=DIRECTORY wmake run
   ```

   `run` starts the game, and `flight-run` in its place starts a flight at once. The pilot log of
   `run` goes to `build/`, which `wmake clean` deletes. Both are silent:
   [`doc/port/dosbox-x.md`](doc/port/dosbox-x.md) says how to turn the sound on, and how to debug
   the program.

## Game files

The recommended way to get these files is to buy the original game, which is sold on
[Steam](https://store.steampowered.com/app/1302270/F29_Retaliator/). That is the DOS version, which
this port needs, and the port is developed and tested with its files:

| File | Bytes | MD5 |
|---|---:|---|
| `RETAL.00` | 239,200 | `d663514267971da6cbffd8ad6e838585` |
| `RETAL.01` | 359,172 | `0428285b4a2d49b532a3d5652643ac81` |

To get the MD5 hashes of your files, use `md5sum RETAL.00 RETAL.01` on Linux, or `certutil -hashfile
RETAL.00 MD5` on Windows, once for each file. The program does not check them, so files of another
release may load and then misbehave. Compare the hashes before reporting a fault.

`RETAL.LOG`, the pilot log, is optional: the game makes one.

## Playing

The program needs a 286, DOS 3.3 and a VGA. It uses a joystick, a PS/2 mouse, an AdLib or an MT-32
if they are there.

| Option | Effect |
|---|---|
| (none) | title sequence, then the main menu |
| `/S` | skip the title sequence |
| `/T` | title sequence only |
| `/Z` | straight into a Zulu Alert flight, without music; the program ends with it |
| `/N` | no collisions, no hits by missiles, no crashes into the ground |

A directory on the command line is taken as the place of the game's files.
[`doc/port/command-line.md`](doc/port/command-line.md) has the options for tests.

### Initial pages

Press a key to leave the title. After it come:

1. **Pilot authorisation.** The game asks for a sector from the manual. Type one or two letters or
   digits and press Enter. Any answer will do, as in the version on Steam.
2. **Insert the disk with the log.** This comes only when there is no `RETAL.LOG`. Press Esc to go
   on with an empty one.
3. **Enrolment.** Type a name, press Enter, and answer Y to a new pilot. Later, Up and Down show the
   pilots in the log, and Enter takes the one shown.
4. **The main menu.** 6 is a Zulu Alert, a flight against 23 fighters. 2 chooses the theatre of war
   and 7 leads to its missions: 1 chooses one there, and then 6 accepts it.

**Save with Esc in the main menu.** Only this writes the pilot log. The first time, the game asks
for the correct disk: press Enter, because Esc there gives up the save. The question QUIT TO DOS?
comes after the save, so N goes on playing with the log saved.

### Takeoff

A mission starts on the runway with the brakes on. **Release them with B before you open the
throttle.** At 70% thrust or more, the brakes damage the aircraft and the flight ends.

### Keys in flight

| Key | Effect |
|---|---|
| Up, Down | nose down, nose up |
| Left, Right | roll; Ctrl with an arrow key turns faster |
| `=`, `-` | throttle by a little; `+` and `_` (with Shift) by a lot |
| Z | supercruise |
| B, F, G | wheel brakes, flaps, landing gear |
| A, L | autopilot, wings level |
| Enter, Shift+F1 to Shift+F10 | next weapon, or one directly |
| T | look for a target now; without one the game also looks by itself |
| Backspace | drop the target |
| Space | fire |
| C, V | chaff, flare |
| E, S | electronic countermeasures, stealth |
| 1, 2, 3 | next page of the left, middle and right display |
| R | radar range |
| H, M, I | HUD, displays, colour of the HUD |
| F1 to F4 | views ahead, back, left and right |
| F5, F10, F11 | ahead without a cockpit, ahead and back over a low panel |
| F6, F7, F8, F9 | from behind the aircraft, from the south, from the north, from above |
| F12 | from behind the last missile |
| 9, 0 | the same as F11 and F12 |
| PgUp, PgDn | nearer and farther, in the outside views |
| D, X | detail, grid of dots on the ground |
| `.` | damping of the controls |
| P | pause; P again blanks the screen, and any other key goes on |
| Q | all sounds, effects only, silence |
| J, K | joystick on and centred, joystick off |
| Esc | twice within 2.5 seconds to eject; once to end the flight, when stopped on a runway or under the parachute |

They are the original's, from `KeyActionTable` in [`src/a_fly.c`](src/a_fly.c).

## Design

[`doc/port/design.md`](doc/port/design.md) explains the decisions behind the port and what each one
costs. In short:

- **One code segment and one data segment**, of at most 64 KiB each. The bulk data is in seven
  regions with the original's sizes.
- **A 286 and not an 8086.** A build for the 8086 is possible, but the game would be too slow on a
  machine of that class.
- **Fidelity before performance.** Where the two are in direct conflict, the port does what the
  original does.
- **A small part of the C runtime.** The program has its own startup code, and neither a heap nor
  streams.
- **`__based` pointers into the regions.** The regions lie outside the data segment, so a near
  pointer cannot reach them. A far pointer can, but it takes four bytes and loads its segment again
  at nearly every access. A based pointer is a 16-bit offset, as in the original's records, and its
  type says which segment it belongs to.
- **Game objects are reached through `ES`.** The original has its stack in the objects' segment and
  reads their fields through `BP`, which needs no segment load. Open Watcom keeps `BP` for its own
  stack frames, so a function in C that uses an object loads `ES` first.

## Studying the code

[`doc/reading-tour.md`](doc/reading-tour.md) follows a flight, a frame and a missile through the
code, and [`doc/README.md`](doc/README.md) lists the documents on the game and on the port. The
source shows how a flight simulator drew a 3-D world without floating-point arithmetic or 3-D
hardware. Good places to start:

| Technique | Where |
|---|---|
| Fixed-point arithmetic, sine tables and rotation matrices in 16-bit integers | [`src/m_math.h`](src/m_math.h) |
| Search trees that find the objects near the camera without visiting all of them | [`src/s_objects.h`](src/s_objects.h) |
| Drawing from far to near, levels of detail, clipping, and models stored as byte code | [`src/r_render3d.h`](src/r_render3d.h) |
| Leaving a model through the processor's divide fault | [`doc/game/divide-unwind.md`](doc/game/divide-unwind.md) |
| Filling polygons eight pixels at a time | [`src/v_span.h`](src/v_span.h) |
| Shifting a picture with the video card's rotate register | [`doc/game/mfd-window-blit.md`](doc/game/mfd-window-blit.md) |
| Three display pages, with an instrument panel that is redrawn only where it has changed | [`src/v_video.h`](src/v_video.h) |

Two properties of the code go against modern programming rules, and both are intentional:

- **It uses a great many global variables.** The original keeps its state at fixed addresses.
- **It trusts its data and checks few boundaries.** An index or an offset from the game's files is
  used as it is, as in the original.

Both follow the original, and they are crucial here: passing the state through parameters and
pointers, and checking every access, would make the program too large and too slow. They are not
defects. Please do not attempt to fix them.

For this reason, use only unaltered game files, and a pilot log that you trust. A damaged or
modified file can crash the program or make it misbehave.

## Layout

| Path | Contents |
|---|---|
| [`src/`](src/README.md) | the game, in one directory; the prefix of a file's name gives its module |
| [`doc/`](doc/README.md) | `game/` describes how the game works, and `port/` how and why the C program is built this way |
| [`tests/`](tests/README.md) | DOS programs that test the game's modules |
| [`tools/`](tools/README.md) | the launcher for DOSBox-X, checks of the program, the formatter, and the linker's files |
| [`Makefile`](Makefile) | the build, for `wmake` |
| [`AGENTS.md`](AGENTS.md) | instructions for coding agents that build or change the program |
| [`REVISION`](REVISION) | identifies the private commit that this release was made from |

The prefixes in `src/` are `a_` for the application, `c_` campaign, `f_` front end, `s_` simulation,
`r_` and `v_` graphics, `i_` and `mw_` the machine and DOS, and `m_` the core. `cockpit.c` and
`resource.c` are modules of one file and have no prefix.

## Tests

| Command | What it does |
|---|---|
| `wmake check` | builds the game and checks its size, its segments and the layout of the source |
| `wmake smoke` | runs 18 test programs and the game's startup in DOSBox-X |
| `RETAL_ORIGINAL=DIRECTORY wmake smoke-original` | tests the title, the menus and a frame of a flight with the game's files |

## Development

The work is done in a private repository, and this one gets its releases, one commit each.
[`REVISION`](REVISION) has a hash that identifies the source of a release to the maintainer.
[`CONTRIBUTING.md`](CONTRIBUTING.md) says how changes are taken. The tools used include Ghidra, in
the early stages, and the AI assistants Claude and GPT.

## Legal

This is an unofficial, non-commercial project to preserve the game and to show how 3-D games were
programmed for the PCs of its time. It is not affiliated with, authorized by or endorsed by Digital
Image Design, the game's publishers or any current rights holder. The name *F29 Retaliator* is used
only to say which game this is. The game and all original material remain the property of their
owners.

This project does not replace the game. It needs the data files of your own copy, and it does not
supply them or help to find them.

The source is a translation of the original DOS program. It contains that program's texts, such as
the menus and the mission briefings, its small font, the line drawings of the cockpit, and its
tables and scripts. None of the game's data files is included, nor the pictures, models and music in
them, and the port does not run without those files.

This project's own code is under the MIT licence ([`LICENSE`](LICENSE)). That licence covers nothing
that belongs to the owners of the original game.

The model of a video card in `tests/vga_adapter.c`, which only the tests use, is derived from
[QEMU](https://www.qemu.org/) by Fabrice Bellard and is under the MIT licence too. The file has the
notice.

If you hold rights in the game and have a concern, please open an issue or contact the maintainer
through GitHub. You will get a prompt answer.
