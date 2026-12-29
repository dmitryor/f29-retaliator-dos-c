# Tools

Programs and files that build, check and start the game. They run on the development machine and are
no part of the game. Each program says at its head what it does.

| File | Used by | Purpose |
|---|---|---|
| `dosbox.py`, `dosbox-x.conf` | `wmake smoke`, `run` and the other targets that start a program | starts DOSBox-X with the pinned configuration ([`../doc/port/dosbox-x.md`](../doc/port/dosbox-x.md)) |
| `check_toolchain.py` | `wmake check` | compares the installed Open Watcom with `../toolchain.lock` |
| `check_single_text.py` | `wmake check` | fails if the game has more than one code segment, or fewer than 100 bytes left in it |
| `check_dos_arena.py` | `wmake check` | checks the regions for bulk data, in the linker's map and in the program |
| `check_no_heap_runtime.py` | `wmake check` | fails if startup code, streams or a heap of the C library are linked |
| `profile_executable_size.py` | `wmake flight-size` | ranks the functions, modules and data in the linker's map by size |
| `format.py` | `wmake format-check` | lays out the C source with clang-format and the style in `../.clang-format`; with `--check` it only names the files that need it |

`format.py` needs clang-format 18.1.3 exactly, which is Ubuntu 24.04's (`pip install
clang-format==18.1.3` elsewhere). Without it, `--check` prints that it was skipped.

The files `*.lnk` are options for Watcom's linker:

| File | Used by | Purpose |
|---|---|---|
| `dos_arena.lnk` | `RETALC.EXE`, the debug build, `FLTPROF.EXE` | the order of the regions, so that no two of them share a segment |
| `dos_entry.lnk` | `RETALC.EXE` | the game's own entry point (`../src/i_start.asm`), and the library with the 32-bit arithmetic |
| `eliminate.lnk` | `RETALC.EXE` | leaves out functions that nothing calls, and lists static functions in the map |
| `statics.lnk` | `FLTPROF.EXE` | lists static functions in the map |

