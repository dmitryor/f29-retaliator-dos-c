# Agent guide

Instructions for coding agents that build this program: F29 Retaliator in C, for
MS-DOS. `README.md` has the options, the keys and the hashes of the game files,
and `doc/port/design.md` explains why the code is as it is.

## Building for a user

The host must be Linux on x86-64, or WSL on Windows. Ask before you install
anything.

1. **Open Watcom 2.** Use exactly the snapshot that `toolchain.lock` names,
   `2026-08-01-Build`. The code nearly fills its 64 KiB segment, so another
   version may fail to link or fail `wmake check`. It needs no installation,
   only unpacking (about 150 MB to download):

   ```bash
   mkdir -p ~/openwatcom
   releases=https://github.com/open-watcom/open-watcom-v2/releases/download
   curl -L $releases/2026-08-01-Build/ow-snapshot.tar.xz | tar -xJ -C ~/openwatcom
   ```

2. **The variables**, in every shell that builds:

   ```bash
   export WATCOM=~/openwatcom
   export PATH="$WATCOM/binl64:$WATCOM/binl:$PATH"
   export INCLUDE="$WATCOM/h"
   ```

3. **Build**, at the top of the repository:

   ```bash
   wmake
   ```

   It prints a command for each file and ends without an error. The program is
   `build/RETALC.EXE`, of about 87 KB. All warnings are errors.

4. **Check it.** The first command needs Python 3, and the second DOSBox-X
   (`dosbox-x` in Debian and Ubuntu). It opens no window and needs no game files:

   ```bash
   wmake check
   wmake smoke
   ```

## Game files

The program needs `RETAL.00` and `RETAL.01` of the DOS version.

- **Ask the user where their copy is.** If they have none, point them to the
  store page in `README.md`. Do not search the web for the files, and do not
  download them.
- Compare their MD5 hashes with those in `README.md`. With other files the
  program may start and then misbehave.
- Do not overwrite or delete an existing `RETAL.LOG`: it has the user's pilots.
- Never commit them, nor pictures or sounds made from them.

## Running it

Copy `build/RETALC.EXE` to the directory with the game files and start it there,
in DOSBox-X or on a PC with DOS. Or run it from the repository, where
`DIRECTORY` has the game files and is not written to:

```bash
RETAL_ORIGINAL=DIRECTORY wmake run
```

This opens a window and waits for keys, so leave it to the user. To test the
title, the menus and a frame of a flight without a window:

```bash
RETAL_ORIGINAL=DIRECTORY wmake smoke-original
```

`doc/port/dosbox-x.md` has the settings for sound and the debuggers.

## Changing the code

- **The original's defects are kept.** Do not correct what looks wrong in the
  rules of the game. The comments name the defects that are known.
- **The many global variables and the missing boundary checks are intentional.**
  Do not replace the globals with parameters or context structures, and do not
  add checks of the game's data. The program would become too large and too
  slow. `README.md`, "Studying the code", has the reasons.
- `int` has 16 bits, and pointers are near, `__based` or `__far`.
  `doc/port/pointer-kinds.md` says which to use.
- `wmake check` fails when fewer than 100 bytes are left in the code segment.
  `wmake flight-size` lists the functions by size.
- Do not change the compiler's options in the `Makefile`.
- Run `python3 tools/format.py` after a change. It needs clang-format 18.1.3.
  `doc/port/c_style.md` has the rest of the style, and `src/README.md` says which
  module does what.
- `CONTRIBUTING.md` says how a change gets into the project.
