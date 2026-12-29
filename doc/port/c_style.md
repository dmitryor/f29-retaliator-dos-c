# C source style

Use the Google C/C++ formatting conventions where they apply to C, with these project-specific
priorities:

1. Recovered original symbol names take precedence over Google naming rules.
2. Exact-width integer semantics, original layouts, and traceability take precedence over cosmetic
   modernization.
3. Compiler-supported newer C syntax is allowed, but the pinned Open Watcom 16-bit compiler must
   accept every target source file.
4. Warnings are errors at maximum warning level.
5. Use explicit packing, pointer kinds, and segment intent where original layout requires them;
   never depend on an unrecorded compiler default. Choose a pointer's kind from where its data
   lives: near in DGROUP, `__based` inside a marked-up region, `__far` only at a region boundary.
   See `doc/port/pointer-kinds.md`.
6. Host-side tools may use the host language's conventional style and do not constrain DOS target
   compatibility.
7. One API header per module, and it is the module's public interface. Every header is
   self-contained. A `.c` includes its own header first, then the headers of the modules it
   uses and only those; include what you use, never rely on a transitive include, and do not
   forward-declare to dodge an include.
8. Prefix line and block comments with `//`. Use `/* ... */` only for annotations embedded inside
   code, such as argument names.
9. Guard every header with `RETAL_<FILE>_H`, its file name upper-cased after the project tag
   (`v_video.h` is `RETAL_V_VIDEO_H`; `retal.h` itself is `RETAL_H`), and close it with
   `#endif  // RETAL_<FILE>_H`. This departs from Google's `<PROJECT>_<PATH>_<FILE>_H_`: `src/`
   is flat and its prefixed names are unique beside `tests/` and the compiler's headers, so the
   path adds nothing.

## Comments

They are for a C programmer who may have played the game and has not read this source.

- `//` for all of them, and `/* */` only inside a line of code.
- Each file starts with `// name: summary.`, and with a paragraph on its model where one is worth
  knowing before reading it.
- Above a function, say first what it is for, in the words of the game: what the player sees, or
  what the caller gets. Then say only what the code cannot, such as units and ranges, what must be
  called first, or what would break.
- Explain a trick at the trick, not above the function.
- Do not repeat what the statements say. No comment is better than one that does.
- Plain, formal sentences.

Some comments are tags. Keep them when you change the code:

| Tag | Meaning |
|---|---|
| `asm: NAME START..END` | the procedure of the original that this was translated from, and its addresses |
| `gap` | a difference from the original that is still to be closed |
| `settled` | a compromise that was accepted, and why |
| `deliberate` | a difference that is wanted, with the decision or the file that has the reason |
| `port-only` | code with no counterpart in the original |

## Layout

1. In a `.c`: the file comment, the module's own header, other includes, constants and types,
   data, then functions. Declarations do not precede the includes.
2. One blank line between top-level items, never two. Related one-line declarations may sit
   together without one. A body has one blank line after its local declarations and none after
   `{` or before `}`.
3. No section banners: a `.c` file is not divided by comment blocks that label its parts. If a
   file needs a map, its opening comment gives one; if it needs dividing, it is two modules. A
   long header may label a group of declarations with a single comment line.
4. Trailing comments in an enumeration or structure align in one column, two or more spaces after
   the code.

`python3 tools/format.py` lays the source out, and `wmake check` fails on a file that it would
change. Do not align by hand what it aligns. It leaves the initializers of arrays, the macros that
make their rows, and `#pragma` lines as they are written, so the rows of a table are yours to lay
out.

## Numbers

The assembly writes nearly every number in hex. Do not carry that over: the radix says what kind of
number it is.

1. **Decimal for a quantity**, which is what somebody would count or measure: a time, a distance, a
   speed, a screen position, a width, a number of things, a chance, a colour, a mission.
2. **Hex for what is made of bits or is an address**: masks and flags, ports and registers, offsets
   and segments, struct offsets, key codes and scancodes, two values packed into one word, class
   codes, and an angle or a fraction whose binary point matters (0x100 is 45 degrees). Tables of
   packed data, palettes and scripts stay in hex too. In a mask 7 and 0x07 are equally good.
3. **A character as a character**: `'\r'`, `' '`, `'a' - 'A'`.
4. **A time in whole seconds as `SECONDS(5)`** (`retal.h`), and any other in ticks, with the length
   in a comment.
5. **Write the sum when it explains the number**: `20 * 20`, `256 - 16`, `128 * 90`.
6. **Name a number** that is used in more than one place for the same reason, that stands for
   something other than its value (`kWaitTimedOut`, `kNoPilotSlot`), or that belongs to the hardware
   or a file format. Use an `enum` constant where it is a plain `int`, and a macro where its width
   or signedness matters.
7. **Leave it where it is** when it is used once and the call or a comment already says what it is:
   the position of a picture in the call that draws it, a tuning value inside the rule it tunes. A
   name such as `kNinetyTwo` or `kTextX3` would only send the reader elsewhere.

A decimal number above 32767 is a 32-bit `long` in Watcom. Write `40000u`, or for a negative number
in an unsigned word `(uint16_t)-7000`.
