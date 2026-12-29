# DOS startup and restoration

At startup the program checks the version of DOS, detects the video card, and saves the machine
state that it is about to change. At exit it restores that state. The code is `src/i_dos.c`, which
also has the program's other calls to DOS and the BIOS. The original is `system.inc`.

Constraint: every exit path of the program goes through `PlatformRestore`, also after a failed
start. The interrupt vectors have their own owner ([`irq-input.md`](../game/irq-input.md)); this
file has the video mode and the two interrupt masks.

## Captured state and lifecycle

`PlatformInitialize` queries DOS with INT 21h/AH=30h, then captures:

- BIOS data area `0040:0049`, the current video mode;
- the slave PIC interrupt mask at port `0xa1`;
- the master PIC interrupt mask at port `0x21`.

The port needs DOS 3.30 or later (D002); the original accepts 2.0. The exit status is 3 for an older
DOS and 1 for no usable video card, as in the original. `main` calls `PlatformRestore` whatever the
result was. Restoration sets the captured BIOS video mode with INT 10h/AH=00h, then writes the
master and slave PIC masks in original order. A successful run checks the restored values before
printing:

```text
retal-c platform ready; startup state restored
```

## Procedures of the original

The implementation was translated from these procedures and checked against the
same addresses in the original `X.EXE`:

| Behaviour | Procedure |
|---|---|
| DOS query and startup-state capture | `system.inc`, `InitHardware`, `d552..d58b` |
| Restore video and PIC masks | `system.inc`, `RestoreVideoModeAndTerminate`, `d5a1..d5b7` |
| VGA DCC and EGA fallback | `system.inc`, `DetectVideoHW`, `d5ca..d604` |
| DCC translation and table | `system.inc`, `TranslateHwidToVideoMode` and `HwidToModeTable`, `d646..d65f` |
| Unsupported-video branch | `main.inc`, `Main`, `0023..002c` |

`TranslateHwidToVideoMode` returns a 16-bit value deliberately. The original performs `CBW` before
clearing the table entry's high bit in `AL`; flagged entries therefore retain `0xff` in the high
byte. The VGA path compares only the translated low bytes and keeps the primary DCC result on a
tie.

## Tests

`wmake smoke` runs `RETALC.EXE` under the pinned DOSBox-X 286/1 MiB profile.
The real DOS hardware shim takes the supported VGA path, restores captured
state, prints the platform marker, and exits with DOS `ERRORLEVEL 0`.

No test covers an unsupported DOS version or video card.

## Differences from the original

The port saves the state of the machine even when it then refuses the DOS version, so that it can
restore it. The original on a DOS before 2 saves nothing, and would write zeros to the interrupt
masks. The other differences are tagged in `src/i_dos.c`: no search for a Tandy card, no change to
the memory refresh timer (D025), no check for enough memory (`d55f`), and the program does not
overwrite its own code when it quits (`d5bc..d5c4`).

No run has yet compared the C process's interrupt/port trace directly with the original executable
on the same emulated machine. The table bytes and translated control flow were checked against the
original executable image.
