# Per-pixel outputs and the frame before

A finished picture tells the colour of each pixel and nothing about what lies behind it. Beside the picture of the game target (the texture a frame draws into), the render services keep five **extra outputs**: per-pixel images that describe the surface each pixel shows. The **motion** output says how far that surface moved on the screen since the frame before, the **normal** output which way it faces in the world, the **base colour** output its colour before lighting, and the **id** output which object it belongs to, and the **reflect** output how much of the scene it mirrors. They exist so that code which works on a finished picture, a debug picture, a test or a pass of its own, can learn for every pixel what surface it shows and where that surface was a frame earlier, without asking the game.

The game draws exactly as it would without them. The outputs are written by the same draws that write the picture, from data the base computes beside the vertex work it already does, and the picture's pixels are the same with the outputs present or absent. The motion output needs to know where each vertex was in the frame before, which the base works out itself: it keeps a short record of what moved each scene item in the last frame, pairs the items of two frames by keys the game gives them, and knows from the cameras' records when a picture does not follow on from the one before. All of this serves every game, because it is built on the draw items and scene views that every game's model library hands to the [scene renderer](render-scene.md), and the frames of the [render services](render.md).

[← Back to the index](README.md)

## The five outputs

Each output is a texture of the game target's size, made and remade with the [internal resolution](render.md#internal-resolution), which passes of the render services can sample. The device layer attaches the output of kind k as colour attachment 1 + k of a pass, beside the picture at attachment 0 (see [The device layer](render-device.md#extra-outputs)).

| Kind | Format | What a pixel holds | Where no surface wrote it |
| --- | --- | --- | --- |
| `ZR_GPU_OUTPUT_MOTION` | Two half floats | Where the surface was in the frame before, less where it is now, in pixels of the game target | 0, 0 |
| `ZR_GPU_OUTPUT_NORMAL` | Four half floats | A unit vector in the world that faces out of the surface in x, y and z, and in w a marker that says where it came from | 0 in every lane |
| `ZR_GPU_OUTPUT_BASE_COLOR` | Four bytes | The surface's colour before light in red, green and blue, on the scale of the picture, and in alpha its class: 0.8 to 1 for a surface lit by the scene's lights (characters, enemies, mechs, objects) and 0.3 to 0.5 for one whose light is painted in its vertex colours or that has a flat colour (the places): the top of each range without fog, lower by the share the fog takes, 0.2 per full fog (`surface_class` in `draw.wgsl`) | 0 in every lane |
| `ZR_GPU_OUTPUT_ID` | Two 32-bit unsigned integers | The key of the surface's draw item, low word first | 0 |
| `ZR_GPU_OUTPUT_REFLECT` | Four bytes | In red the share of the surface's reflection strip, in green its class: 1 lit by the scene's lights, 0.5 painted | 0 in every lane |

Together they take 28 bytes per pixel beside the picture's 4, a fixed property of the formats. The reflect output is a surface output like the normal, base colour and id: the main draws write it, other depth-writing scene draws leave it, and 2D draws write 0. It is drawn only in the frames that ask for the reflections (`zr_frame_reflections`) while `video.reflections` is on. A device that cannot draw passes with all of them keeps the motion output alone, and one that cannot draw even that has none. The rest of the program works the same either way.

## Which draws write them

The outputs describe the surface that the depth buffer holds. A pixel's depth belongs to the last draw that wrote depth there, so the outputs are written by exactly those draws: every draw into the game target whose state writes depth. A draw that does not write depth, a blended scene draw, smoke, glass, an effect or most of the 2D interface, leaves the outputs as they are, just as it leaves the depth. A reader of the outputs therefore sees the same surface a reader of the depth sees.

