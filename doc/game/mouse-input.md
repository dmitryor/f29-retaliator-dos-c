# Mouse input

This document describes mouse input. In flight, a sideways movement rolls the aircraft, and an up or
down movement pitches it. There is no pointer on the screen. In the menus and during a pause a
button counts as a key. The game has six mouse drivers, in `io_drivers.inc`.

## Constraints

- Every driver only adds to `MouseX` and `MouseY` and sets bits of `MouseButtonState`. Nothing else
  knows which mouse there is, so another driver can be added without touching the flight.
- `ReadFlightControls` works from the change since the last frame. After a menu or a pause the last
  position must be set anew (`ResetControlInputHistory`), or the aircraft jumps.
- The BIOS calls the PS/2 handler with no data segment and expects every register back.
- The mouse comes before the joystick, and that before the keys.

## Common driver behaviour

- **`InstalledDrivers` (25a9)** has one bit per driver:
  - 10h: serial on COM1;
  - 08h: serial on COM2;
  - 04h: InPort;
  - 02h: Logitech bus;
  - 01h: PS/2;
  - 20h: Amstrad.

  The two serial bits are also those ports' IRQ bits: IRQ4 for COM1 and IRQ3 for COM2.
- **`InstallInputDrivers` (29e0) and `RemoveInputDrivers` (29c0)** take a mask of these bits. They
  share the `CallDriverRoutines` walk, which goes from bit 7 down through
  `DriverInstallTable`/`DriverRemoveTable`. Bits 80h, 40h and 20h point at `DriverNoOp`.
  - Every installer gets BH = BCh: IRQ 2, 3, 4, 5 and 7, the lines free for probing.
  - The serial and InPort installers remove the line they take.
  - The order serial, InPort, bus, PS/2 therefore decides who gets a line first.
  - All five installers can succeed together; every driver that finds its hardware stays in.
- **Callers:**
  - `main.inc` installs with FFh at 0051, after the timer and keyboard vectors.
  - `main.inc` removes with FFh at 0218, on the exit path.
  - `comms.inc` removes and re-installs the serial drivers around the head-to-head link (c3e9, c5a9,
    c72b).
- **Helpers shared by the IRQ drivers:**
  - `UnmaskMasterIrq`/`UnmaskIrq` (2b2a) unmask the lowest line in AH and step SI to that line's
    vector slot.
  - `SwapInterruptVector` (2b4a) swaps one IVT slot.
  - `FindIrqLine` (2af9) watches the master PIC's request register over PIT-2 timing windows.
  - `CheckBiosIsAt` (2d7e) compares the BIOS model byte at F000:FFFE with FCh.
- **Consumers:**
  - `ReadFlightControls` (`flight.inc` 5571..55a5) is the first match of three.
    - The mouse deltas are `2 * (previous - current)` for each axis.
    - If either delta is non-zero, they become the roll rate and the scaled pitch directly
      (`@@HasInput`, 56dd). This skips the joystick and the keyboard slew entirely and leaves the
      damped values and key targets untouched.
    - The stall and ejected zeroing and the 56f9 pitch divide still apply.
  - `ResetControlInputHistory` (`debrief.inc` f7f3) copies the current accumulators into the
    previous samples. It runs at flight start (`fly.inc` ef0f) and after a pause (`commands.inc`
    a08e), so movement in a menu or during a pause is never read as one huge delta.
  - `HandleFlightInput` (`commands.inc` 9d7c) turns rising edges of `MouseButtonState` bits 0..2
    into the keys that `InputBitKeyCodes` binds, which are pilot-log bytes.
  - `WaitKbOrJoystickPressed*` (`frontend.inc` e45c..e493) returns AH = 2 for a mouse button. The
    non-sticky form clears `MouseButtonState` first.
- **Gains:** each driver adds counts at its own scale, as the table below shows.
  `ReadFlightControls` then doubles the frame's delta.

## The drivers

