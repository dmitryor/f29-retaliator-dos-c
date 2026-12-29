# Target source

One module per domain concept: a `.c` and a `.h` that is its public API.
A source file includes its own header first, then the headers of the modules
it uses, and only those; every header is self-contained and compiles on its
own. `retal.h` holds only the static assertion and the angle type,
`m_segments.h` the region model. Three headers hold values that several
modules share without either owning the other: `m_value.h` the fixed-point
and vector types, `s_condition.h` the player-state, HUD and
flight-exit codes, `v_palette.h` the palette records.

`src/` is one flat directory. A file's prefix names its module, as the
subsystem prefixes did in DOS game sources of the early 1990s (`p_`, `r_`,
`v_` and `i_` in DOOM). The two modules that are a single file keep a plain
name, and `retal.h` is the project header. The prefix is a reading aid:
`#include "v_video.h"` says which part of the game a header belongs to. It
does not add layers, seams or indirection to the code.

New code must follow its module's documented boundary below. If a change needs
a different boundary, it must update that boundary here in the same change and
explain why the ownership decision should change; do not broaden a domain
implicitly.

## Shared conventions

These facts are explained once, here. The header named has the details.

- **The clock** (`g_game_tick`, `s_sortie.h`) counts 100 ticks a second in 16 bits. Whether a time
  has passed is the sign of a 16-bit difference (`SubI16`), which stays right when the count wraps.
  A periodic action tests a bit of `g_game_tick_periods_elapsed`, and a flashing display tests a bit
  of the tick itself.
- **World units** are four feet, 1320 to the mile. `x` grows east and `z` north. `y` is height and
  grows downward, so an altitude is a negative `y` (`m_value.h`).
- **Angles** are 0x800 to a circle, so 45 degrees is 0x100 (`retal.h`). A heading of 0 is north. The
  player's heading grows anticlockwise, so 0x200 is west. An Entity's grows clockwise, like a
  compass, so 0x200 is east.
- **Half scale.** The high word of a product with a sine or cosine (`Imul16Hi`) is half the true
  result, so lengths are often doubled first. View coordinates (`Entity.view`) stay at that half
  scale, 8 feet to the unit.
- **Entities** are all objects in the world, fixed or moving: records of up to 0x61 bytes in Seg3,
  linked in lists and search trees (`s_entity.h`, `s_objects.h`).
- **Display pages.** The game draws on three pages in turn, and each keeps its old picture. Code
  that draws only what has changed must remember what *each* page shows (`v_video.h`).
- **Regions.** Bulk data is outside the 64 KiB data group, in the regions of `m_segments.h`.
- **Text** is a byte stream for the text script VM: control bytes move the pen or set the colour,
  and bit 7 marks the last character (`m_script.h`).
- **Colours** are 0 to 15. The instruments use 1 grey, 5 green, 9 amber, 10 red, 12 light grey, 13
  pale blue and 15 white.
- **Damage.** A system can be out for the rest of the flight (the low byte of
  `damaged_systems_flags`) or until the next self-diagnostics (the high byte, with the same bits;
  `s_condition.h`).
- **The names in brackets** at the end of a comment are the assembly's, with their address in the
  original program (`../doc/README.md`). The tags `asm:`, `gap`, `settled`, `deliberate` and
  `port-only` are explained in `../doc/port/c_style.md`.
- **A number such as `D018`** is a design decision. The table at the end of `../doc/port/design.md`
  has them all.

## The modules

