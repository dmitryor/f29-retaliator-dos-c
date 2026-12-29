# Cockpit rendering

This document describes everything that is drawn over the 3-D view for the pilot: the head-up
display (HUD), the instrument panel with its lamps, gauges and message line, the three
multi-function displays (MFDs), and the text of the external views. The original is `cockpit.inc`
(`a8f9..ba77`).

## Constraints

- **The panel is not redrawn every frame.** The game rotates three video pages, and each page has a
  record of what it shows: the bar levels, the lamps, the message and the MFD backgrounds. A part is
  drawn on a page only when its value differs from what that page holds. Code that draws over a
  cached part, or changes what it shows by another route, must also reset the cache.
- **The order within the frame is settled by the assembly**, and one part depends on another: the
  HUD decides the ARM lamp before the lamps are drawn, and the scopes light THREAT.
- **Text and lines inherit the colour set last.** The pitch ladder, the digits and the readout boxes
  program no colour of their own; they take the HUD colour that `DrawHudReadouts` sets.
- **The HUD can move.** With no panel the whole HUD is drawn 84 rows lower.

## Position in the frame

The cockpit is drawn after the world, over it. The message line comes first, and then the view mode
decides:

| View | Port | Original |
|---|---|---|
| 0, the cockpit with its panel | `CockpitRender` | `DrawCockpitHudWithPanel` (`a9bc`) |
| 10, the cockpit without a panel | `DrawHudFrameAndReadouts`, moved down 84 rows | `DrawCockpitHudNoPanel` (`a979`) |
| 12, after ejecting | `DrawEjectedViewOverlay` | the same name (`a8f9`) |
| 1 and 11, looking back | `DrawRearViewSprites`: the canopy, and the pilot's head and shoulders | the same name (`a93b`), and `DrawRearViewSpritesNoPanel` (`a95a`) |
| 2 and 3, looking left and right | nothing | `SkipViewHud` (`ae09`) |
| 4 to 9, the external views | `DrawExternalViewText` | six captions that share `DrawViewNameAndReadouts` (`ae0a`) |

The view without a panel draws the HUD and nothing else: no MFDs, lamps or scope. The panel's own
artwork is not part of this per-frame path; see "Panel artwork" below.

With its panel (`a9bc`), the cockpit draws the HUD, the MFDs from right to left, the radar warning
scope, the lamps, then the thrust and fuel gauges. The gauges are drawn even when the MFDs are
switched off: `PlayerState_MfdsOff` blanks the MFDs alone.

## HUD

`DrawHudReadouts` (`aacd..abb1`) draws, in this order:

1. `VECTOR ... FOR WAR ZONE`, outside the war zone only, on a 32-tick blink. The bearing between the
   two halves of the text is `Atan2` of the player's own X and Z, turned by half a circle (`ab19`),
   so it points to the centre of the map. Each axis takes in its bit of `Smc_PlayerPosXZTopBytes`
   before the shift, so it still does when a coordinate word has wrapped.
2. Nothing more if the HUD key or damaged instruments have turned the HUD off.
3. The pitch ladder, the status words, the weapon's sight and the target's marker.
4. Altitude at `(cch,31h)`, airspeed at `(60h,31h)`, heading at `(98h,0ch)`, and the G-load at
   `(5ch,52h)`.
5. `SECTOR` and the map square, from the high bytes of X and Z, at `(90h,61h)`. Outside the war zone
   the routine jumps to the text's closing `RET` (`ab88..ab8d`, `abb0`) and draws none.

**The frame.** `DrawHudFrameAndReadouts` (`a995`) runs a Plot VM program that leaves the frame open,
and three sprites close it: a 144x8 cap below at `(88,104)` and two 8x9 corners at `(88,7)` and
`(224,7)`. Their art is in `Seg6`, where `main.inc` `0125..0137` loads resource `0x0e` at `0x3ea8`
and then `0x0d` at 0. Both expand as they are decoded, anchored at the segment's start, so the image
of `0x0e` lies at `0x3ea8 * 5/4 = 0x4e52`, right after that of `0x0d`
([`resources.md`](resources.md)). The cap comes from `0x0d` and the corners from `0x0e`.

**The pitch ladder.** `DrawLadderbar` (`DrawPitchLadder`, `ae75`) divides the pitch into 36 rungs of
ten degrees and turns three neighbouring rungs by the roll, which keeps them parallel to the
horizon. Every rung advances the frame's label index, even when it is clipped; one whose left end is
inside the bounds gets its label. A temporary instrument fault (`DamagedSystemsFlagsHi` bit `40h`)
hides the ladder alone. A rung is a steep line for most banks, and `DrawLine` has a separate path
for steep lines (`plot.inc` `0a21..0a5f`): one mask byte from a small table, and `inc byte ptr [di]`
down several rows.

