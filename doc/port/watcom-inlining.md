# Watcom C inlining

This document describes what decides whether Open Watcom C inlines a function, and how the game uses
it. The rules were read from the source of the pinned compiler (open-watcom-v2 at tag
`2026-08-01-Build`, directory `bld/cc/c`) and checked with small programs. The user's guide
documents only the C++ controls (`#pragma inline_depth`, `#pragma inline_recursion`, `-oi+`); none
of them affects C.

## Inlining rule

1. **Marking.** When a function's definition starts, it is marked inlinable if the `inline` toggle
   is on, or if the function is declared `inline` or `__inline` (`GenFunctionNode`, `cstmt.c`).
   `main` and naked functions are never marked.
2. **Size check.** When the definition ends, and only if the `inline` toggle is on at that moment,
   the mark is removed when the function grew more expression-tree nodes than the inline threshold
   (`cstmt.c`, after the closing brace; nodes are counted in `ExprNode`, `exprtree.c`). Variadic
   functions always lose the mark.
3. **Expansion.** A call is expanded in place when the callee is marked, is not already being
   expanded (no recursion), and fewer than three expansions are nested (`MAX_INLINE_DEPTH` in
   `cops.h`; `IsInLineFunc` in `cgen.c`). Code is generated after the whole module is parsed, so a
   helper defined after its caller inlines too.
4. **One module only.** Expansion copies the callee's statement tree, which exists only for
   functions defined in the module being compiled. A function in another `.c` file is always a
   call, whatever its size or keyword.
5. **Never inlined**, whatever the toggle or keyword: a function containing a string literal
   (`cstring.c`), one whose inline assembly names a local or parameter (`cpragx86.c`), a variadic
   function, one with a `__try` block (`cstmt.c`), `main`, and naked functions.

A `static` function whose every call is expanded is not emitted at all, so forcing a
single-caller function inline leaves no out-of-line copy behind.

The toggle and the threshold are set by:

| source | toggle | threshold |
|---|---|---|
| `-oe=N` | on | `N` (`coptions.c`) |
| `-ox`, which `-otexan` includes | on | 20 (`coptions.c`) |
| `#pragma off (inline)` / `on` / `pop` | as written, from that point in the file | unchanged (`togdef.h`) |

This project's shipping and profiling compiles leave the toggle off (see "The shipping compile"
below), so there exactly the `__inline` functions are inlined. The test images compile with
`-otexan`, toggle on with threshold 20, so there the marks obey the size limit: the same behaviour,
different code.

## Consequences

| | plain `static` | `static __inline` |
|---|---|---|
| toggle on (`-oe`, `-ox`; the test images) | inlined if within the threshold | the same: the keyword changes nothing |
| `-oe=0` | never | never: the check strips the keyword's mark too |
| toggle off when the definition ends (the shipping compile) | never | always, at any size, up to the nesting depth |

Under the toggle, `__inline` has one effect: an unused `static __inline` function draws no W202
("defined but not referenced"), which `-we` would turn into an error. That is why header helpers
such as `m_math.h`'s are `static __inline`.

Measured with the shipping flags on a small helper (a multiply and an add) and one the size of
`v_video.c`'s `CalculateEdgeStep`:

| `-oe` | small helper | `CalculateEdgeStep`-sized helper |
|---|---|---|
| 0, 8 | called | called |
| 22, 40, 60, 80 | inlined | called |
| 90 and up | inlined | inlined |

The plain and `__inline` versions behaved the same on every row.

## Forcing one function inline

In this project's shipping compile the toggle is already off, so declaring a function `__inline`
is all it takes. Where the toggle is on (another project, or a compile with `-oe` or `-ox`), turn
it off for the function's size check and declare the function `__inline`. Two forms:

- **Module-wide.** `#pragma off (inline)` before the module's first function definition. Every
  `__inline` function in the module is then inlined at any size, nothing else is, and the module's
  `-oe` value no longer has any effect. The functions that `-oe` inlined before need `__inline`
  if they should stay inline, so re-measure size and speed after the switch.
- **One function in a module that keeps `-oe`.** Wrap that definition alone, with a declaration
  on each side:

```c
static uint32_t CalculateEdgeStep(int16_t delta_x, uint16_t delta_y);
#pragma off (inline)
static __inline uint32_t CalculateEdgeStep(int16_t delta_x, uint16_t delta_y) {
  ...
}
static const PlanarPoint *StepEdge(EdgeState *edge, int16_t y, int8_t direction);
#pragma pop (inline)
```

The declarations matter because the parser reads one token ahead. The size check at a function's
end runs after the token following its closing brace has been read, and a `#pragma` met on the
way is applied first. A pragma placed straight after one function's `}` therefore governs that
function, not the next one. Without the buffers, the pair above would switch off the check for
the function before `CalculateEdgeStep` and switch it back on for `CalculateEdgeStep` itself:
exactly the wrong way round, and silently.

Inlining a helper is a code-generation choice: the function keeps its own definition and its
`asm:` tag, so the source still mirrors the original's procedures.

## The shipping compile

The game is compiled with `-otbmilran`, which is `-otexan` without its inlining. In every module
exactly the functions declared `__inline` are inlined, and a header's `static __inline` helper is
inlined at every call in every module that includes it.

The marks were chosen by measurement, module by module. One function at a time was marked or
unmarked, and the change was kept only if `_TEXT` became smaller. A few functions are marked for
speed: `StepEdge` and `CalculateEdgeStep` in `src/v_video.c`, `NearDepth24` in `src/r_render3d.c`,
and `AtanProbe` in `src/m_math.c`.

- **Forcing pays where it removes the passing of arguments or lets constants fold.** Each call of
  `StepEdge` passes a constant direction, and each copy then needs only one of the two cases.
- **It can cost more than the call where the caller has no free registers.** The values of the
  inlined function then go to the stack.
- **A large helper in a header costs bytes in every module that calls it.** `ReverseFourBytes`,
  which only `src/resource.c` uses, is a plain `static` function there for that reason.

After a change to a function, compare `_TEXT` in `build/RETALC.map` with and without its mark.

## Across modules

Nothing inlines across modules: a function defined in another `.c` file is always a call. A
header's `static __inline` function is compiled in every module that includes it, and with the
shipping compile's toggle off it is inlined at every call there.

With the toggle off, the default is a `static __inline` function. A helper stays a macro only
where a function can't express it (a field name as an argument, a constant expression for a
static initializer) or where the function form measured larger or slower. Each such macro says
which, with its measurement, in its own comment. `inline` and `__inline` are the same to the
compiler; `inline` is a keyword only in C99 mode or with Watcom's extensions on (the default),
and either makes the function static (`ctype.c`, `cscan.c`, `cdecl2.c`). The code uses
`static __inline`.