| Prefix | Module | Owns | Belongs elsewhere |
|---|---|---|---|
| `a_` | app | Process and session orchestration: startup, title flow, mission launch and shutdown ordering, session options, and composition wiring between otherwise separate domains. The mission object catalogue belongs here because it binds simulation spawn behavior to graphics draw behavior. | Gameplay rules, campaign policy, rendering implementation, persistence, and DOS or hardware access. |
| `c_` | campaign | Pilot and career state, campaign progression and outcome policy, mission definitions and gates, and the data used by briefing and debrief flows. It owns the meaning of persistent campaign data, but not its storage mechanism. | Menu drawing (frontend), live mission execution (simulation), raw DOS file access (platform). |
| `f_` | frontend | Out-of-flight user interaction: menu and screen flow, prompts, navigation, and screen-local input and drawing state for pilot and campaign selection. | Campaign and pilot policy (campaign), persistence (platform), rendering mechanisms (graphics), live mission execution (simulation and app). |
| `s_` | simulation | Live mission behavior: the player aircraft, entities and world state, physics, combat and weapons, enemy AI, armament, objective and mission execution, flight-exit outcomes, and simulation-originated notices. | Campaign progression, orchestration, cockpit and menu composition, rendering mechanics, direct machine access. The existing calls across the boundary are narrow exceptions, not a reason for more of them. |
| `cockpit.c` | cockpit | In-flight presentation: instruments, HUD and MFD composition, page and redraw caches, and presentation of simulation status to the pilot. | Authoritative flight, combat, landing, ejection, and campaign rules (simulation, campaign). The existing routines that mix the two are no precedent for adding more rules to the cockpit. |
| `r_`, `v_` | graphics | Rendering mechanics and presentation infrastructure. `r_` is the 3-D half: view and camera state, projection, culling, scene drawing, frame composition. `v_` is the 2-D half: display pages and primitives, text drawing, palettes. Graphics may consume simulation render descriptions and maintain derived rendering state. | Gameplay outcomes and authoritative simulation state; hardware register access (platform). |
| `resource.c` | resources | Resource lookup, loading, decoding, and the contracts for decoded resource banks: stored game resources translated into data other domains can consume. | The campaign, simulation, menu, or rendering meaning of that data; raw DOS file operations (platform). |
| `i_`, `mw_` | platform | The DOS-machine boundary: DOS and BIOS services, raw file I/O, interrupt and timer installation, keyboard and video hardware access, segment and arena binding, process startup support. `mw_` files are the miniwatcom C-runtime shims. Platform adapters may depend on domain data contracts when moving data across the boundary. | Game policy, campaign meaning, screen composition. |
| `m_`, `retal.h` | core | The small shared kernel: fixed-width value and layout types, integer and fixed-point arithmetic, trig and deterministic RNG primitives, and the region model needed across domains. Core must not depend on another project domain. | Allocation, segment binding, DOS services, hardware access, game policy, presentation; shared convenience alone is not enough reason to place code here. |

The private header of a module with several files is `x_local.h`
(`f_local.h`, `i_local.h`, `r_local.h`, `s_local.h`); `a_catalogue.h`,
`a_profile.h`, `f_pilot.h` and `f_comms.h` are private to their module too. Assembly carries
its module's prefix like any other file.

