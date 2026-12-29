# PS/2 mouse driver

The original has six mouse drivers ([`mouse-input.md`](../game/mouse-input.md)). The port has one,
for the PS/2 mouse, in `src/i_irq.c` and `src/i_mouse.asm`. This document describes the parts of it,
the reasons for the choice, and what DOSBox-X supports.

Constraint: the BIOS calls the handler with no data segment and expects every register back. That is
why its entry is assembly.

## Parts

- **The PS/2 driver** (`i_irq.c`, `i_mouse.asm`), installed by `IrqServicesInitialize` and removed
  by `IrqServicesShutdown`; see "Implementation".
- **The accumulators:** `MouseX` and `MouseY` in `InputState`, next to `MouseButtonState`.
- **The mouse branch of `ReadFlightControls`** in `s_player.c`, with the previous samples in
  `FlightControlState`.
- **`ResetControlInputHistory`** (`a_fly.c`) copies the samples, after a pause and at flight start,
  as `fly.inc` ef0f does.
- **Buttons:** the edge loop and Alt rebinding in `a_fly.c` `HandleFlightInput`, and the button
  returns in the menu and pause waits, read the PS/2 bits like any other driver's.
- **Not ported:**
  - the serial, InPort and Logitech bus drivers;
  - the Amstrad probe. `i_input.c` `KeyboardHandleScanCode` still sets and clears the 7Dh/7Eh button
    bits unconditionally, without the port-78h probe (`doc/game/irq-input.md`).
- **Head-to-head:** the page's `RemoveInputDrivers 18h` and `InstallInputDrivers 18h/10h/08h` name
  only serial drivers, so the port has nothing to do there (`f_comms.c`).

## Choice of PS/2

- **It works with the emulator as the project runs it.** No config change is needed, and every
  install gate and BIOS call is shown to pass. Serial would need a config change, and InPort,
  Logitech bus and Amstrad can't be exercised at all.
- **It has the smallest footprint:**
  - 152 bytes of original code, plus the 15-byte `CheckBiosIsAt`;
  - serial is 458 bytes and InPort 316, before the IRQ helpers.

  This matters because the shipping `_TEXT` has little room left ([`design.md`](design.md)).
- **It has the least hardware risk.** There is no IRQ search, PIC mask, vector swap, EOI or
  self-modifying decode state. The BIOS owns the port and the interrupt.
- **It sits behind the same interface.** The accumulators, `InstalledDrivers` and the install/remove
  walk are shared, so adding serial later means adding table entries and nothing else changes.

## Implementation

**Install and remove.** `InstallInputDrivers` and `RemoveInputDrivers` keep the original's mask
arithmetic on `InstalledDrivers`. Only the 01h entry has routines.

- `InstallPs2Mouse` runs after the vectors, with interrupts on, and before the keyboard commands
  (`main.inc` 004e..0054).
- It reads the model byte inline, which is `CheckBiosIsAt`'s one ported use.
- It sets the driver bit before the calls, and stops at the first BIOS call that returns CF.
- The handler row passes ES:BX as a far pointer. The original's ES = CS is right only when the entry
  shares the caller's code segment, which the medium-model test and debug images don't.
- Removal runs at `IrqServicesShutdown`, before the vectors are restored (`main.inc` 0218).

**The handler.** The BIOS far-calls it with the packet on the stack, gives it no DS, and relies on
it to preserve every register. The original saves the AX, DX, DS and BP it uses.

- `i_mouse.asm` (`Ps2MouseEntry`) is the far entry. It saves AX, BX, CX, DX, ES and DS, loads
  DGROUP, and passes status, dx and dy in AL, DL and BL.
- `i_irq.c` `HandlePs2MouseEvent` is the decode:
  - it sign-extends dx and dy from status bits 4 and 5;
  - it adds both to the accumulators;
  - it keeps the last buttons, and on a change sets left in bit 1 and right in bit 0.

**Why not C alone.** Both designs were built over the same driver before choosing. The C-only
handler can't keep every register with the pinned Watcom:

