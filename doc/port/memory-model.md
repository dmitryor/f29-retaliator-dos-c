# Memory model

This document describes the placement of the port's code and data. The original keeps its models,
pictures, objects and maps in seven segments ([`memory.md`](../game/memory.md)), and the port has
the same seven with the same sizes, so that a 16-bit offset means the same thing in both. Everything
else, the stack included, shares the one data segment (DGROUP).

Constraints on new data:

- Nothing is allocated while the game runs. DOS grants all regions when it loads the program.
- A region's content changes with the phase of the game. Look at "Contents by phase" in
  [`memory.md`](../game/memory.md) and at the differences below before putting something in one.
- DGROUP and the code segment are both limited to 64 KiB, and the code is nearly full.
- For the kind of pointer to use, see [`pointer-kinds.md`](pointer-kinds.md).

## Images

The production DOS images use Open Watcom's segmented 16-bit memory models and
loader-marked data regions:

| Image | Code/data model | Bulk storage |
|---|---|---|
| `RETALC.EXE` | small (`-ms`) | Seg2 through Seg8 plus CSCRATCH |
| `FLTPROF.EXE` | medium (`-mm`) | the same loader-marked regions |
| debug and flow-test images | medium | production regions where linked |
| isolated scene/combat/render tests | medium | explicit test-owned segments |

Production source contains no heap-allocation calls. DOS grants all named regions while loading the
MZ image; process termination releases them. The small-model shipping configuration uses the
project's own DOS entry and the `mw_` functions ([`design.md`](design.md)) in place of the library.
The medium-model profiling image retains Watcom startup.

## Loader-marked regions

`src/i_arena.asm` declares uninitialized `FAR_DATA` segments. C reaches them
through `__based(__segname(...))` pointers and inline far-view helpers from
`src/m_segments.h`. The segment value is an MZ relocation consumed by the
loader rather than a mutable DGROUP word.

The regions Seg2 to Seg8 have the original's sizes. An eighth one, CSCRATCH, has 65,536 bytes. It
holds the packed bytes of a resource, and the pilot's log file on its way in.

Seg2 and Seg3 are full 65,536-byte segments. Offset 0 is a live based address
(WalkBlobContainer starts there; cockpit art banks are region bases). Live
entity storage begins at `1006h` because that is the original scene layout
after the splash overlay and area-damage ring, not because based-null is 0.
Watcom's based sentinel is `_NULLOFF` (`~0`).

### Link order

Open Watcom can co-frame consecutive `FAR_DATA` segments whose combined extent
fits within 64 KiB. A based offset does not receive the linker's frame bias,
so every named region must begin at offset zero of a distinct frame.

`tools/dos_arena.lnk` uses this non-co-framing order:

```text
SEG5 SEG2 SEG6 SEG7 SEG3 SEG8 SEG4 CSCRATCH
```

Every adjacent pair exceeds 64 KiB. `tools/check_dos_arena.py` validates both
production maps and executables:

- exact region order and size;
- `FAR_DATA` / `AUTO` classification;
- zero frame offsets and distinct segment frames;
- no arena bytes stored in the executable file;
- sufficient MZ `MINALLOC` coverage through the last region.

The physical order is a linker constraint. Consumers use named segment
relocations and do not derive one region from another.

### Read buffer and cache

CSCRATCH stands for the original's read buffer. Each read starts at its offset 0, where the original
fills the buffer from the end, and overwrites the one before. As in the original, the cache begins
at the paragraph after it and runs to the end of the process's DOS memory block
([`resources.md`](../game/resources.md), "Cache"). The shipping image owns that memory: its `FFFFh`
maxalloc hands it the whole free block and its entry never shrinks it. Images that keep Watcom
startup shrink the block to the arena, so they run without the cache.

## Differences in the contents

Each region holds what it holds in the original, with these exceptions:

| Phase | Contents | Port | Original |
|---|---|---|---|
| all | the stack | DGROUP | `Seg3`, below `0c00h` |
| title | the full-screen pictures and the logo | `SEG2:0000..FEFF` | the read buffer |
| title | the credits | `SEG2:1006`, read in every round | `Seg3:1006`, read once |
| menus | full-screen pictures | `SEG3:0000..7CFF` | the read buffer |

