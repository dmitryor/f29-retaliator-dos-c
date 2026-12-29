# Near, based, and far pointers

The kind of a pointer follows from **where the data lives**, so the placement of the data is decided
first. The reverse order leads to near copies of segment state, which are the largest single source
of DGROUP pressure in this image.

Three homes, three kinds:

| Home | Kind | Size | Dereference |
|---|---|---:|---|
| DGROUP (near data plus the stack) | `T *` | 2 B | `DS` is already correct; no segment load |
| A manually marked region (Seg2..Seg8) | `T __based(RETAL_SEGn_SEGMENT) *` | 2 B | one segment load, hoistable out of a loop |
| Unknown to the consumer | `T __far *` | 4 B | segment travels in the pointer, reloaded per access |

Near pointers generate the smallest code of the three, and **near code is the binding constraint**,
not near data. The game's code must fit one 65,536-byte segment and nearly fills it, while DGROUP
has room to spare. Headroom therefore argues for whichever kind emits less code (near first,
`__based` second) and against `__far` most of all. `build/RETALC.map` has the present sizes.

Placement is not decided by headroom:

- **Fidelity.** The original's home for a piece of state is the authority, and the port follows it.
- **Capacity.** The bulk does not fit regardless. The entity pool and the geometry region are
  `0xf010` bytes each, and the full `Seg2`..`Seg8` markup is 287,680 bytes against a 64 KB DGROUP.

Re-measure rather than quoting those figures; both move with every build, and which of the two is
tighter has already changed once.

The rest of this document has the evidence: what each kind costs, what the compiler will and will
not accept, and how the conversions actually behave.

## Cost of each kind

Measured with the small-model flags of that time (`wcc -q -bt=dos -2 -wx -we -zq -x -ms -otexan`),
bytes per routine as reported by `wdis`.

| Shape | near | based | far |
|---|---:|---:|---:|
| Linked walk, one live cursor | 20 | 30 | 42 |
| Linked walk, two live cursors | 38 | 50 | 100 |
| Linear array scan, one cursor | 24 | 34 | 30 |
| Store a pointer through a pointer | 8 | 12 | 14 |
| Bytes per stored pointer | 2 | 2 | 4 |

Read the table as three separate facts:

- **Near wins on code size everywhere.** It buys that with the scarcest bytes in the image.
- **Based beats far decisively when pointers are chased** — 50 against 100 with two live cursors —
  and roughly ties on a single linear scan, where it can lose by a few bytes. Two or more live
  cursors is the threshold.
- **A based pointer costs a fixed amount per function that dereferences one**: a segment load, plus
  4 more bytes of write-back if the `__segment` global is mutable. A one-cursor walk is 30 bytes
  against a `const` base and 34 against a mutable one.

## Constraints on `__based`

These are compiler facts, not style preferences.

- **The base must be a plain global.** `__based(g_segs.w2)` and `__based(g_arr[1])` are both
  rejected with `E1154: Variable for __based declaration must be of type __segment or pointer`. A
  descriptor struct or array **cannot** hold the live bases. Declare one `__segment` variable per
  region in `src/m_segments.h`, which is also the original's shape: `data_cseg.inc fc16..fc26`
  stores nine 16-bit segment words at fixed labels, not a table of far pointers.
- **A `const` base saves 4 bytes per dereferencing function**, but C cannot assign it. The
  definitions must then live outside C, in the startup code. Declaring
  `extern const` in a header while defining non-const in one translation unit is a type mismatch
  across units — undefined behavior, and against the project's rule on unrecorded compiler defaults.
- **Offset 0 is a live based address.** Watcom's based sentinel is `_NULLOFF`
  (`(void __based(void) *)~0` in `<malloc.h>`); `_NULLSEG` is segment 0. The User's Guide
  void-based example assigns `scrptr = 0` and reads `B800:0000`. A region origin is
  `SegNFar(0)`.