- `__loadds` loads DGROUP into AX before its prologue saves AX.
- `#pragma aux ... modify exact []` alone doesn't save AX, SI or ES.
- `__saveregs` saves every register except the return register. A `#pragma aux` `value [...]` can
  move that role to another register, but the body then uses that register unsaved. With
  `value [bp]`, the epilogue also drops the frame's `pop bp`, so the handler returns through the
  wrong slot.

The best C-only form was `__saveregs` with DGROUP held in a code-segment word and reached through a
`__based` pointer. It changes AX and costs 144 bytes, against 109 for the shim and its body. The
shipping `_TEXT` came out 48 bytes larger.

**Checks:**

- **Synthetic call,** with a program that was not kept. An assembly helper far-called each entry the
  way the BIOS does, with a known packet and a marker in every register, and with DS and ES set to
  other segments.
  - The shim returned every register unchanged. The C-only form changed AX, and its `value [bp]`
    variant crashed.
  - Both added −2 to X and 5 to Y for status 11h, dx FEh, dy 05h, and set bit 1.
- **Under `wmake smoke`,** the IRQ smoke test installs and removes the driver on DOSBox-X's BIOS
  pointing device.
- **`irq_smoke`** calls `Ps2MouseEntry` the way the BIOS does, with four packets. This checks the
  status-bit signs (including a byte of 80h or more with its sign bit clear), the button rotation
  and the unchanged-buttons case against `HandlePs2MouseEvent` 2974..29b3.
- **`player_test` `CheckMouseControls`** is instruction-derived from `flight.inc` 5571..55a5 and
  56f9..571d. It covers:
  - the doubled deltas, their precedence over a held key, and the stall zeroing;
  - the pitch-rate divide. The mouse is the first input that can overflow it: 256 counts in a
    two-tick frame already do (upward; downward the first is 257), and the unwind of
    `DivideOverflowHandler` to 570d then saturates by sign.
- **Not observed:** a packet from the movement of a real mouse. The tests run without a window, so
  they cannot supply one. Moving the mouse during `wmake flight-run` on a desktop is the remaining
  manual check.

## Driver support in the pinned DOSBox-X

The emulator is DOSBox-X 2025.02.01 (`emulator.lock`), run with `tools/dosbox-x.conf`:
`machine=svga_s3`, `cputype=286`, `memsize=1`, and no mouse settings. The defaults below come from
its `config -all` dump.

| Driver | DOSBox-X support | Default in our config |
|---|---|---|
| Serial | `serialmouse` device on `serial1..9` | **No**: `serial1=dummy`. You would need `serial1=serialmouse` |
| InPort | Not emulated. The only bus mouse option is `pc-98 bus mouse`, for PC-98 machines | — |
| Logitech bus | Not emulated | — |
| PS/2 | `aux=true`, `auxdevice=intellimouse`, and `biosps2=true` (INT 15h C2h services) | **Yes** |
| Amstrad | `machine=amstrad` is a CGA-class machine, which D018 (VGA only) rules out; no sign of the port 78h/7Ah counters | — |

**PS/2 probe.** A small COM file, which was not kept, ran under `tools/dosbox-x.conf`. It repeated
`InstallPs2Mouse`'s checks and its call list, then disabled the device again.

- The model byte was FCh, so `CheckBiosIsAt` passes.
- The DOS version was 5.
- INT 11h returned AL = 67h, so bit 2 (pointing device) is set.
- All five C2h calls returned CF clear with AH = 0.

The run was headless, so the mouse didn't move and the handler was never called. **A packet reaching
the handler has not been observed yet.**

DOSBox-X has an `int15 mouse callback does not preserve registers` workaround, off by default. So
the emulator, like a real BIOS, relies on the handler preserving the registers it uses, as the
original's handler does.

**Not tried:**

- the serial driver under `serial1=serialmouse`;
- whether the default `dummy` COM1 passes the UART check. If it does, the original would install its
  serial ISR on IRQ4 there, and it would get no packets.

INT 33h is irrelevant here: the original never calls it.