**The credits.** The original reads them (resource 3) before the pages go round, and keeps them in
segment 3 (`0141..0147`). The port decodes them into the title buffer each time they are shown,
because the picture there has been drawn by then and segment 3 needs no place for them. After the
first time they come from the resource cache. This has to change if the title ever runs without the
cache, since each round would then read the disk.

## Pointer representation

Production is the default representation. `src/m_segments.h` names one
`__based` base per region (`RETAL_SEG2_SEGMENT`..`RETAL_SEG8_SEGMENT`,
`RETAL_SCRATCH_SEGMENT`):

- `EntityPtr` is based on `RETAL_SEG3_SEGMENT`;
- `ConstModelDescriptorPtr` and other geometry offsets are based on
  `RETAL_SEG2_SEGMENT`;
- the mission instance stream is Seg3 at `kTheatreInstanceStreamBufferOffset`;
- arena far views are inline based-to-far returns from `m_segments.h`.

Production macros expand to `__segname("SEGn")` / `__segname("CSCRATCH")`.
Isolated tests define `RETAL_TEST_DYNAMIC_SEGMENTS` and bind paragraph-aligned
far allocations into the matching `g_segN_segment` / `g_scratch_segment`
globals. Allocate `bytes + kSegmentBindAlignBytes`, `AlignParagraph` so the
window starts at offset 0, then `BindSegments` (a complete snapshot: a null
entry stores segment 0 and unbinds that slot) or `BindOneSegment` (one slot,
leaving the others). The pointer kind stays `__based` in both builds; only the
segment word changes. Far pointers remain the allocation-site owner
(`SceneFixture` heaps) and APIs that accept an arbitrary segment.

An implicit based-to-far assignment or return uses the named segment. An
explicit based-to-far cast uses `DS` under Open Watcom and is invalid here.
Stored region links remain 16-bit based pointers.

This is an explicit test seam, not a second production mode. The production
build has no arena feature flag.

See [`pointer-kinds.md`](pointer-kinds.md) for the choice of a pointer and what each kind costs.

## DOS process controls

RETALC uses `DosReadCommandLine` instead of Watcom's allocating `argc`/`argv` construction. It reads
the PSP command tail into caller-owned storage, quoted words included;
[`command-line.md`](command-line.md) lists the options. `DosPuts` writes status lines through
DOS handle 1 without initializing the C stdio stream table. Both are declared in `src/i_dos.h` and
implemented in `src/i_dos.c`.

## Size and runtime

`wmake flight-size` reports the current `_TEXT`, retained application and
runtime, and DGROUP figures; no document keeps a copy, because every change
moves them.

The environment and near/far allocator chains are absent. RETALC has no
`initargv`, `initfile`, allocator, stdio stream-table, generic interrupt, or
generic DOS file members. The retained Watcom runtime is limited to:

| Member | Reason |
|---|---|
| `__I4D` / `__U4D` | 32-bit division |
| `__I4M` / `__U4M` | 32-bit multiplication |

The one overlapping move (the Top Gun rows) is a backward row copy, as the
original's, so `memmove` is not linked.

The shipping acceptance limit is the 64 KiB `_TEXT` segment. `wmake check`
enforces it through `tools/check_single_text.py --reserve 100`: one CODE
segment named `_TEXT`, with at least 100 bytes still free. The reserve was
1024 and then 512 while there was room for it; it is now the smallest value
that still fails loudly before a link actually overflows.

## Limits

- The linked stack remains a separate 2,048-byte DGROUP segment.
- `FLTPROF.EXE` is a medium-model diagnostic image with profile-specific
  compilation; it is not the shipping binary.
- `_TEXT` is one 64 KiB segment with a 100-byte reserve, and it is the tightest
  limit. Measure it before and after a change.

## Verification

The source allocates nothing, so this finds no call:

```bash
grep -nE '_fmalloc|_ffree|\b(malloc|calloc|realloc|free) *\(' src/*
```

The regions have their places and sizes:

```bash
python3 tools/check_dos_arena.py build/RETALC.map build/RETALC.EXE
```

No startup code, streams or heap of the library are linked:

```bash
python3 tools/check_no_heap_runtime.py build/RETALC.map
```

The sizes:

```bash
wmake flight-size
```
