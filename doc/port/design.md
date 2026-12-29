# Design decisions

This document describes the decisions that shape the port, with the reasons and the costs of each.
They concern the target machine, the use of memory, the relation to the original program, and the
boundary between C and assembly. Sizes are those of `build/RETALC.EXE` when this was written;
`build/RETALC.map` has the present ones.

A comment such as `D018` in the source names one of the decisions listed in
[the last section](#decision-numbers-in-the-source).

## Summary

| Decision | Main reason |
|---|---|
| A real-mode DOS program for a 286 | 16-bit arithmetic and segments as in the original; an 8086 is too slow |
| One code segment and one data segment, 64 KiB each at most | near calls and near data are the smallest and fastest forms |
| Bulk data in fixed regions with the original's sizes | a 16-bit offset has the same meaning as in the original |
| Fidelity before performance | the port is meant to be the same game, and a readable account of it |
| Open Watcom without its startup code, heap and stdio | the code segment has no room for them |
| The stack is in the data segment, not among the game objects | the small model expects it, and the alternative saved little |
| `__based` pointers into the regions, `__far` ones only at boundaries | near pointers cannot reach the regions; based ones take two bytes instead of four, and one segment load in a loop |
| Assembly for hardware, interrupts and a few leaf routines only | the C is the specification, and what the tests run |

## Target machine: a 286 with DOS 3.3 and a VGA

The program is a 16-bit real-mode DOS executable for DOS 3.3 or later, compiled with the 286's
instructions (`-2`).

**Real mode, not a 386 with a flat address space.** A flat 32-bit port would remove most of the
constraints in this document, and it would also remove what makes the program interesting: how a
3-D world fits into 64 KiB segments and 16-bit arithmetic. The original's records hold 16-bit
offsets, its arithmetic wraps at 16 bits, and both are part of its behaviour. They carry over
directly only if `int` and pointers stay 16 bits wide.

**286, not 8086.** A build for the 8086 is possible but impractical, because the game is not fast
enough on that class of machine. The code would still fit its segment: compiled for the 8086 it is
about 1 KB larger, and a few assembly helpers that use instructions of the 286 would have to be
rewritten. The original, in hand-written assembly, does run on an 8088. For the port, the 286 is
therefore the lowest target, and the compiler uses the instructions that it added: shifts by a
constant, `imul` and `push` with a constant, `enter` and `leave`.

**VGA only.** The original also supports the EGA, the Tandy 1000 and the PCjr. A flight in the port
needs a VGA; the title and the menus also run on an EGA. The other adapters need separate drawing
routines, nearly 3 KB of the original's code, and colour tables of their own.

**A pinned compiler.** The code segment is nearly full, so a different version of the compiler can
make the program too large. `toolchain.lock` names the exact release of Open Watcom, and
`wmake check` verifies it. All warnings are errors.

## One code segment and one data segment

The program uses the small memory model (`-ms`). All code is in one segment, `_TEXT`, and all
ordinary data in another, `DGROUP`.

| Segment | Contents | Used | Free |
|---|---|---:|---:|
| `_TEXT` | the game's code (61,454 bytes) and the compiler's 32-bit multiply and divide (230) | 61,684 | 3,852 |
| `DGROUP` | constants, tables, texts, variables, and the 2,048-byte stack | 37,468 | 28,068 |

The original has the same constraint: its code and most of its tables share one 64 KiB segment.

**Reasons.** In the small model a call takes three bytes and stays in the segment. In the medium and
the large model it takes five, loads `CS`, and pushes four bytes instead of two. A near data pointer
fits one register and needs no segment. With larger models the program would be considerably larger
and slower, and every data pointer would be four bytes long, which would change the layout of the
original's records.

**Consequences:**

- **Code size is the scarcest resource.** `wmake check` fails when fewer than 100 bytes of `_TEXT`
  are free. This is one reason why functions share global state in place of parameters, as the
  original's do, and why there are few checks.
- **The compiler inlines only what is marked.** Its automatic inlining is off, and a function is
  expanded only if it is declared `__inline`. The marks were chosen by measurement: most of them
  because the program becomes smaller, a few because an inner loop becomes faster
  ([`watcom-inlining.md`](watcom-inlining.md)).
- **The linker removes unused code** (`tools/eliminate.lnk`), so each DOS or BIOS call of the
  runtime is a file of its own.
- **Tests and debug builds use the medium model**, because a test with its support code, or a
  build without optimization, does not fit one segment. The source is the same for both.

## Regions for bulk data

The models, pictures, maps, sound driver and game objects need 281 KiB, which no data segment can
hold. They are in seven regions, `Seg2` to `Seg8`, and one more region is used for reading files.
[`memory.md`](../game/memory.md) lists their contents in each phase of the game.

- **The regions have the original's sizes and offsets.** Many of its tables, its data files and even
  the packets of its two-player link contain offsets into them. With the same layout these numbers
  can be used as they are.
- **DOS allocates them with the program.** They are declared as uninitialized segments of the
  executable (`src/i_arena.asm`), so their addresses are fixed up by the loader, and they take no
  space in the file. There is no heap, no allocation during the game, and nothing that can fail
  after the start.
- **A region is reused from phase to phase.** The same memory holds title pictures, then the menu's
  background, then the models of a flight, as in the original.

## Fidelity before performance

The port is to behave exactly as the original does: the rules, the flight model, the sequence of
random numbers, the record layouts, the pixels, and the defects. It is not to have the same
instructions, addresses or cycle counts.

When fidelity and speed are in direct conflict, fidelity takes precedence. In practice this means:

- **The original's procedures are kept.** A C function translates one procedure under its recovered
  name, and calls the others in the original's order. Merging or reordering steps could save time,
  but all of the game shares one random number generator, so one additional or missing call changes
  everything after it.
- **Arithmetic keeps its width and its rounding.** Sums wrap at 16 bits, products lose their low
  word and divisions truncate where they do in the original. More precise arithmetic would move
  pixels and change the flight. There is no floating-point arithmetic.
- **Defects are kept**, including those that a player would notice. The comments describe them.
- **An optimization is accepted only if the result is identical.** Drawing can be reorganized if the
  same pixels appear, and a calculation if every result is the same for every input.
- **The original's own speed measures are kept**: levels of detail, search trees that skip distant
  objects, instruments that are redrawn only when they change, and three display pages. They decide
  what is on the screen, so they are part of its behaviour. One is left out on purpose: the original
  slows down the refresh of the PC's memory to gain a few percent, which can corrupt memory on a
  real machine and stays in effect after the game ends.

Two structural liberties are permitted. Self-modifying code becomes variables, and three procedures
that mix rules with drawing are each split into two functions, so that the simulation does not
depend on the instruments.

## A subset of the C runtime

Open Watcom's startup code prepares arguments, an environment, a heap, streams and exit handlers.
The game needs none of them. An empty program with that startup code has 1,013 bytes of code, and
one that also reads its arguments, allocates memory and calls `printf` has 8,352, more than the
code segment has left. The program therefore links almost nothing of the library:

| Part | Replacement |
|---|---|
| startup and exit | `src/i_start.asm`: sets the segments and the stack, clears the variables, calls `main`, and ends the program with its result |
| file access, interrupt vectors, critical errors, BIOS video calls | the `mw_` ("miniwatcom") functions, each a thin assembly function for one DOS or BIOS service |
| `argc`, `argv` | `DosReadCommandLine`, which reads the command line where DOS leaves it |
| `printf` | `DosPuts`, for a few messages without numbers |
| heap | none; see "Regions for bulk data" |
| 32-bit multiplication and division | the library's own, 230 bytes, the only library code in the program |

`tools/check_no_heap_runtime.py` fails if a change brings in the startup code, streams or a heap,
which a single call of a library function can do. The tests do link the ordinary startup code and
`printf`.

## The stack and the game objects

The original keeps its stack at the start of the segment that holds the game objects, so `SS`
selects that segment all the time. The 8086 uses `SS` for every address that is formed with `BP`,
and the original loads `BP` with the offset of an object. An instruction such as
`mov ax, [bp+10h]` then reads a field of the object directly. The access needs no segment load and
no segment prefix, while `DS` and `ES` stay free for the models and the screen.

**Open Watcom cannot generate this form.** It takes `BP` for its own stack frames and never assigns
it to a pointer of the program.

**It can address objects through `SS` in another way**, with the stack in the objects' segment,
pointers based on that segment, and the option `-zu`, which says that `SS` and `DS` differ. The
object's offset is then in `BX`, `SI` or `DI`, and every access has a segment prefix of one byte.
The pointers to local variables pay for it: in the small model they are near and used through `DS`,
and with `-zu` they become far ones.

A prototype of this was built and measured. It saved 404 bytes. In exchange about 190 places that
use the address of a local variable had to be written differently, and a mistake in one of them
would reach the wrong segment. The design was rejected.

The port therefore keeps the stack in `DGROUP` and addresses objects through `ES`. The cost is one
load of `ES` in each function that touches an object, and again after a call that may have changed
`ES`. When this was measured, there were 159 such places with 795 bytes of code.

## Near, based and far pointers

The home of the data decides the kind of its pointers:

| Data | Pointer | Size | Access |
|---|---|---:|---|
| in `DGROUP`: tables, texts, variables, locals | near | 2 bytes | through `DS`, no segment load |
| in a known region: objects, models, maps, sprites | `__based` | 2 bytes | one load of `ES`, which the compiler can move out of a loop |
| in a segment known only at run time: display pages, file buffers | `__far` | 4 bytes | `ES` is loaded again at nearly every access |

The regions are outside `DGROUP`, so only based and far pointers can reach them, whichever segment
register is used. A based pointer is stored as a 16-bit offset, and the segment belongs to its type.
So links between objects take two bytes, the records have the original's layout, and the compiler
knows that two such pointers share a segment. A loop that follows a chain with two far pointers took
100 bytes of code, and the same loop with based pointers 50. [`pointer-kinds.md`](pointer-kinds.md)
has the measurements and the traps. The most important of these is that an explicit cast from a
based pointer to a far one takes the wrong segment without a warning.

## Boundary between C and assembly

Assembly is used where C cannot express the operation, or where the measured cost of C is
unacceptable:

| Assembly | Reason |
|---|---|
| program entry, DOS and BIOS calls, the mouse handler's entry | register conventions |
| the divide fault, and the three entries of the model renderer | the handler abandons a model by restoring a saved stack pointer ([`divide-unwind.md`](../game/divide-unwind.md)) |
| one-instruction helpers in `src/m_math.h`: shifts, `imul`, `idiv` | C cannot name the high word of a product or a division of 32 by 16 bits |
| a 32-bit shift by eight in four instructions | the compiler makes a loop of it; a C version exists for comparison |
| the latch reads and the inner loop of the map in `src/i_video.c` | the compiler removes a read whose value is unused, and runs out of segment registers ([`mfd-window-blit.md`](../game/mfd-window-blit.md)) |

Everything else is C. A drawing routine that needs assembly for speed is written in C first and
hands only its innermost loop to assembly. The C version of that loop remains in the source.
`wmake DISPLAY_PRIMITIVES=c` builds the program with it, and the tests run it on a model of the
video card.

## The original's data and its errors

- **Data is trusted.** Offsets, counts and indexes from the game's files are used unchecked, as in
  the original. Checks would take code space and time in the inner loops, and the files never
  change.
- **State is global.** The original keeps its state at fixed addresses, and so does the port, in one
  structure or a few variables for each module. Passing it as parameters would cost code at every
  call.
- **A file that cannot be read has no error code.** As in the original, a handler shows a request
  for the disk and the read is tried again.
- **A division that overflows is not prevented.** The processor's fault ends the drawing of that
  model, which is how the original handles points too close to the eye.

## Source layout

`src/` is one directory. The prefix of a file name gives its module, as in the sources of DOOM: `s_`
for the simulation, `r_` for 3-D rendering, `i_` for the machine.
[`../src/README.md`](../../src/README.md) describes the modules and says what each may contain.

Comments of the form `// asm: Name 5571..571e` name the procedure of the original, with its address
range, that a function translates. A tag such as `deliberate` marks an intended difference at the
place where it occurs.

## Omissions and differences

| Subject | Original | Port |
|---|---|---|
| video cards | VGA, EGA, Tandy 1000, PCjr | VGA; EGA for the title and the menus |
| mice | serial, InPort, bus, PS/2, Amstrad | PS/2 |
| DOS | 2.0 or later | 3.3 or later |
| place of the game's files | `\RETAL` on the current drive | any directory |
| pilot log | code appended to the file is run | additional bytes are ignored and kept |
| too little memory for the cache of files | the program ends | it runs without the cache |
| memory refresh | slowed down | unchanged |
| speed limits of an enemy fighter in an attack | read from the wrong address, so they vary with its position in memory | the same limits for all fighters |

The documents on each subject describe smaller differences.

## Decision numbers in the source

| Number | Decision |
|---|---|
| D002 | A 286 and DOS 3.3 or later |
| D003 | The behaviour of the original is reproduced, defects included, but not its instructions or timing |
| D009 | Pictures are compared with the original by eye |
| D014 | Of the mice, only the PS/2 mouse is supported |
| D015 | An option that changes the game, such as `/N`, exists only on the command line and is off by default |
| D016 | The stack stays in the data segment |
| D017 | A fast drawing routine is C around the smallest possible assembly loop |
| D018 | A flight needs a VGA |
| D019 | A file that cannot be read leads to the original's error handler and not to an error code |
| D021 | One 32-bit shift is an exception to the rule that arithmetic is written in C |
| D022 | Three procedures are each split into rules and drawing: landing, ejection and the panel's messages |
| D023 | `src/` is one directory, and prefixes name the modules |
| D024 | The game's files may be in any directory |
| D025 | The rate of the memory refresh is not changed |
