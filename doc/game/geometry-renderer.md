# Geometry renderer

The geometry renderer draws one model of the world: it selects the level of detail, transforms the
vertices into camera space, and runs the model's face stream. The original is `render3d.inc`
(`bb3e..c3d6`), `transform3d.inc` and `plot.inc`.

The comments of `src/r_render3d.c` list the opcodes of the face stream, and `src/s_entity.h` has the
layout of a model. [`divide-unwind.md`](divide-unwind.md) describes the handling of projection
overflow.

## Constraints

- **There are two ways to draw a mesh, and their vertex data differ.** A mesh that may reach the
  near plane keeps its vertices in the camera's space, and each face is clipped and projected as it
  is drawn. A mesh further away has its vertices projected once, as they are transformed. Never let
  one read the other's vertices.
- **A model's own data is trusted.** Nothing checks an operand, an offset or a count while drawing.
- **A vertex number in the face stream is already a byte offset**, six bytes a vertex (`c23f`). It
  is added to the vertex array as it is.
- **Rounding is part of the picture.** The multiplies keep a chosen word and drop the rest, the
  divides truncate, and the 24-bit sums discard a byte. "The same" formula in wider arithmetic moves
  pixels.

## Drawing commands

- A point (code `20h`) is a colour, a vertex and a radius, five bytes. Its circle's radius is that
  number divided by the depth.
- A line (code `1ch`) uses its colour byte as it is. Polygons and points use theirs as an index into
  the 34 colour pairs at `Seg2:09b8..09fb`.
- Colour indices 32 and 33 fill with a pattern and keep the background between its pixels. Index 32
  (the pair `20h, 20h`, `plot.inc` `0e1e`) draws black at every odd X of the odd rows. Index 33
  (`1fh, 1fh`, `0dd8`) draws white where X + Y is even. The models use both.
- A level of detail whose vertex count byte is `ffh` is a two-pixel dot, in the colour that follows
  the byte. It is not the colour of the model's own two-pixel dot, `ModelDescriptor.dot2_pixel`.

The shapes have some properties that a new version of them would easily lose: which end a clipped
edge is anchored to on each side, negative slopes in one's complement, a fraction that starts at
`80h`, spans that leave out their last pixel, and circles of radius 4, 28 and 168 whose upper half
has one row wider than the lower, because the two ends of the circle's table overlap on the stack.

On adapters other than a VGA the game replaces the colour pairs and uses further kinds of fill.

## In this port

The code is in `src/r_render3d.c`, with the lines, circles and polygons in `src/v_video.c`.

| Port | Original |
|---|---|
| `GeometrySelectLod` | `SelectLodAndRenderMesh` `bb91..bbf2` |
| `TransformVertices` | the near and far `RenderDirectMesh`, `RenderOrientedMesh` and `RenderOrientedPlanarMesh`, `bc31..c163` |
| `ComposeObjectMatrix` | `ComposeObjectMatrixFar`, `ComposeObjectMatrixNear`, `20fe..23b2` |
| `RunMeshFaceStream` | `c163..c3d6` |
| the near plane | `ClipAndProjectPolygon`, `ClipEdgeToNearPlaneAndProject`, `23b3..2545` |
| lines, circles, polygons | `plot.inc` `033d..0a71`, `0c33..0c9c` |

The records `Entity`, `ModelDescriptor`, `ModelLodEntry` and the vectors keep the original's layout,
which compile-time checks hold.

- `g_renderer` holds the vertices, 200 at most and 12 bytes each for a near mesh, and the 16 corners
  of a face. It is static because it is larger than the 2 KiB stack.
- An unknown opcode stops the face stream, with `kRendererMalformed`.
- Only VGA is drawn (D018 in [`design.md`](../port/design.md)). The flight refuses to start on
  another adapter, so nothing in the renderer tests for it.

### Tests

The tests also check the properties of the shapes listed above. `tests/render3d_test.c` takes its
expected values from the original:

- the signed comparisons that pick a level of detail;
- the exact multiply, add and drop-a-byte steps of `RenderDirectMeshFar`, and the near mesh's
  projection by the vertex's depth;
- a triangle that crosses the near plane, against the 24-bit steps of
  `ClipEdgeToNearPlaneAndProject`;
- the point record read at `c27c..c29e`;
- the pixels of circles and polygons, recorded while the original's `DrawFilledCircle` and
  `DrawPolygonFromPoints` ran.

No test holds a picture that the C drew. There is no whole-frame comparison with the original. One
would have to be captured from the original, and never be updated to follow the port.