| Driver | Bit | Code (bytes) | Hardware | Install test | Delivery | X, Y into the accumulators | Buttons into `MouseButtonState` |
|---|---|---|---|---|---|---|---|
| Serial, Microsoft | 10h / 08h | 458, shared with Mouse Systems (2545..25a9, 25aa..270f) | 8250 UART at 3F8h/2F8h, 1200 baud 7N1 | Divisor latch AAh read back | IRQ4/IRQ3 ISR, one byte each | X += 2·dx, Y −= dy | left → bit 1, right → bit 0 |
| Serial, Mouse Systems | same | same | same UART, switched to 8N1 | as above, after framing errors | same ISR | X += 2·Σdx, Y += 2·Σdy | left → bit 2, middle → bit 1, right → bit 0 (active low on the wire) |
| InPort bus | 04h | 316 (270f..284b), plus `CheckBiosIsAt` | InPort chip at 23Ch, or 238h/234h/230h | ID register reads DEh, then its version, stable over six reads | ISR on the line `FindInportIrq` finds, master or slave PIC | X += dx, Y −= dy | changed bits 0..2 only |
| Logitech bus | 02h | 221 (284b..2928), plus `FindIrqLine` and the PIT-2 helpers | 8255 card at 23Ch..23Fh | None: the first line among IRQ2..5 that follows the card | ISR, vetted by `BusMouseCheckSchedule` | X += dx, Y −= dy | left → bit 2, middle → bit 1, right → bit 0, on change |
| PS/2 | 01h | 152 (2928..29c0), plus `CheckBiosIsAt` | BIOS pointing device, INT 15h AH=C2h | AT (FCh), model FAh or ≤ F8h; DOS ≥ 3; INT 11h bit 2 | BIOS far call per packet | X += dx, Y += dy, signs from the status byte | left → bit 1, right → bit 0, on change |
| Amstrad PC1512 | 20h | about 60 inside `KbIsr` (2b92..2bc4) and `PollAmstradMouseOrButtons` (2d1a) | counters at ports 78h/7Ah; buttons as scancodes 7Dh/7Eh | Clear both counters and read back 0, on the first button scancode | Timer ISR on odd game ticks (f8b6); buttons through INT 9 | X += port 78h, Y += port 7Ah | 7Eh → bit 1, 7Dh → bit 0, make and break |

### Serial: `InstallSerialMouseCom1/2`, `SerialMouseIsrCom1`, `RemoveSerialMouseCom1/2`

**Install.** `ProbeAndConfigureUart` (2545) checks for the UART by writing AAh to the divisor latch
and reading it back. It then sets the port up:

- 1200 baud, 7N1;
- DTR, RTS and OUT2;
- the receive interrupt.

The installer unmasks the port's IRQ, hooks its vector and saves the old one in the port record
(25e8/25f1). Nothing checks that a mouse is present. On a machine with a UART but no mouse, the
driver still installs but never receives a packet.

**One ISR decodes both protocols.** Its state lives in the operands of self-modifying instructions
(`*Site`).

- It starts in **Microsoft** mode:
  - bit 6 marks a packet's first byte;
  - the first byte carries the buttons and the top two bits of dx and dy;
  - the two bytes after it carry the low bits.
- **Mouse Systems:** framing errors before any good Microsoft packet count down
  `SerialMouseErrorCountdown` (7, shifted right). When it runs out, the ISR sets the port to 8N1 and
  switches to Mouse Systems packets:
  - a header byte 80h..87h, with the buttons active low;
  - then dx, dy, dx, dy.
- **Locking on.** The first good Microsoft packet sets the countdown to FFh, so the protocol never
  switches after that. It also clears the other port from `Smc_SerialMousePorts`, so only the first
  port to deliver a packet is heard from then on.
- The ISR sends an EOI to the master PIC.

**Remove.** Silences the UART, masks the IRQ and puts the vector back.

### InPort: `InstallInportMouse`, `FindInportIrq`, `InportMouseIsr`, `RemoveInportMouse`

**Install:**

- **Card search.** The first address syncs on the DEh ID byte. The other addresses don't, which is a
  defect of the original: a card there is found only on the right read phase.
