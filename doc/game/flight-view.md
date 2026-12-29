# Camera and background

This document describes the camera and the background of a frame. Before any object is drawn, the
camera is placed, its matrix is computed, and the sky, the ground and the grid of dots on the ground
are drawn. The original is `view.inc`, with the matrix of `transform3d.inc`. The frame as a whole is
in [`reading-tour.md`](../reading-tour.md), "Flight frame sequence".

## Constraints

- **An angle is `0..07ffh`, and it is a byte offset into a table of words.** An odd angle therefore
  reads across two entries. The tables hold the negative peak `8001h`. The cosine is the sine table
  read a quarter circle on, and only the angle `07ffh` takes a byte from the tangent table behind
  it.
- **Nothing checks an angle.** The callers keep it in range.
- **Every sum wraps at 16 bits, and every product keeps its high word after a shift left.** The
  matrix therefore differs slightly from the textbook one, and its axes stand in an order of their
  own.
- **`ViewSetup` runs every frame.** Only the panel's picture is remembered from one frame to the
  next, a page at a time ([`cockpit-rendering.md`](cockpit-rendering.md)).
- **The missile MFD changes the camera.** It places it with `ViewPlaceCamBehindMissile`, and nothing
  restores it. The rest of that frame then uses the missile's view.

## View modes

`ViewSetup` takes a mode (`ViewMode` in `src/r_view.h`), reads that mode's row of the viewport
tables (`ConfigureViewMode`, `a71f..a77e`) and places the camera (`a782..a8d8`):

| Modes | Camera |
|---|---|
| 0 to 3 | in the cockpit, looking ahead, back, left, right |
| 4, 10 | ahead, full screen; ahead with only the HUD |
| 11 | back, without the panel |
| 5 | behind the aircraft |
| 6, 7 | 16 units above it: to its south, always looking north, or to its north, looking south |
| 8 | above it, looking straight down |
| 9 | behind the newest live missile, 20 units closer; behind the aircraft when there is none |
| 12 | after ejecting |

F1 to F12 select the first twelve, with the exception that F10 and F11 are modes 10 and 11 and F12
is mode 9 (`ViewKeyToMode`, `9dbe..9de8`). Pressing the key of the current view does not move the
camera: it turns the text of the outside views on or off, and the choice outlasts a change of view.

After ejecting, `ViewEnterEjected` places the camera once, 100 units behind the aircraft.
`ViewDescendParachuteCam` (`a8d9..a8f3`) then only lowers it, until it is near the ground.

The cockpit code draws what lies over each view: the HUD, the rear canopy and the pilot, the outside
views' captions, the satellite's cross-hairs, or the ejected view's overlay (`a8f9..a938`). The side
views have nothing but their panel picture.

## Player aircraft model

`SceneRenderProjectPlayerAircraft` (`objects.inc` `33be..343d`) runs after the scene's objects have
been sorted, and before they are drawn. The aircraft's position and angles are brought up to date in
every view, because missiles read them. The model joins the picture only in modes 5 to 9 and 12, and
only while the player is alive.

Its shadow is the flat model of the same plane, drawn 8 units above the ground: every vertex takes
the shadow's own height. Models 0 to 3 of the first container are each plane's body and shadow
(`fly.inc` `ed40..ed4f`). Whether the gear is drawn is a flag of the body.

## Horizon

`DrawHorizonBands` (`a2f0..a45d`, with `SetupHorizonEdgeAndClip`, `a597..a60e`) clips the horizon's
line to the viewport, fills whole rows above and below it, and walks the edge with a fraction of 8
bits. When the edge is vertical, the side of the sky comes from the camera's quadrants.

The sky and the ground are patterns that are copied from video memory. `InitDitherScratch`
(`64e9..6565`) draws them into the page's spare memory at `1fc0h` and `1fc8h`, reading them loads
the adapter's latches, and a Bit Mask of 0 writes the latches out. For this reason the routine can
store to the screen with a mask that passes no CPU data. An EGA gets a checkerboard of two colours
this way. On a VGA the two patterns are the solid colours `0bh` and `0dh`.

## Ground dot grid

`ViewDrawGroundDotGrid` (`a17c..a2ef`) draws 12 rows of 12 dots, 512 units apart, around the point
below the camera. It gives a sense of speed and height over empty ground. The player turns it on and
off; it is not drawn from very high up, and its colour changes with the height. The routine steps
from dot to dot and keeps only the top 24 bits of each coordinate.

## In this port

The code is `src/r_view.c`. `CockpitRenderView` in `src/cockpit.c` draws what lies over a view.

- **Horizon.** `ViewDrawHorizon` has the planar path of the original. Only VGA is supported, where
  the sky and the ground are solid colours, so the port fills them directly and leaves the patterns
  out (D018 in [`design.md`](../port/design.md)). `PlanarFillRow` in `src/v_video.c` fills one row
  in two colours: whole bytes on each side, and one masked byte where they meet. The missile MFD's
  64-pixel view uses it too.
- **Ground dots.** The port keeps all 32 bits of each coordinate, which gives the same dots because
  each step is a multiple of 256.
- **A frame of the port's own.** `FlightFrameDrawFixed` in `src/r_frame.c` belongs to the port: the
  profile and watch images draw their frames with it, without weapons or explosions. The flight uses
  `FlightFrameDrawCombat`.

### Tests and evidence

`tests/view_test.c` checks the keys and the modes against the assembly. It also holds values that a
program, no longer kept, recorded while the original's own code ran: three matrices, three cameras,
nine rows of a horizon and one full set of 19 dots.

At that time the C was compared with the original's code over all 2,048 angles, 500 random matrices,
300 random cameras of modes 5, 8 and 10, 100 random grids, 500 random horizons at full width, and
500 random Entities through the culling. That is a record of what was done, not a test that can be
run again.
