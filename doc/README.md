# Documentation

The documents are in two directories:

- [`game/`](game) describes how the game of 1990 works: its rules, its picture, its files and its
  use of the machine. The section "In this port" at the end of each document says where the C code
  is, what differs from the original, and how the part is tested.
- [`port/`](port) describes the C program: its design, its memory, its build and its tests.

[`reading-tour.md`](reading-tour.md) connects the two. It gives a reading order for the source: a
flight, a frame, a missile and a mission result. [`../src/README.md`](../src/README.md) describes
the modules and files of the source, and the conventions that they share.
[`../README.md`](../README.md) says how to build and play the game.

## The game

Before and after a flight:

- [`title.md`](game/title.md): the pictures between the start and the main menu.
- [`text-vm.md`](game/text-vm.md): the text script VM, in which all menu text is written.
- [`pilot-log.md`](game/pilot-log.md): the pilot's log file, and the selection, enrolment and
  promotion of a pilot.
- [`debrief.md`](game/debrief.md): the evaluation after a flight, from the reason it ended to the
  score.
- [`zulu-alert.md`](game/zulu-alert.md): the single flight against 23 fighters.
- [`head-to-head.md`](game/head-to-head.md): two players over a serial cable.

In flight:

- [`flight-model.md`](game/flight-model.md): the flight model of the player's aircraft.
- [`combat.md`](game/combat.md): weapons, targets, enemy fighters and damage.
- [`collision.md`](game/collision.md): collision detection, ground contact and flight termination.
- [`cockpit-rendering.md`](game/cockpit-rendering.md): the instruments, and their redrawing on the
  three pages.
- [`mfd-window-blit.md`](game/mfd-window-blit.md): the blitter of the moving map on the right MFD.

The 3-D picture:

- [`static-scene.md`](game/static-scene.md): the loading of a theatre's models and objects.
- [`flight-view.md`](game/flight-view.md): the camera, the horizon and the ground.
- [`geometry-renderer.md`](game/geometry-renderer.md): the drawing of one model.
- [`divide-unwind.md`](game/divide-unwind.md): the handling of projection overflow through the
  divide fault.

Memory, files and devices:

- [`memory.md`](game/memory.md): the segments, and what each phase of the game keeps in them.
- [`resources.md`](game/resources.md): the two data files, their formats and the cache.
- [`display.md`](game/display.md): the three display pages, the palette and the drawing primitives.
- [`irq-input.md`](game/irq-input.md): the timer and the keyboard.
- [`mouse-input.md`](game/mouse-input.md): the six mouse drivers.
- [`joystick-input.md`](game/joystick-input.md): measuring, centring and disabling a joystick.

## The port

Design and memory:

- [`design.md`](port/design.md): the target, the use of memory, the relation to the original, the
  use of assembly, and what each decision costs.
- [`memory-model.md`](port/memory-model.md): the placement of code and data, and the limits.
- [`pointer-kinds.md`](port/pointer-kinds.md): what near, `__based` and `__far` pointers cost, and
  how the compiler treats them.
- [`watcom-inlining.md`](port/watcom-inlining.md): when the compiler inlines a function, and how the
  shipping build decides.
- [`c_style.md`](port/c_style.md): the format and layout of the source.

The machine:

- [`platform.md`](port/platform.md): startup checks on DOS and restoration of the machine state.
- [`ps2-mouse.md`](port/ps2-mouse.md): the port's mouse driver, and the reasons for it.

Running and testing:

- [`command-line.md`](port/command-line.md): the options, and the flights that tests and profiles
  start with them.
- [`dosbox-x.md`](port/dosbox-x.md): the emulator, the debuggers and the sound output.
- [`render-testing.md`](port/render-testing.md): render tests with a model of the video card and
  pictures written as text.

## Names and addresses of the original

The source and the documents name the part of the original that they translate, as in
`cockpit.inc b134`. The addresses are hexadecimal offsets in the code segment of the original
program, `X.EXE`. The names of its modules, such as `cockpit.inc`, and of its procedures come from a
reconstruction of its assembly, which is not published. You need neither to read the source.

Most C functions have the name of the procedure that they translate. Where one has another name, the
line `asm:` above the function gives the original's.