- **IRQ search.** `FindInportIrq` resets the card and toggles its interrupt output 20 times while
  reading the PIC's request register, keeping the lines that follow the card.
  - It searches the master PIC first.
  - On an AT, a hit on IRQ2 moves to IRQ9 on the slave PIC.
  - On an AT with no hit, it searches the slave for IRQ 9..12 and 15.
- The chip version, the ports, the PIC, the IRQ bit and the old vector are all patched into
  instruction operands.

**ISR:**

- holds the counters and reads X, Y and the status;
- takes only the buttons whose "changed" bits are set, then releases the hold;
- for chips before version 12h, does three dummy reads first.

**EOI bug.** The EOI goes only to the card's own PIC. On the slave, the master never gets its EOI,
so IRQ2 stays in service and the mouse moves once. This is original behaviour.

### Logitech bus: `InstallBusMouse`, `BusMouseIsr`, `BusMouseReadCount`, `RemoveBusMouse`

**Install:**

- Sets the 8255 at 23Fh (91h).
- `FindIrqLine` takes whichever line among IRQ2..5 follows the card through five timing windows of
  about 17 ms each on PIT 2. There is no signature check.

**ISR:**

- reads dx and dy a nibble at a time;
- sets buttons only when they differ from the last reading.

**Vetting.** `BusMouseCheckSchedule` (7Eh) uses the first interrupt, then checks that the next six
read as an idle mouse. A failed check masks the IRQ for good. That includes moving the mouse during
those first interrupts.

**Remove.** Masks the IRQ and puts the vector back. The card itself keeps interrupting.

### PS/2: `InstallPs2Mouse`, `HandlePs2MouseEvent`, `RemovePs2Mouse`

**Gates.** The installer goes ahead only if all of these hold:

- the machine is an AT by model byte, a PS/2 model 30 (FAh), or has a model byte of F8h or below;
- the DOS version is 3 or later;
- INT 11h reports a pointing device (AL bit 2).

**Set-up.** It sets bit 01h in `InstalledDrivers` *before* the BIOS calls, so the bit stays set even
if a call fails. `Ps2MouseBiosCalls` (295d) lists the INT 15h AH=C2h calls, and the first one to
fail ends the list:

| AL | BX | Meaning |
|---|---|---|
| 05h | 0300h | Initialise, 3-byte packets |
| 03h | 0300h | Resolution 3: 8 counts per mm |
| 02h | 0300h | Sample rate 3: 60 reports a second |
| 07h | `HandlePs2MouseEvent` | Set the handler at ES:BX, with ES = CS |
| 00h | 0100h | Enable |

**Handler.** The BIOS far-calls it with status, dx, dy and 0 on the stack.

- It saves only AX, DX, DS and BP, and returns with RETF.
- It sign-extends dx and dy from status bits 4 and 5 and ignores the overflow bits.
- Y is added, not subtracted: on PS/2, up is positive.
- On a button change, the left button goes to bit 1 and the right to bit 0. Bits 2..7 are kept.

**Remove.** INT 15h AX=C200h with BH=0 disables the device.

### Amstrad PC1512: inside `KbIsr` and `PollAmstradMouseOrButtons`

The PC1512 sends its two mouse buttons as scancodes 7Eh and 7Dh.

- **Install.** On the first button make or break, `KbIsr` writes to ports 78h/7Ah and expects both
  to read back 0; if they do, it sets bit 20h.
- **Buttons.** Once the bit is set, the button scancodes set and clear `MouseButtonState` bits 1 and 0.
- **Movement.** Every odd game tick (50 Hz), the timer ISR's `PollAmstradMouseOrButtons` adds the
  signed counters to the accumulators and clears them. Without the bit set, that call goes to
  `UpdateJoystickButtons` instead.
- **Remove.** There is no removal routine.

## In this port

The port has one driver, for the PS/2 mouse. [`ps2-mouse.md`](../port/ps2-mouse.md) describes it and
the reasons for the choice.