Which outputs a depth-writing draw writes, and from what, depends on what the draw is. The scene renderer marks each draw item with a **role**, which says whether its draws are the surface itself or something that stands for it (see [The scene renderer](render-scene.md#views-and-draw-items)).

| Draw | Motion | Normal, base colour, id, reflect |
| --- | --- | --- |
| A scene item's main draw (role main) or its depth pass (role depth pre-pass) | From its vertices | From its vertices |
| Another scene draw that writes depth: a shadow made of geometry, a surface drawn again with a projected texture, a second strip of a highlight or a reflection | From its vertices | Left as they are, so the surface under it keeps its own |
| A 2D draw that writes depth | 0 | 0 |
| A clear of the picture, and the start of every frame | 0 | 0 |
| Any draw that does not write depth | Left as it is | Left as they are |
| Any draw into an auxiliary target or a debug view | None: those passes have no outputs | None |

A pixel that no surface wrote in the frame therefore reads 0 in every output. Pixels that a draw's alpha test discards are not written, as they are not written in the picture.

## The surface record of a vertex

Every vertex that a scene draw sends to the device has, beside its screen-space vertex (`ZrGpuVertex`), a **surface record** (`ZrGpuSurface` in `zr_gpu.h`): what the outputs know of that vertex. Its layout is fixed at 44 bytes, which `tests/test_layout.c` checks, because the draw shader reads it as a vertex stream.

| Field | Content |
| --- | --- |
| `previous` | The vertex's x and y in the frame before, in the same drawing coordinates as its position now, and its perspective term q there. A q of 0 or less means the vertex has no position of the frame before |
| `world` | The vertex's position in the world |
| `normal` | A unit vector in signed 16-bit fractions (32767 for 1), and in lane w where it came from: `ZR_GPU_NORMAL_VERTEX` (32767) the block's own normals, `ZR_GPU_NORMAL_TABLE` (16384) a direction of the normal table the block's vertices name, `ZR_GPU_NORMAL_NONE` (0) none |
| `base_color` | The colour the texture function takes in place of the vertex's lit colour for the base colour output, with 128 for 1.0 as in the vertex colours, and in lane w 255 for the programs that compute light and 0 for the others, the class the output's alpha gives |
| `id` | The key of the vertex's draw item, low word first |

The vertex stage fills the record as it computes the vertex, from the same intermediate values. The world position is the vertex's position after the shape blend, the joints and the mirror, taken through the item's **world matrix**: the matrix from the block's space to the world. That matrix is the item's part matrix, unless the item gives another, which the drop shadow does because its part matrix flattens the block onto the ground and the surface's place in the world is the unflattened one. The normal goes through the same steps, with its y turned over when the mirror turns the position over, then through the transpose of the inverse of the world matrix, and is brought to length 1. The stage builds that matrix from the cofactors of the world matrix's upper 3 x 3 times the sign of its determinant, which differs from the transposed inverse only by a positive scale that the normalisation removes, and which a matrix without an inverse has too.

The colour before light depends on the vertex program. For the programs that compute light, it is the vertex colour times the material colour times the multiply colour, which is what the program multiplies by the sum of its lights: the lights themselves, the ambient, the highlights and the point lights are left out. For the programs that take the vertex colours as they are, those colours are the map's baked light, so the colour before light is 128 times the multiply colour. Flat colours give 128. The draw shader then puts that colour through the draw's texture function with the draw's texel, as it does with the lit colour for the picture, without fog and without the blend.

A vertex outside the clip volume gets a record of zeros. It is never drawn, since the stage drops every triangle it belongs to.

## From the draw items to the pixels

The diagram follows the data of one frame. The game hands draw items to the scene renderer, which computes the records in the vertex stage wherever that runs. The frame keeps them, the device sends them as a second vertex stream, and the draw shader writes the outputs.

```mermaid
flowchart TD
    G[Game: draw items with keys, roles, world matrices] --> S[Scene renderer: vertex stage]
    H[Previous-frame store: the items' inputs of the frame before] --> S
    S -->|processor: vertices and surface records| F[Frame: vertex array and surface array]
    S -->|card: vertex pass writes the surface buffer| B[Card buffers]
    F -->|surface ranges of the scene draws| D[Device: second vertex stream]
    B --> D
    D --> W[Draw shader: picture and the outputs]
```

With the vertex stage on the processor, `zr_scene_draw` computes the records of each run and hands them with the run's vertices to the frame (`zr_frame_scene_indexed`). The frame keeps them in an array beside its vertices and, at execution, sends only the ranges that belong to scene draws (`zr_gpu_vertex_surface`), so 2D draws cost nothing in this stream. With the stage on the card, the vertex pass writes each output vertex's record into a storage buffer of its own, and the card's draws read it beside the vertex buffer (`zr_gpu_draw_indexed_from_surface`). The card computes these values in its own floats in both card stages, `fast` included, because they never reach the picture: the picture stays identical between the stages, and the outputs may differ by rounding.

In the draw shader the record is interpolated across each triangle. The position of the frame before is interpolated with the perspective of the frame before, the world position and the normal with the perspective of the frame now, the colour before light in screen space like the vertex colour, and the id not at all. The fragment stage computes the picture's colour with the same code as a draw without outputs, so the picture cannot differ, and then:

- the motion is the interpolated position of the frame before less the pixel's own position, or 0 when any vertex of the triangle has no position of the frame before
- the normal is the interpolated normal brought to length 1, with 1 in lane w for the block's own normals and 0.5 for a table's. Where the vertices have none, as on map blocks without normal indices, the pixel takes the plane of its triangle from the change of its world position across the target, which faces the camera, with 0.25 in lane w
- the base colour is the colour before light through the texture function, with its class in alpha (0.8 to 1 for a lit surface, 0.3 to 0.5 for a painted one)
- the id is the item's key

## Passes and what they cost

The outputs are drawn only while a reader asks for them. A reader, such as the captures of `--capture-outputs`, a test or a feature of the picture that works on them (the [improvements of the picture](render.md#improvements-of-the-picture) read the base colour, and the occlusion and the temporal anti-aliasing the motion; the bounce light reads the base colour and the normal outputs, the dynamic shadows' contact shadows the id output, and the reflections the reflect output), calls `zr_context_outputs_ask(context, kinds)` with the kinds it reads (bit k for kind k) and `zr_context_outputs_release` when it is done. The frames begun while a kind has a request draw it; once no reader asks for a kind its texture is freed, and the passes neither attach it nor write it. At 5123 x 1440 the five outputs take 28 bytes a pixel, 206 MB, and their writes cost the scene's draws a large part of their time, so a session that does not read them does not pay for them. `zr_context_outputs_ask` returns the kinds the device can draw.

Attaching four more images to a pass costs memory traffic on every pass that has them, whether its draws write them or not. Before a frame's commands are executed, `plan_output_passes` in `zr_frame.cpp` walks them once and marks which passes on the game target hold a draw that writes the outputs. Only those passes attach them. A frame is executed as several passes on the game target whenever a capture or an auxiliary target interrupts it, and the passes without a depth-writing draw, those that only draw interface or full-screen filters for example, neither load nor store the outputs.

Clears need care under that rule. The start of a frame and every clear of the picture set the outputs to zero, but the pass that opens with the clear may have no writer. The clear then waits for the next pass that attaches the outputs, which is correct because no pass in between writes them, or is taken by the frame's last pass on the game target when no later pass writes them. A pass that opens where the walk did not expect one, as when an auxiliary target could not be made, ends the frame with a pass of its own that clears the outputs, so the result is the same.

The other costs follow from the mechanisms. The processor's scene draws carry 44 bytes per vertex more, and the card's vertex pass writes the same into its buffer. The previous-frame store described below keeps, per drawn item, one matrix and the place of its view on the screen, and each list of joint matrices once per frame however many items name it. An item that did not move costs one comparison of those notes and no vertex work, and one whose joints, shape weight and mirror did not change reuses this frame's positions and repeats only the clip product, the divide and the screen. Only an item whose pose changed runs its position steps a second time.

The ambient occlusion reads only the base colour output and the depth, so turning it on does not change the vertex work on the processor or the card. At 5123 x 1440 it costs the card about 0.6 ms for its own passes, plus a little for writing the base colour in the scene passes and switching between passes. Its cost therefore grows with the number of pixels: at 480p it is too small to measure.

## Where each vertex was in the frame before

The motion output is the difference between where a surface point is drawn now and where it was drawn in the frame before. The base computes the second position itself, for every scene vertex, from what moved the item's vertices in the frame before.

### Naming an item across frames

The items of two frames must be paired first. An item's entry number in its frame cannot do it: a model entered earlier or one that leaves renumbers every model after it. The game therefore gives each draw item a 64-bit **item key** (`ZrDrawItem.key`) that names the block's geometry: the same block of the same object has the same key in every frame it is drawn, whatever else enters, leaves or is culled. The base does not know how the key is built. Episode I builds it from who entered the model, as [Episode I: rendering](../x1/rendering.md) describes.

Several items share a key: the passes of one block, its viewports, the rows of one vertex program. The store therefore names an item by four things: its key, the id of its view's camera, its pass, and how many items of the frame had the same three before it. A block's depth pass, its colour pass, its two program rows and the same block seen through two cameras each find their own notes of the frame before, whatever enters or leaves before them.

### The previous-frame store

For each item it draws, the scene renderer notes what its vertex stage takes that moves a vertex (`zr_scene_history.cpp`): the product of the part matrix and the view's clip matrix, where the view puts clip space on the drawing space, the joint matrices of a skinned item, the shape weight of a block whose shape targets blend positions, and the effective mirror. Each view with a camera notes its clip matrix and screen too. The notes of a frame are kept until the next frame, which looks its items up in them. When frames without scene views come between, or the render context changes, the old notes are dropped, since they no longer describe the frame before.

Each item then falls into one of three cases, which the scene counters count (`items_matched`, `items_camera_only`, `items_without_previous`):

| Case | Inputs of the frame before |
| --- | --- |
| The item was in the frame before, under a camera that follows on | Its own notes: its clip product, screen, joints, shape weight and mirror of then |
| The item is new, or its joints changed in number, under a camera that follows on | This frame's own inputs seen from where the camera was: the part matrix times the camera's clip matrix of the frame before, and that camera's screen. Only the camera's motion shows |
| The camera cut, the view has no camera, or the item draws into an auxiliary target (the silhouette) | None |

An item whose inputs of the frame before equal those of now is **still** (`items_still`): its vertices did not move on the screen, and its motion is exactly 0 without any computation.

### Computing the position

On the processor, `stage_previous` in `zr_scene.cpp` runs the position steps of the vertex stage again with the inputs of the frame before: the shape blend with the weight of then, the joints with the matrices and mirror of then, the clip product, the divide and the screen. Where the joints, the weight and the mirror did not change, this frame's positions before the clip product are taken as they are. The card's vertex pass does the same from a record of the frame before per item, which holds the clip product, the screen, a joint list in the frame's table of matrices, the shape weight and the mirror.

The position written is where the vertex is drawn now plus the difference between the unrounded positions of then and now. The vertex stage cuts each screen position to sixteenths of a pixel at the original resolution, as the console did, and taking the difference of the unrounded positions keeps that cut out of the motion: a model that stands still under a still camera has a motion of exactly 0, and a slow movement does not jitter by the cut.

A vertex has no position of the frame before when its item has none, when its item is still, when it lies outside the clip volume now, or when it lay behind the camera of the frame before (w of 0 or less). Every pixel of a triangle with such a vertex gets a motion of 0.

### World effects

Effects that a game places in the world, which the render services project themselves (see [Rendering](render.md#world-effects)), get positions of the frame before as well. A world effect is drawn with the camera of a scene view, and when a scene view of the frame before had a camera of the same id with the same cut count (`zr_effect_previous_view`), each vertex of the effect gets its position through that camera (`zr_effect_previous_quad`, `zr_effect_previous_strip`): the motion of the camera alone, since the effect's own movement is not known. The frame keeps these with the effect's vertices in the same array as the scene's records. World effects do not write depth, so under the rule of the outputs these positions reach no pixel.

## Camera cuts

Whatever a reader keeps of a picture from one frame to the next is valid only while the camera's view follows on from the frame before. A **camera cut** is a frame where it does not: the camera jumped, another camera took over, a new place or battle began, or the picture was hidden. After a cut there is no meaningful motion, so the items under that camera have no position of the frame before.

Every scene view carries a **camera record** (`ZrViewCamera`, described in [The scene renderer](render-scene.md#views-and-draw-items)) with a stable camera id and the caller's count of cuts. The game counts a cut wherever it knows of one. The scene renderer compares each view's camera with the camera of the same id in the frame before (`zr_scene_view_continues`), and treats the view as cut when:

- the frame before had no camera of that id, or frames without one came between
- the caller's cut count changed
- the direction the camera looks along turned by more than 60 degrees
- the camera moved its jump distance or farther, when the caller gives one
- the field of view grew or shrank by a factor of 1.25 or more

The last three are a safety net for cuts the game did not report. The scene counters give the number of cut views (`camera_cuts`) and, of them, those that only the renderer's own check found (`camera_cuts_detected`). The statistics line and the Scene panel show both, so a cut the game misses shows as a detected one.

## Reading the outputs

`zr_target_read_output(context, kind, &width, &height, out)` in `zr.h` reads an output that the frame executed last left beside the game target, as stored, row by row from the top, at the game target's size. It waits for the submitted frames first and returns `Z_ERROR_UNSUPPORTED` when the game target has no output of that kind: the device cannot draw it, or no reader asked for it. It is meant for tests and debug pictures. The program's option `--capture-outputs` writes a picture of each output beside each capture of a hidden run (see [Automated runs](../guide/automated-runs.md#captures)).

A reader needs these conventions:

- **Motion** is in pixels of the game target, x to the right and y down, at whatever internal resolution is in use. It points from where the surface is to where it was: a pixel's position plus its motion is the surface's position in the frame before. To get picture pixels of 512 x 448, divide by the target's scale. Half floats hold whole pixels exactly up to 2048 and fractions finer the smaller the motion.
- **Normal** is in the world's own axes. Lane w is 1 for the block's own normals, 0.5 for a normal table's, 0.25 for the plane of the triangle, and 0 where no surface wrote the pixel.
- **Base colour** is on the scale of the picture as a target stores it. Alpha is 0.8 to 1 for a lit surface and 0.3 to 0.5 for a painted one: the top of each range without fog, lower by the share the fog takes, 0.2 per full fog (`surface_class` in `draw.wgsl`) where a surface wrote the pixel, and 0 where none did.
- **Id** 0 means that no surface wrote the pixel. An item that keeps the key `zr_draw_item_default` gives it, the block index alone, writes 0 for its block 0 too, so a game that wants every surface told apart builds keys of its own.
- **Reflect** is four bytes: red is the share of the surface's reflection strip (the strip's blend, FIX / 128 or the strip's alpha, as a share of 255), green its class (1 lit, 0.5 painted), and 0 in both where no surface wrote the pixel. The strip's share is given to the frame by the scene renderer (`zr_frame_scene_reflect`) with each run that has a reflection strip.

### The depth of a view

The depth buffer holds, for each pixel, the stored depth D from 0 to 16777215, larger nearer, and a sampled depth is D / 2^24. To turn it into a distance a reader needs the view's projection, which the depth alone does not carry. For each different scene view with a camera, the scene renderer keeps a **view depth record** (`ZrSceneViewDepth`), and `zr_scene_last_views` gives those of the last frame, from any thread:

| Field | Meaning |
| --- | --- |
| `camera` | The view's camera record: view matrix, field of view, aspect, near and far planes |
| `region` | The pixels of the 512 x 448 drawing space the view shows: its camera's visible window without the guard band, within its scissor and the target |
| `raw_near`, `raw_far` | The stored depths of the near and the far planes |
| `perspective` | 1 when the stored depth is an affine map of clip z / w, as for the games' cameras, so that the distance below is known |
| `k`, `c` | The distance of a point along the camera's view (minus z in the camera's space) is k / (D - c) |

With these, (D - raw_far) / (raw_near - raw_far) is the usual reversed depth, 1 at the near plane and 0 at the far one. The mapping is the one the depth view of the [render views](debug-world-tools.md#render-views) derives from the view's clip matrix. Pixels whose depth a 2D draw or a clear wrote have no such meaning, and the counter `depth_writes_after_scene` of the scene statistics says whether any 2D draw wrote depth into the game target after the frame's first scene draw, so a reader knows whether the depth still holds the scene alone.

## The offset of the scene's vertices

A frame can shift its scene by a fraction of a target pixel. It takes the context's offset when it begins (`zr_frame_jitter`, set by `zr_context_set_jitter`, both internal to the render services), in pixels of its game target, x to the right and y down. The offset is added after the cut to sixteenths of a pixel, to the scene's vertices and to their positions of the frame before alike, so the motion output leaves it out. The processor adds it in the frame's scene draws, the card in the vertex pass from two words of the frame's header. 2D draws keep their place, and so does the silhouette, which draws into an auxiliary target.

The offset is 0 unless set. Temporal anti-aliasing sets it for each picture (a Halton sequence in bases 2 and 3 over 2, 4 or 8 positions, counted per picture so that it advances with the frame rate), and so does the scene renderer's test. At 0 nothing is added at all, because adding 0 would turn a negative zero into a positive one and change the bytes of the vertices. A picture drawn with an offset other than 0 is not the original's.

## How it is checked

Tests draw scene and 2D draws through the frame services with known positions of the frame before and read the outputs back, at the original and at a raised resolution, and check that the picture is the same with the outputs switched off. The scene renderer's test moves models, joints, shape weights and cameras between two frames and compares the motion read back inside every triangle with the finite difference of the vertices' screen positions computed by the test, on the processor, on the card and in the comparison, and reads the normals, base colours and ids of known blocks. See [Automated checks](../guide/checks.md).
