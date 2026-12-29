# DOSBox-X

The tests and the `run` targets start the game in DOSBox-X, an emulator of a PC. The repository has
only the versions that are known to work, the configuration, and the launcher `tools/dosbox.py`.

## Pinned installation

`emulator.lock` names two versions: 2025.02.01, the package of Debian 13, and 2024.03.01, the
package of Ubuntu 24.04. On either system:

```bash
sudo apt-get install dosbox-x
```

The launcher takes the program that the variable `DOSBOX_X` names. Without it, it looks for
`../dosbox-x/dosbox-x` beside the repository and then on `PATH`. It checks the version before every
run. Another version may work, but has to be added to `emulator.lock` first.

The other configurable paths are:

- `WATCOM`: the pinned Open Watcom 2 installation, required by builds and source debugging.
- `RETAL_ORIGINAL`: the directory with the files of your copy of the game, `../retal-original`
  without it.

## Mount layout

Interactive modes mount the repository as `C:`. When the original installation exists, it is
mounted read-only as `R:`. Source-debug mode also mounts `WATCOM` read-only as `W:`. The smoke
mode mounts only an isolated temporary directory containing the target and test executables.

## Build and run

Build and launch the normal executable:

```bash
wmake run
```

This uses the shared 286, 1 MiB, no-sound profile in `tools/dosbox-x.conf`. DOSBox-X remains open
at the DOS prompt after the platform probe restores startup state and exits, so output can be
inspected. Type `EXIT` or use the DOSBox-X exit shortcut to close it.

## Source-level debugging

Build the `-d2` image and launch Open Watcom's DOS character debugger:

```bash
wmake debugger
```

`tests/check_debug_info.py` proves that the executable contains source lines, types, locals, the
`main` symbol, and the medium-model marker. The launcher starts from `C:\SRC`, allowing the
debugger to resolve `a_main.c`, and loads `C:\BUILD\DEBUG\RETALC.EXE`.

The debugger session deliberately overrides only the emulator profile to a 386 with 4 MiB.
`WD.EXE` is a DOS/16M protected-mode program and cannot start on an emulated 286. The game image
is still compiled with `-2 -mm -bt=dos` and remains a 16-bit real-mode 286 target.

To demonstrate the initial source breakpoint:

1. Choose **File → Command** in the Open Watcom debugger.
2. Enter `break main`.
3. Choose **Run → Go** (the Turbo-emulation accelerator is `F9`).
4. Confirm that execution stops in `main` in `src/a_main.c`.

For raw segments, interrupts, I/O, and instruction breakpoints, launch DOSBox-X's integrated
machine debugger:

```bash
wmake machine-debugger
```

This uses the normal 286/1 MiB profile and starts DOSBox-X with `-break-start`. Availability of
the integrated debugger depends on how DOSBox-X was built.

## Deterministic smoke test

```bash
wmake smoke
```

The launcher uses DOSBox-X's silent mode and the normal 286/1 MiB profile. It
copies the target and the focused conformance executables into a temporary
drive, records DOS `ERRORLEVEL`, exits without GUI interaction, and checks
each test's last message on the host. Silent runs force SDL dummy video/audio, use
`cycles=max` so the suite finishes in a few seconds, and kill the emulator after
15 seconds (`RETAL_DOSBOX_TIMEOUT` overrides).

```text
DOSBox-X smoke: 'retal-c platform ready; startup state restored'; ...; 'retal-c video smoke passed'; DOS ERRORLEVEL 0
```

The target marker is emitted only after the machine was set up and put back. The other executables
check single parts of the game. See [tests/README.md](../../tests/README.md). Source-debugger
navigation and the DOSBox-X integrated debugger remain interactive checks.

The real VGA test writes one two-group assembly-derived vector and reads back
the eight exact plane bytes. It does not record C-rendered framebuffer hashes.
The registers of an EGA cannot be read back, so there the test checks only the drawn bytes.
`wmake smoke-original` runs it, with the title, the menus and one frame of a flight, which need the
original's files. To run it alone:

```bash
wmake video-smoke-ega
```

For the held interactive test card on each supported profile:

```bash
wmake video-run
wmake video-run-ega
```

Press a key to restore the startup mode and return to DOS. See [display.md](../game/display.md).

## Boot/title path

With the original's files in place, run:

```bash
wmake title-run
```

The command mounts original files read-only and uses real timer and keyboard
IRQs for the wait/skip branches. Watching it is a manual check. See
[title.md](../game/title.md).

## Sound output

The shared profile is silent (`nosound=true`, `sbtype=none`), so every test exercises the
sound driver's silent device only. The driver is the original's resource 0Fh, read from the
installation at startup; it probes for itself, so listening is a matter of giving the emulator a
device. It tries an MPU-401 (MT-32) first, then an AdLib, then settles on silence. The in-flight
effects always come from the PC speaker, whatever the music device.

AdLib music (the MPU-401 has to be off, or it wins the probe):

```bash
dosbox-x -defaultconf -conf tools/dosbox-x.conf \
  -set "mixer nosound=false" -set "sblaster sbtype=sb16" \
  -set "sblaster oplmode=opl2" -set "midi mpu401=none" \
  -c "mount c ." -c "mount r $RETAL_ORIGINAL -ro" -c "c:" \
  -c "build\\RETALC.EXE R:"
```

MT-32 music needs the user's own MT-32 control and PCM ROMs:

```bash
  -set "midi mpu401=intelligent" -set "midi mididevice=mt32" \
  -set "midi mt32.romdir=/path/to/mt32-roms"
```

in place of the AdLib settings. General MIDI synthesizers play the MT-32 arrangement with the
wrong instruments.