- **C `if (p)` / `p == 0` is `TEST AX,AX`.** That is a collision with a live object at offset 0, not
  a Watcom ban on the first byte. Do not boolean-test a region base. Original empty handles
  (entity 0; `kSceneEntityPoolStart = 0x1006`) are a data convention of the original layout.
  Linked lists that need a sentinel other than offset 0 use `_NULLOFF`.
- **Tests bind a paragraph, they do not change the pointer kind.** Allocate
  `bytes + kSegmentBindAlignBytes`, `AlignParagraph`, then `BindSegments` (complete snapshot) or
  `BindOneSegment` (one slot). Based offset 0 names that heap. A null snapshot entry stores
  segment 0 and unbinds; skipping the write leaves a stale base with no caller-visible failure.

## Conversion hazards

Watcom's based-to-far conversions are not uniform, and none of this warns at `-wx -we`.

- **Implicit conversion is correct.** Assignment, argument passing, and return emit `mov dx,_g_seg`;
  the base variable is consulted.
- **An explicit cast is silently wrong.** `(Entity __far *)based_pointer` emits `mov dx,ds`, pairing
  the offset with DGROUP instead of the region. Never write this cast. No current source file does;
  keep it that way.
- **The correct explicit form is `MK_FP`.** `(Entity __far *)MK_FP(g_seg3_segment, (uint16_t)p)`
  emits the base load and states which region is meant.
- **Far to based drops the segment unchecked.** `(EntityPtr)(void __based(__self) *)far_pointer`
  keeps the offset and discards the segment with no diagnostic. It is legal only where the region is
  already proven, and each such site needs a comment saying why.

A far parameter that the callee immediately rebases with `FP_SEG`/`FP_OFF` is the signature of a
parameter that should have been based. Fix the declaration, not the call site.

## Based and far pointers in pointer chasing

With based cursors the segment is loop-invariant, so Watcom hoists one `mov es,dx` above the loop
and holds both cursors in `BX` and `SI`:

```text
L$1:  mov ax,es:0x4[bx]
      mov bx,es:[bx]
      sub ax,es:0x4[si]
      mov si,es:[si]
```

With far cursors the two segments are independent data. Watcom cannot prove they are equal, spills
both halves of both pointers to a `BP` frame, and reloads `ES` five times per iteration:

```text
L$4:  mov es,word ptr -0x4[bp]
      mov ax,es:0x6[si]
      mov es,word ptr -0x2[bp]
      sub ax,es:0x6[bx]
      mov es,word ptr -0x4[bp]
```

Size is not speed. A claim that such a change makes the game faster needs a measurement of the time,
not a byte count.

## Changing existing code

Writing new pointer code is settled by the procedure above. Deciding to *change* existing code is a
separate, economic question:

- The change **moves data between homes**: a near array shrinks or leaves DGROUP. **Schedule it.**
  Every real saving so far has come from this.
- The change **only retypes parameters and locals**: **do not schedule a sweep.** Fix it
  opportunistically while editing the function for another reason.

Two conversions that only changed types, measured on a program with 55,021 bytes of code, came to +2
and +4 bytes, which is noise, because neither moved any data. About 11 KB of DGROUP were once
recovered by moving `Entity` records, render scratch, and traversal state into the entity region and
letting the near mirrors go. Most of that was not pointers shrinking from 4 bytes to 2; it was whole
structures changing home, which only becomes affordable once a 2-byte handle can address them.

## Provenance and representation checks

A based pointer is a fidelity claim: it asserts the original held a 16-bit offset for that value.
Cite the structure or procedure that shows it, as `src/s_entity.h` does for `EntityPtr` and
`Entity.draw_fn`. Isolated tests keep that same type: `src/m_segments.h` documents
`AlignParagraph` / `BindSegments`, and `tests/scene_fixture.c` plus `tests/cockpit_test.c` are the
worked examples.

Where representation is the contract, check it on target: `src/s_entity.c` asserts the sizes and the
offsets of the fields at compile time, and `wdis` shows how often a function loads `ES`.