**Status words.** `DrawWeaponAndSystemStatus` (`abbc`) prints GEAR, FLAPS, BRAKES and AUTO at rows
`52h`, `58h`, `5eh` and `64h`, each while engaged and not jammed, then the selected weapon's count
and name.

**Sight and marker.** `DrawWeaponSight` picks the art by weapon slot: below 5 the air-to-air sight,
5 to 8 a crosshair of lines, 9 the gun sight. `DrawTargetBox` then marks the locked target where it
projects. Both come from `DrawWeaponSightAndTargetBox` (`ac8a`).

## Panel artwork

The strip along the bottom is drawn by the view, not by the cockpit: `ConfigureViewMode`
(`a726..a77b`) copies it over rows `200 - PanelHeightTable[mode]` to 199, once on each page.
`Smc_PanelArtPageMask` (`a728`) keeps which pages have it. Copying the strip also resets that page's
record of the lamps, the bars and the message, so that all of them are drawn again on top.
`ViewClearPanelArtPageMask` (`a70e`) drops the mask when the view changes.

Drawing the strip every frame would be incorrect and not only slow: its rows 112 to 199 enclose the
MFDs at rows 146 to 197, whose backgrounds are cached per page, and would erase them.

## Gauges and the radar warning scope

**Gauges.** `DrawGauge` (`DrawGaugeBar`, `aa45`) brings the thrust or fuel bar from the level this
page shows to the new one, at most ten segments, and touches only those between. All segments of a
bar share one Y; only X moves. Each segment's colours come from `BarGaugeSegTable` (`aab1`) by the
gauge's configuration bytes (`aac1..aacc`). The fuel gauge has two such bytes of its own and reads
on into the thrust gauge's, so the two tables must stay next to each other.

**The scope.** `DrawRwrScope` (`a9c7..aa1e`) draws the small radar warning receiver at `(224,115)`.
Inside the war zone its face is drawn every frame, with the enemy fighters (colour `0Fh`) and their
missiles (`0Ah`) near the player on it, turned to the player's heading and cut off at a radius of
`sqrt(79h)`, 11 pixels (`PlotRwrContact`, `b9d3`). Outside it the scope is empty and its face is
drawn once on each page. The pages that have it are in one global byte, `Smc_RwrEmptyPageMask`
(`a9e1`), and not in the page's own record. The scope shows no SAMs, and stealth does not turn it
off.

## MFDs

`DrawMfdPanels` (`b367`) walks three records, right to left. Each has its mode, the pages that hold
its background, its X (`20h`, `80h` or `e0h`) and the seed of its static.

| Mode | Left | Centre | Right |
|---|---|---|---|
| 0 | static | static | static |
| 1 | all-round radar, `DrawMfdRadarAllRound` (`b803`) | loadout, `DrawMfdWeaponLoadout` (`b454`) | map with a heading needle, `DrawMfdMapWithHeading` (`b60d`) |
| 2 | locked target, `DrawMfdTargetIntel` (`b69d`) | altitude, speed, thrust and fuel, `DrawMfdFlightData` (`b410`) | artificial horizon, `DrawMfdArtificialHorizon` (`b65e`) |
| 3 | long-range radar, `DrawMfdRadarLongRange` (`b88e`) | missile camera, `DrawMfdMissileCameraPanel` (`b4cf`) | map alone, `DrawMfdMapPlain` (`b8eb`) |

The keys 1, 2 and 3 step an MFD through `1 -> 3 -> 2 -> 1` (`CockpitCycleMfd`, `9df9..9e19`). A
failed one stays failed, and one that shows the eject prompt keeps it. Bit 7 of the mode is that
prompt: the MFD alternates between blank and EJECT.

- **Static.** `MfdFailedStatic` (`DrawMfdStatic`, `b7ca`) copies art from `0E400h + (seed & ~1Fh)`,
  which is not picture data, so the display shows noise. The seed comes from the game's shared
  `Random`.
- **Left.** All three modes show static in stealth. The all-round radar walks five lists: the
  fighters, the scripted flights, the SAMs in flight, the enemy armour and the route traffic. The
  long-range one shows aircraft only. A contact lights THREAT.