| File | Role | Owns |
|---|---|---|
| `a_main.c` | Startup, options, title sequence | program options |
| `f_menu.c` | The main menu and its dispatch, the menus' screens and their order | menu session |
| `f_pilot.c` | SelectPilot's state: slot navigation, enroll, retire, promote | `PilotSelection` |
| `f_authorize.c` | The Pilot Authorisation page after the title. Any answer is accepted | nothing |
| `f_campaign.c` | The campaign's pages: choosing a mission, briefings, promotion, the war update, choosing a base, the pilot's log, the end of a campaign | nothing |
| `f_debrief.c` | The page after a flight: how it ended, the score, the medals | nothing |
| `f_comms.c` | The head-to-head page: the serial port's settings, modem commands, chat, starting a match | the page's state, `CommsPage` |
| `c_pilot.c` | Pilot record: log image, CRC, Top Gun list, mission bits | `PilotRecord`, `PilotLogImage` |
| `s_armament.c` | Loadout | `ArmamentLoadout` |
| `c_campaign.c` | The rules of a campaign: the missions of each phase, the rank they need, how a war moves on and ends, what a flight scores | campaign and mission records |
| `s_mission.c` | Mission objective scripts and their interpreter | the objective tape |
| `a_fly.c` | Flight loop: session setup, per-frame sequence, key dispatch | frame timing, session options |
| `s_player.c` | The player's aircraft: controls, physics, gear, flaps, autopilot; the landing, crash and ejection rules | `FlightModelState`, `FlightControlState` |
| `s_objects.c` | Entity arena, records, groups, spatial tree, pools, kinematics | `SceneRuntime`, link fields on `Entity` |
| `s_combat.c` | Projectiles, guidance, targeting, launch, countermeasures, collision, damage, explosions, the area-damage ring, the animation scripts; the enemy fighter: spawn, patrol ring, steering, crash, per-frame update | `CombatState`, behaviour fields on projectile, scripted and fighter entities |
| `a_catalogue.c` | The mission object catalogue: class, group and spawn initializer per dispatch record, plus the two draw routines the lookup picks by branch | the dispatch table |
| `r_view.c` | Camera modes | `ViewState`, `CameraState` |
| `r_render3d.c` | Cull and order, LOD, projection, clip, face fill, draw-function table | `SceneRenderState`, `Renderer` |
| `r_frame.c` | The frame draw sequence: horizon, ground dots, scene walk, missile MFD | nothing |
| `s_entity.c` | Packed entity and geometry layout checks | nothing |
| `cockpit.c` | Instruments, HUD, MFDs, per-page redraw caches | MFD panels, page caches |
| `s_panelmsg.c` | The panel's message line: post entries and the expiry table. A leaf: player, combat and objects post; the cockpit draws | message expiry table |
| `s_sortie.c` | The current flight: mission, theatre, rank, aircraft, airbases; the flight clock; the exit event and debrief capture slots. A leaf: player, combat and cockpit raise; fly consumes | sortie identity, `g_game_tick`, `FlightExitEvent` |
| `s_link.c` | Head to head in flight: packets, the targets of a match, its score | `HeadToHeadState` |
| `m_math.c` | Fixed point, trig, LCG, matrices, segment bindings | nothing |
| `m_script.c` | Finds a chunk in a text script | nothing |
| `m_sfx.c` | The pointer to the sound driver, and what stands in until the driver is loaded | the driver's entry point |
| `v_text.c` | Script interpreter, glyph pen, decimal formatting | `TextVmState` |
| `resource.c` | Resource loader: catalogue, RLE, decode dispatch | nothing |
| `v_video.c` | Portable display: pages, palette, planar primitives | `DisplayState` |
| `i_input.c` | The input block, keyboard translation, timer bookkeeping | `InputState`, `TimerState` |
| `i_video.c` | EGA/VGA registers, planes, palette upload, display start | hardware |
| `i_irq.c` | The timer and keyboard interrupts, the joystick and the PS/2 mouse; installs and removes them, and has `i_divide.asm` do the same for the divide fault | hardware |
| `i_serial.c` | The serial port of head to head: opening it, its interrupt and the two queues | `SerialLinkState`, hardware |
| `i_dos.c` | DOS process, environment, file handles, adapter detection | hardware |
| `i_pilot.c` | The pilot log on disk: raw DOS handles and the critical-error hook | nothing |

`a_profile.h` is what the profiling images do in a flight: `a_fly.c` includes it, and in the
game its functions are empty macros. `v_pablit.h` is the MFD map-window blit body, included
once by `i_video.c` and once by the test double (D017).
`v_span.h` similarly shares the original VGA fill writers with the
adapter tests; each writer's ambient and exit states are in `i_video.h`.
`mw_*.asm` are the DOS and BIOS call shims, one per file so the linker can
drop an unreferenced one; `i_start.asm`, `i_arena.asm`, `i_divide.asm` and
`i_mouse.asm` are the entry, region, divide-unwind and PS/2 mouse primitives,
and `r_meshent.asm` holds the renderer's three mesh entries, which snapshot
the divide-unwind registers before jumping into `r_render3d.c`.

The startup and the machine's state are described in
[`../doc/port/platform.md`](../doc/port/platform.md), resources in
[`../doc/game/resources.md`](../doc/game/resources.md), the display boundary in
[`../doc/game/display.md`](../doc/game/display.md), and the collision model in
[`../doc/game/collision.md`](../doc/game/collision.md).
