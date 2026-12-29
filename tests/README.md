# Tests

Small DOS programs that check the port against the original game. Each test
says in its source what it checks, which mistake it would catch, and where the
expected values come from. The opening comment of the file is the place to
start.

The second column says what a passing test proves:

- **Conformance**: the expected values follow from the original's instructions
  or data. For the adapter model they follow from the hardware's documentation.
- **Original-machine-code** (golden or differential): the expected values come
  from the original program itself, by running its code or from its file.
  "Historical" ones were captured earlier and are kept in the test.
- **Hardware boundary**: the check runs against the emulated machine and not
  against a stand-in.
- **Integration**: several modules run together, and the course of events is
  checked.
- **Port-safety**: guards this port's own behaviour. It says nothing about the
  original.

| Test | Class | What it covers, and where its expectations come from |
|---|---|---|
| `vga_adapter_test.c` | Conformance (adapter model) | The model of an EGA/VGA adapter that the drawing tests rely on. From the IBM VGA register reference, as restated by FreeVGA, and Abrash, chapters 25 to 27. |
| `resource_test.c` | Conformance | Unpacking the game's data and finding a resource in its files. From `system.inc`. |
| `video_test.c` | Conformance | Display pages, pictures and sprites in their planes, clipping, and the tint under strong G on VGA. From `display.inc`, `flight.inc` and `plot.inc`. |
| `video_smoke.c` | Conformance + hardware boundary | The production drawing routines, by reading the emulated adapter's planes back. From `plot.inc` and `display.inc`. |
| `input_test.c` | Conformance | The game's clock, the keyboard and the joystick. From `intvect.inc` and `io_drivers.inc`. |
| `irq_smoke.c` | Conformance + hardware boundary | The installed interrupt handlers: clock, PS/2 mouse and calls to the sound driver, and that the old handlers come back. From `intvect.inc` and `io_drivers.inc`. The joystick check only records what the emulator does. |
| `text_test.c` | Conformance + hardware boundary | Text scripts, letters in two colours, and numbers. From `texteng.inc`. |
| `pilot_test.c` | Conformance | Pilot records, the default log and its checksum, the top guns, and the page on which a pilot is chosen. From `frontend.inc`, `session.inc`, `structs.inc` and `comms.inc`. |
| `pilot_dos_test.c` | Conformance + port-safety | The pilot log as a file. The size saved is from `frontend.inc`. That the rest of a longer file is ignored is the port's own rule. |
| `main_test.c` | DOSBox-X integration | The title sequence: its waits, the key that ends it, and a missing file. From `main.inc`. Nothing is drawn. |
| `menu_test.c` | DOSBox-X integration | The menu from the first page to quitting, with a mission and Zulu Alert flown by a stand-in. From `frontend.inc`, `campaign.inc` and `debrief.inc`. Nothing is drawn. |
| `armament_test.c` | Conformance | Loading weapons on the pylons and taking them off, and the loadout in the log. From `frontend.inc`. |
| `campaign_test.c` | Conformance | Which missions and bases are offered, how the war moves on, and what the debrief makes of a flight. From `campaign.inc`, `scene.inc` and `debrief.inc`. |
| `render3d_test.c` | Conformance + original-machine-code golden + hardware boundary | Lines, circles and polygons pixel by pixel, and models projected, clipped or given up when a division overflows. From `render3d.inc`, `transform3d.inc` and `plot.inc`, and recorded while the original's own code ran. |
| `objects_test.c` | Conformance | Loading a mission's scene, how enemy fighters patrol, attack and fall, and the check of a mission's objective. From `scene.inc`, `objects.inc`, `combat.inc` and `objectives.inc`. |
| `combat_test.c` | Conformance | Weapons, missiles, decoys, hits and damage, SAM sites, and head to head. From `combat.inc`, `collision.inc`, `fly.inc`, `comms.inc` and the weapon tables in `data_cseg.inc`. |
| `view_test.c` | Conformance + historical original-machine-code golden | Where the camera stands in each view, the horizon, and the dots on the ground. From `view.inc`, and from earlier captures of the original. |
| `frame_test.c` | Conformance + integration | Which entities are drawn and in what order, the clouds, and one whole frame. From `objects.inc`, and one projection from an earlier capture of the original. The order of the steps within the frame is port-safety. |
| `cockpit_test.c` | Conformance | The HUD, gauges, lamps, MFDs and messages, and with them the landing rules and the eject key. From `cockpit.inc`, `collision.inc` and `commands.inc`. A few map checks are port-safety. |
| `player_test.c` | Original-machine-code differential + conformance | The flight model, controls, fuel and damage. Three frames are compared with the original's own results, and the rest is from `flight.inc` and `commands.inc`. |
| `check_mz.py`, `check_debug_info.py` | Port-safety | The format of the programs that are built, and their debug information. |

Each test is named after the module it exercises and is one line in the
Makefile: the test file, the support files it needs, and the modules it links.
`tests/cockpit_stub.c`, `tests/render3d_stub.c` and `tests/resource_stub.c`
are link-time stand-ins for modules a test does not want, the same way
`tests/fake_display_hardware.c` and `tests/inert_display_hardware.c` stand in
for `i_video.c`. Every image is built with the same flags and binds its
regions to memory it allocates itself; the menu and title flows take DOS
memory blocks of the arena's sizes through `tests/region_fixture.c`.

Rendering tests draw into the EGA/VGA adapter model in `tests/vga_adapter.c`,
through ports and memory as on a machine. Many of them compare a whole shape
with a picture made of characters, and not single pixels. See
`doc/port/render-testing.md` for where the model comes from and for the rule on when
such a golden picture may be added or changed.

There are intentionally no hashes of whole frames, unpacked resources, title
pictures or fonts. A hash made from the port's own output only shows that
something changed, and says nothing about the original. Add one only if it comes
from the original program, and say how it was taken.

Do not update expected data because the output of the C changed. Find out first
which of the two is wrong, from the original.

How to run them:

| Command | What it runs |
|---|---|
| `wmake smoke` | The tests that do not need the game's files. |
| `wmake smoke-original` | The next four. |
| `wmake video-smoke-ega` | `video_smoke.c` again, on an EGA. |
| `wmake menu-smoke` | `menu_test.c`, on VGA and EGA. It needs the game's files. |
| `wmake title-smoke` | `main_test.c`, on VGA and EGA. It needs the game's files. |
| `wmake flight-smoke` | One frame of a flight. It needs the game's files. |
| `wmake title-run` | The title sequence, to look at. This proves nothing by itself. |