- **Loadout.** Its background and counts are drawn once on each page, so whatever changes a count
  calls `RepaintLoadoutMfd` (`b4b4..b4c0`). It does nothing unless the centre MFD is in mode 1, and
  it clears the pages' mask alone. It has four callers: a cannon round (`combat.inc` `396f`), a
  missile's launch (`3a60`), chaff or a flare (`3e5b`) and weapon selection (`commands.inc` `9eb5`).
  The first two run only when the ammunition is finite; the countermeasures' does not depend on it.
- **Missile camera.** `DrawMfdMissileCameraPanel` decides between picture, static and text. The
  picture is a second drawing of the world in 64 columns by 52 rows, from the missile
  (`DrawMfdMissileCamScene`, `b4ff..b60d`). The camera stays on the missile afterwards, so what is
  drawn next, the target display on the left MFD, sees the target from there. Once the missile is
  gone the display shows static for half a second, then `TRACKING LOST`.
- **Map.** The theatre's map is resource `0x0200 + theatre` in `Seg7`, copied by a routine with a
  document of its own, [`mfd-window-blit.md`](mfd-window-blit.md). Mode 1 adds an aircraft symbol
  from resources `0x000b` and `0x000c` and a heading line. Outside the war zone the map is replaced
  by a blank display, but the routine gets there by a tail jump (`b8f2`), so `b610..b65b` still
  runs: mode 1 becomes a compass on a blank display, mode 3 a blank display.

### Artificial horizon

`DrawMfdArtificialHorizon` is a small attitude indicator. It takes the frame's own view angles
(`Smc_ViewMatrixPitchIdx` and its roll), not the player's angles that the pitch ladder uses. It
swaps the viewport for one of 32 by 27 pixels with the horizon at row `0Eh`, draws the frame's
horizon again, puts the viewport back, and stamps a fixed 48x43 aircraft symbol at `(232,152)` from
`Seg6` offset `2898h`.

`DrawHorizonBands` takes its origin as a row and a column, and starts half a viewport's width to the
left of the column (`a2f3`, `a301..a305`, `a319`). Here the column is `100h` less `10h`, so the fill
covers columns 240 to 271 of rows `a0h` to `bah`.

## Lamps

`DrawPanelLampsAndReadouts` (`af6e`) draws three groups and two single lamps, each only when it
differs from what the page shows:

| Group | Source | Table |
|---|---|---|
| the eight warning lamps | the `PanelLamp_*` bits | `PanelLampTable` (`b0f2`) |
| AUTO, BRKS, FLAP, GEAR | one byte, two bits each, packed from the four controls' flags | `b0c4` |
| COM, WEP, RD, ALT, ENG, FUE | one word, two bits each | `b0db` |
| ARM and RUN | bits 12 and 14 of that word | none |

`PackedReadoutDescriptor` in `src/cockpit.c` and the two tables after it say what the two-bit codes
mean and which lamps blink.

- `CockpitPackSystemStatusReadouts` (`fly.inc` `f16b..f1d1`) packs the word once a frame and keeps
  bits 12 to 15 as they are, because drawing owns them: `DrawTargetBox` sets ARM and
  `DrawPanelLampsAndReadouts` sets RUN.
- ALT and FUE count how many of three limits the value has fallen below: 145, 70 and 32 world units
  of altitude (580, 280 and 128 feet), and 2000, 500 and 1 of fuel. These are the only system lamps
  that can read `10`, the code that blinks. COM, WEP and RD go to `11` as soon as the system is
  damaged, and ENG reads `00`, `01` (no thrust) or `11` (damaged).
- `ApplyReadoutBlinkMask` (`b122`) works on all eight fields at once and only ever clears a bit. The
  system lamps' mask, `aaaah`, lets every field blink; the controls' mask, `aaffh`, none.
- A control or system lamp is a 24x11 background with a 24x5 label three rows below its top, from
  `Seg5`. The table counts widths in groups of 8 pixels.
- `DrawPackedReadoutPanels` (`b048`) leaves the state and the changed bits shifted right by twelve,
  and ARM and RUN are read from those: bits 0 and 2 (`b002..b047`). ARM is 32x12 at `(0,8bh)` from
  `Seg4`, RUN 24x12 at `(128h,8ah)` from `Seg5`.
- ARM is cleared at `ace6` in every frame and is set again only for a target at a depth of at least
  `190h`, within the weapon's range, while a missile is free to fire (`ad59..ad6a`). That last test
  guards the lamp alone: the diamond around the target continues to flash with no missile left. RUN
  is lit while the thrust is below 200 (`af73`, a signed compare), so 199 lights it and 200 does
  not.

## Message line

`ShowPanelMessage` (`b134..b1b8`) picks the message and draws it, just before the rest of the
cockpit.

