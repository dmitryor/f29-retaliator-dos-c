# Divide-fault unwinding

The renderer projects a vertex with a signed 32 by 16 bit divide and does not test first that the
quotient fits. When it does not, the processor raises interrupt `00h`, and the handler abandons the
model being drawn: it puts back the stack pointer saved when that model was started and returns. The
rest of that model is not drawn and the frame continues. The program relies on this.
[`geometry-renderer.md`](geometry-renderer.md) describes the drawing of a model.

## Constraints

- The unwind abandons the **whole model**, not one vertex or one polygon.
- Any code that runs between a mesh entry and its return can be cut short by the unwind. It must not
  hold state that has to be restored.
- A divide outside a mesh also goes to this handler. It then returns with whatever stack pointer was
  saved last. The game is exposed to this at three places (below).

## Mechanism

`SelectLodAndRenderMesh` stores its stack pointer on entry, into the handler's own `mov sp`
instruction. The handler does not return from the interrupt with `iret`. It loads that stack
pointer, allows interrupts and does a plain `ret`, so the interrupt's frame and every frame of the
renderer are dropped. Execution goes on at `DrawPassTree` `3382`, after the call, with the next
Entity.

The handler is `f85a..f85e`: `mov sp, imm16` / `sti` / `ret`. `HijackIVT` (`f80e..f836`) installs it
together with the timer's and the keyboard's.

## Divides that depend on the unwind

| Port | Original | Test before the divide |
|---|---|---|
| `NearProject`, a vertex of a near mesh | `ClipAndProjectPolygon` `23e6`, `23f6` | none |
| `ProjectViewPoint`, a model shown as a dot | `DrawMeshAsSinglePixel` `bb4e..bb5f` | depth under `20h` is skipped |
| the far meshes' vertices, two places | `RenderOrientedMeshFar` `bf7f`, `bf8a` | none, not even for depth 0 |

A point whose circle radius has bit 15 set or whose depth is 0 also abandons the mesh, through an
unsigned divide.

## Divides outside a mesh

These three run with no stack pointer of their own saved:

| Port | Original | Test before the divide |
|---|---|---|
| the ground dots, `ViewDrawGroundDotGrid` | `a266..a287` | depth under the near limit is skipped |
| the HUD's `ProjectAxis`, `src/cockpit.c` | `acf5..acfd` | the same |
| an explosion's centre, `src/r_render3d.c` | `ba77..ba8d` | the same |

None limits the quotient. An overflow there would return to an address left from the last mesh.

## Flight controls

`ReadFlightControls` also saves its stack pointer for the handler, at two places:

- **The joystick, `@@ApplyStickDeadzone` `55b4`.** The handler returns to `55b2`, the jump to
  `@@KeyControl` that follows the call. So an overflowing roll or pitch drops both stick rates and
  the keys are read. The roll reading has been stored by then (`55d2`).
- **The pitch rate, `@@GuardedIDiv` `5715`.** This works the other way round. When the divide
  succeeds, the routine drops its own return address and leaves through its caller's. When it
  faults, the handler returns normally into the lines at `570d`, which give the largest rate with
  the right sign.

## In this port

| Port | Original |
|---|---|
| `DivideUnwindInstall`, `DivideUnwindShutdown`, `src/i_divide.asm` | `HijackIVT` `f80e..f836`, with the fourth entry of `InterruptsToHijackTable` `fb18` |
| `DivideOverflowHandler`, `src/i_divide.asm` | `DivideOverflowHandler` `f85a..f85e`: `mov sp, imm16` / `sti` / `ret` |
| the `RendererRender*` entries, `src/r_meshent.asm` | `SelectLodAndRenderMesh` `bb95`: `mov [Smc_DivideOverflowSp], sp` |

`DivideUnwindShutdown` puts the old vector back.

`IrqServicesInitialize` in `src/i_irq.c` installs the handler together with the timer and keyboard
ones. A test that wants it without them calls `DivideUnwindInstall` itself.

### Differences in the mechanism

The port differs in three ways, all because the renderer is C:

- **The entries are assembly.** A C function has already pushed registers by the time its body could
  save the stack pointer, and the handler's `ret` would land wrong. So each public entry in
  `src/r_meshent.asm` saves it first and jumps to the C function.
- **More registers are saved.** The original's caller restores the only register it needs, `BP`. A C
  caller expects `BP`, `SI`, `DI` and `DS` to survive the call, so the entry saves these four and
  the handler loads them. It reads them through `SS`, since `DS` may be anything at the fault.
- **The return's distance follows the memory model.** `RETAL_SMALL_CODE` selects a near return for
  the game, which is small model, and a far one for tests and profile images, which are medium.

After an unwind `AX` holds whatever the divide left, so a mesh's returned status then means nothing.
`SceneDrawDirect` ignores it, and a test must not check it.

`kRendererProjectionTrap` is a remainder of an older design that tested each quotient beforehand. It
is returned for a dot nearer than `20h`, and for a point whose circle radius has bit 15 set or whose
depth is 0. The C returns there without a fault, with the same result as the original's. `IdivFits`
is used only by tests now.

The three divides outside a mesh have the original's defect. A divide that a new routine adds has it
too, and has to test its operands first.

### Flight controls

The port tests the range at the two places in `ReadFlightControls` instead of using the handler.
Both are tagged `settled` in `src/s_player.c`.

- **The joystick.** `StickAxisRate` returns 0 for a quotient past 16 bits, and `ReadFlightControls`
  then takes the keys. The roll reading is stored before that, as in the original.
- **The pitch rate.** The code needs a value either way, so a mesh-style unwind would be wrong here.

### Tests

- `tests/irq_smoke.c` checks that the vector changes with `IrqServicesInitialize` and is put back.
- `CheckNearIdivOverflowUnwinds` in `tests/render3d_test.c` draws one near triangle twice at depth
  33, with only `Entity.view.y` changed:

  | `view.y` | Handler ran | Painted cells |
  |---|---:|---:|
  | `00002900h`, the quotient fits | 0 times | some |
  | `E70A2900h`, the quotient would be -49569 | once | 0 |

  The first row matters. A mesh also "returns" when no divide overflows, so without it a pass would
  prove nothing.
- `CheckFarBoundaries` counts the same way for far vertices, a depth of 0 included.

`DivideOverflowHandler` counts its runs in `UnwindCount` so that these tests can see them. The
original has no counter; it costs five bytes in the handler. Each assertion was checked once by
turning it round and seeing it fail.