There are 20 slots, each with an expiry tick (`b312`) and a text (`b33a`, `b1f0`). Posting a message
only sets its expiry. Each frame the slots are walked from the last to the first; an expired one is
set to the current tick, and the lowest live slot wins. So the slot's number is its priority, not
the order of posting, and the signed test `tick - expiry` holds when the tick wraps.

**Slot 3 is blank.** Its text draws nothing, so while it is live it hides every slot from 4 up. That
is how messages blink: while one of those is up, each 128-tick edge makes slot 3 live for `27h..66h`
ticks if bit 0 of `DamagedSystemsFlagsHi` is set, the only random number the queue draws. Damaged
communications make it live for `4000h` ticks instead, and the line stays blank. Slots 0 to 2 are
never hidden.

The line shows only in the cockpit view with its panel, and is drawn only when this page shows
another one. Neither the HUD key nor damaged instruments turn it off. It clears 80 pixels by 5 rows
at `(78h,87h)` and writes in colour 5, or in `0Ah` where the text says so.

`PostPanelMessageAndForceRepaint` (`b1b8`) also clears every page's record of the message, so the
line is drawn again even if the same message wins. Only head to head uses it: when a packet or a
change of the score brings a message (`comms.inc` `cdb2`, `d1d8`), and for the turn of target, score
and lives (`fly.inc` `f226..f252`). Slots 8, 9, 13, 14 and 15 hold the texts it fills in
([`head-to-head.md`](head-to-head.md)).

## Blitters

**Write mode.** `Blit` (`65a0`) copies plane by plane and never sets the Graphics Controller's mode
register, because every masked or filling routine leaves write mode 0 behind it. A copy made while
write mode 2 is still set turns every group of 8 pixels into one flat colour.

**Sprites.** Bit 0 of a sprite's width picks the routine (`6695`): `BlitInlineSpritePlanar` (`6680`)
for an odd number of 8-pixel groups, `BlitSpriteEvenWidth` (`6703`) for an even one. Both scale the
offset by 5/4 and read five bytes to a group. The second takes the groups in pairs with the planes
in opposite orders, 0 1 2 3 then 3 2 1 0, which is how `DecodePlanesForBlit` stored them, and writes
one plane of each group with `and es:[di], ah`, so the screen shows through.

## In this port

The code is `src/cockpit.c`. `RunInteractiveFrames` in `src/a_fly.c` first draws the message, then
calls `CockpitRenderView`, which chooses by view mode.

- **Panel artwork.** `SetupPanelArt` in `src/r_view.c` copies the strip.
  `DisplayState.panel_art_page_mask` and `DisplayState.rwr_empty_page_mask` are the two global masks
  of pages. An MFD is an `MfdPanel`, with its pages in `page_mask`.
- **Steep lines.** `PlanarDrawClippedLine` draws every steep line as described for the pitch ladder.
- **Artificial horizon.** The port reaches its place on the screen through the row table: it points
  the table's first 27 rows at screen row `a0h` plus 240 pixels, draws, and restores them.
  `FlightFrameDrawMissileMfd` in `src/r_frame.c`, the missile camera, uses the same technique.
- **System lamps.** Bits 12 to 15 of the packed word have to last from one frame to the next, so the
  word is a global of `cockpit.c`.
- **Message line.** `UpdatePanelMessages` in `src/s_panelmsg.c` picks the message and
  `CockpitDrawPanelMessage` draws it; [D022](../port/design.md) permits the split. A page's record
  has the message it shows in `message_offset`. The two users in head to head are `src/s_link.c` and
  `src/a_fly.c`.
- **Write mode.** `DisplayHwBeginUnmasked` in `src/i_video.c` sets it explicitly before a copy. An
  earlier version of the port did not, and had the defect described above on real hardware.
  `tests/fake_display_hardware.c` models the register, and `CheckWriteModeTwoCollapsesToFlatSpan`
  and `CheckBeginUnmaskedRestoresWriteModeZero` in `tests/cockpit_test.c` guard against it.

### Verification against the original

`X.EXE` was once run with a model of the four EGA planes, and its drawing calls were traced. The
capture tools are not kept. It corrected two points that had been misread: the segments of a gauge
keep one Y, because the `sub di,3` at the end of each cancels what drawing it added; and steep lines
use the mask-and-increment path described above. The ladder's end points and labels matched the port
exactly. `Blit`, the write-mode rule and the altitude, speed and heading figures were checked in the
same runs.

`tests/cockpit_test.c` checks this code at the pixel level against expectations derived from the
instructions, and `tests/view_test.c` checks the panel's picture. Both run in `wmake smoke`.
