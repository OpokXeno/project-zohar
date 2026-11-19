# Rendering (zr)

The rendering module `zr` turns what a game draws into pictures in the program's window. The three games ran on the same console, so they all describe their pictures in the console's drawing model: a picture of 512 x 448 pixels, positions with four fraction bits, a 24-bit depth buffer in which larger values are nearer, blend equations of the form `(A - B) * C + D`, an alpha test with an action for the pixels that fail it, a mask bit at the top of each pixel's alpha, and an alpha scale on which 128 means 1.0. `zr` takes frames given in those terms and maps them onto a modern graphics card. Nothing in the module builds or reads the console's command packets.

The module serves every game, and its interface is the same for all three.  The [scene renderer](render-scene.md), which places and lights 3D models, implements the vertex and lighting model of the games' model libraries and is shaped by Episode I's model library. How Episode I's drawing code calls the module is described in [Episode I: rendering](../x1/rendering.md).

[← Back to the index](README.md)

## Three layers

The module has three layers, each with its own header. The lowest knows the graphics library and nothing of frames. The middle one knows frames and the console's drawing model and nothing of models. The top one knows models and nothing of the graphics library.

| Layer | Header | Implementation | What it does |
| --- | --- | --- | --- |
| Device layer | `zr_gpu.h` | `base/render/gpu/zr_gpu.cpp`, `base/render/gpu/shaders/*.wgsl` | Rasterises screen-space vertices with states given in the console's terms, runs compute passes, presents a picture in the window |
| Render services | `zr.h`, `zr_effects.h`, `zr_views.h` | `base/render/services/zr_frame.cpp`, `zr_effects.cpp`, `zr_views.cpp` | The context and its frames, the 2D interface, world effects, layers, captures, the auxiliary target, runtime images, internal resolution, the extra outputs, the render thread, presentation, picture reads, the debug views |
| Scene renderer | `zr_scene.h` | `base/render/services/zr_scene.cpp`, `zr_scene_history.cpp`, `zr_vstage.cpp` | Reads converted models and texture sets, decides which blocks each view draws, runs the vertex stage of each model block, hands triangles to the frame |

The split keeps each concern in one place. A game never calls the device layer: it builds frames through the services and the scene renderer, so the rules of the console's drawing model are written once, in `zr_frame.cpp`, and every caller gets them. The device layer is the only code that includes the graphics library's header, so a change of library or of library version touches one file. The debug panels (which the code calls the overlay) and a few tools use the device layer directly, for textures of their own. The **overlay** in this module's terms is the list of interface triangles that the debug panels, the settings page and the launcher draw in the window: the render services draw it over each presented picture and never into the game target. The device layer is described in [The device layer](render-device.md), the scene renderer in [The scene renderer](render-scene.md), and the per-pixel data that both write beside the picture in [Per-pixel outputs and the frame before](render-outputs.md).

The diagram shows who calls what. The game module talks to the two upper layers, and both of them reach the card only through the device layer.

```mermaid
flowchart TD
    G[Game module] -->|frames, 2D draws, captures, images| S[Render services zr.h]
    G -->|draw items| SC[Scene renderer zr_scene.h]
    SC -->|screen-space triangles, compute work| S
    S --> D[Device layer zr_gpu.h]
    O[Debug panels] -->|interface list| S
    O -->|interface textures| D
    D --> W[wgpu-native]
    W --> V[Vulkan, Metal, Direct3D 12 or OpenGL]
```

## One graphics library

The device layer runs on wgpu-native, a C library that offers one graphics interface over Vulkan, Metal, Direct3D 12 and OpenGL, with shaders in one language (WGSL). The build fetches one pinned version of its prebuilt binary for each supported system and checks it by hash (`cmake/Dependencies.cmake`). The project uses this one library rather than its own backend per system interface: there is one code path to write and to check, the shaders are written once, and every system the program runs on uses the same code that is tested on Linux. The setting `video.backend` (or `--backend`) only tells the library which system interface to prefer. A choice that cannot start falls back to the library's own choice with a line in the log.

## The context and its frames

A **context** (`ZrContext`, from `zr_context_create`) owns the device, two game targets, one depth and mask target, the extra outputs of the game target, the capture slots and the auxiliary targets. A **game target** is the texture a frame draws into: the picture the game sees as its frame buffer. A context is created with a window to present into, or without one for runs and tools that only read pictures back.

A **frame** (`ZrFrame`) is built on a game thread between `zr_frame_begin` and `zr_frame_submit`. The calls in between do not touch the card. They append to the frame's own arrays: converted vertices, indices and a list of commands (clear, draw, capture, begin and end of the auxiliary target). `zr_frame_submit` hands the arrays over, and the frame is executed later, on the render thread, into the game target. The arrays of an executed frame are kept and handed to the next frame begun, so a running game does not grow its buffers again every frame.

The context alternates between its two game targets. A frame starts from a copy of the picture the frame before it left, as drawing into the same buffer did on the console, and the very first frame starts from black. A game that clears its picture each frame does so itself with `zr_clear`.

### What a game draws in one logic frame

A logic frame (one step of the game) gives one frame. Within it the game:

- Sets a state with `zr_2d_set_state` and draws 2D primitives with it: sprites, triangle lists, indexed triangles, strips, fans and lines (`zr_2d_*`), in the pixels of the 512 x 448 picture with four fraction bits.
- Draws 3D models through the scene renderer, which runs their vertex stage and then draws their triangles through the same path as the 2D calls.
- Copies the picture at some point into a capture slot (`zr_target_capture`) and draws captures back over the picture with `zr_fx_draw_capture` and `zr_fx_draw_capture_rects`, which is how screen transitions, blurs and trails are made.
- Sends a stretch of draws to an off-screen auxiliary target (`zr_target_aux_begin`, `zr_target_aux_end`), whose picture later draws sample with `ZR_TEXTURE_AUX`.
- Creates and updates runtime images (`zr_image_*`): decoded pictures, movie frames and textures the game generates.

Draw order inside a frame is the order of the calls. The game's own drawing coordinates may have another origin: the caller subtracts the drawing origin, so that 0 is the top left pixel of the picture.

A **state** (`ZrState`) holds everything a draw needs in the console's terms: one of the named blend equations (`ZR_BLEND_*`, each a fixed choice of A, B, C and D) with its fixed share, the depth test and depth write, the alpha test with its reference and the action for pixels that fail it, the mask write and mask test, the colour write mask, the texture function, texture filter and wrap, fog and scissor, and the texture: a runtime image, a capture slot or the auxiliary target. `zr_state_default` gives the console's reset values: opaque, no tests, everything written.

### From a state to card draws

A card draws with one fixed pipeline per draw call. Some console states need more than one. `expand_state` in `zr_frame.cpp` turns a state into one to four **variants**, each a pipeline description and a block of draw parameters:

- A state whose failing pixels still write something (colour only, depth only, or colour without alpha) becomes two draws: one with the alpha test, and one with the inverted test and the writes of the fail action.
- A mask write taken from the source alpha becomes two draws, one for the pixels whose alpha is 128 or more (the mask is set) and one for the rest (the mask is cleared).
- The additive and subtractive equations, and factors above 1.0, scale the source colour in the fragment stage and blend with a factor of one, because a normalised target cannot hold a factor above 1.0.

Before a variant is recorded, `draws_nothing` checks whether it can reach a pixel at all. When every vertex alpha and every texel alpha falls on the failing side of the alpha test, the variant is left out. This is common in the games' drawing, where a state's second draw for failing pixels often has nothing to draw.

### Joining adjacent draws

Many consecutive calls of a game use the same state on vertices that follow each other in the frame's arrays: the characters of a line of text, the strips of one model, the particles of an effect. Each would otherwise cost a draw call. Two levels join them. When a frame records a draw whose state, texture, sampler and parameters equal those of the draw just before it, and whose vertices continue where that draw's vertices end, the earlier draw is extended instead of a new one being added (`emit` in `zr_frame.cpp`). The device layer makes the same test again on the draws it is given (`record_draw` in `zr_gpu.cpp`), so draws that become equal only after the mapping are joined there too. `zr_2d_set_state` with an unchanged state keeps the variants already expanded. The counters of the device layer (`ZrGpuStats`) show draws given and draw calls encoded side by side. A draw never continues one of another layer, or one that differs in whether it carries surface records for the extra outputs or writes the outputs that describe a surface. While the debug views keep a frame, draws of different scene items or different pick tags are not joined either, so that the views can name each one.

### Layers

A game's frame mixes kinds of drawing in an order of its own: the 3D scene, effects that stand in the world, text and windows, and passes over the whole picture such as fades. The order of the draws does not tell them apart, and code that reads a frame rather than its picture (the pick tool, the render views, the extra outputs) needs to know which is which. Every draw recorded in a frame therefore belongs to a **layer**, the layer that was current when it was recorded:

| Layer | What it holds |
| --- | --- |
| `ZR_LAYER_SCENE` | The 3D scene and what the game draws within it. A frame starts in this layer |
| `ZR_LAYER_EFFECTS` | Effects that stand in the world: particles, trails, effect objects |
| `ZR_LAYER_INTERFACE` | Text, windows, menus, gauges and other drawing anchored to the screen |
| `ZR_LAYER_POST` | Passes over everything drawn before: fades, line mixing, cross-fades |

The game marks layers with `zr_frame_layer_begin(frame, layer)` and `zr_frame_layer_end(frame)`, and `zr_frame_layer` tells the current one. Marks nest: an end returns to the layer that was current at its begin, so a helper can mark its own drawing without knowing the caller's. Up to 8 marks can be open at once. A begin beyond them still counts for its end but changes nothing, an end without a begin is ignored, and both accept a null frame, so code that draws without a frame needs no test. A layer can be entered and left several times in a frame.

The marks change no pixel: the picture is drawn in the order of the draws, whatever their layers. Each draw keeps its layer, and the render views and the pick tool show it. A game may also give 2D draws a **tag** (`zr_frame_set_tag`), a number of its own choosing that names the pass a draw comes from. The pick tool asks the game to describe a tag only for draws of the scene layer, since outside it the layer already says what the draw is.

### Execution

The flow below follows one frame from the game thread to the window.

```mermaid
sequenceDiagram
    participant Game as Game thread
    participant Frame as ZrFrame
    participant Render as Render thread
    participant Card as Device layer
    Game->>Frame: zr_frame_begin
    Game->>Frame: states, 2D draws, scene items, captures
    Game->>Render: zr_frame_submit (waits for the frame before)
    Render->>Card: image uploads, copy of the last picture
    Render->>Card: compute passes of the scene renderer
    Render->>Card: one pass, the frame's commands in order
    Render->>Card: present the picture with the overlay
```

`ZrContext::execute` writes the image work recorded before the frame, copies the last picture into the target the frame draws into, runs the scene renderer's compute passes when the vertex stage is on the card, and then walks the frame's commands in one render pass. A walk over the commands before that marks which passes on the game target hold a draw that writes the extra outputs, so that only those passes attach them (see [Per-pixel outputs and the frame before](render-outputs.md#passes-and-what-they-cost)). A capture ends the pass, copies the target into the slot and opens the pass again. The auxiliary target opens a pass on its own texture. When the frame is done the picture is presented, or the work is flushed in a context without a window.

## World effects

Particles, ribbons that trail behind a moving point, and the lines and squares of effect objects stand in the world, but they are not models: on the console the games projected their points to the screen themselves with the vector unit and drew them as 2D primitives. `zohar/zr_effects.h` takes that projection into the render services. The game hands each primitive with its points in the world, or in a placement of its own, and the scene view whose camera it is seen through (`ZrViewParams`), and the services compute the screen positions. The base then knows, for every effect vertex as for every scene vertex, where it lies and through which camera it was seen, which it uses to give the vertex its position in the frame before (see [Per-pixel outputs and the frame before](render-outputs.md#world-effects)).

The projection must give the positions the game computed, to the bit, because an effect that moves by a sixteenth of a pixel against the scene shows. The services therefore follow the order of operations of the console's vector unit: every product rounded on its own and the sums taken left to right, a division by zero giving the largest finite value with the quotient's sign, and the conversion to sixteenths of a pixel truncated toward zero and saturated. The calling thread must be in the float mode of `zrt_float_mode_enter`, as for `zr_scene_draw` (see [Threads, clock and float mode](runtime.md)). There are two kinds of primitive, each with the games' rules for points outside the view:

| Primitive | Call | Rules |
| --- | --- | --- |
| Quad | `zr_effect_quad` | Four corners in a space of their own and a placement matrix that takes that space to the world. The product of the placement and the clip matrix is formed first, then each corner goes through it. A corner is outside when x, y or z exceeds the magnitude of its w, and a quad with a corner outside is dropped whole. Each corner is divided by its own w and keeps q = 1 / w for its texture. With `ZR_EFFECT_FACING`, a sprite that faces the camera, every corner is divided by the first corner's w and q is 1. The depth is clamped to 0 to 16777215 |
| Strip | `zr_effect_strip` | Points in the world, each through the clip matrix and divided by its own w. A point is outside when x, y or z of the divided point lies beyond -1 to 1. A triangle is drawn only when its three points are inside: a strip with no point outside is drawn as a strip, one with points outside as the triangles that remain. With `ZR_EFFECT_LINES` the points are a line strip whose segments are drawn when both their points are inside. With `ZR_EFFECT_DROP_ANY` a strip with a point outside is dropped whole. q is 1, and the depth keeps its low 24 bits |

A primitive that draws something sets its state first, as `zr_2d_set_state` would (a null state keeps the frame's 2D state), and one that draws nothing leaves the frame's state as it was, so a primitive that drew nothing does not change how the 2D draws after it are drawn. The draws take the frame's current layer. `zr_effect_project_quad` and `zr_effect_project_strip` give the screen positions without drawing, which the tests use to compare them with a game's own arithmetic.

## The render thread

The program always creates its context with a render thread (`ZrContextDesc.threaded`, set in `app/session.cpp`), and there is no setting to turn it off. Tests and tools may create a context without one, and frames are then executed inside `zr_frame_submit`.

The rule is **one frame in flight**. `zr_frame_submit` hands frame N over once frame N-1 has been executed and presented, and returns before frame N is drawn. The game builds frame N+1 while the render thread draws frame N, and never runs further ahead, so a picture is shown no later than it would be without the thread and the game's timing is unchanged. The header `zr.h` states the rules a caller must keep:

- Once submitted, a frame owns everything it references: its arrays, the image work recorded before it and its scene slot. A runtime image given to `zr_image_destroy` lives until the frame after it has been executed.
- Every call that reads a result (`zr_target_read`, `zr_target_read_from`, `zr_context_read_window`, `zr_context_resolution`) and every call that changes what the render thread reads outside a frame (`zr_context_resize`, `zr_context_set_overlay` with a list, `zr_context_set_debug_geometry`) first waits for the submitted frames. It therefore sees the picture it would see without the thread.
- No frame may be submitted from another thread while such a call runs. The program meets this because its threads take turns (see [Threads, clock and float mode](runtime.md)): these calls are made in the main thread's turn, while the game's threads wait.

The render thread executes each frame in the float environment (rounding and flushing mode) of the thread that submitted it, which is copied into the frame at submit, so any arithmetic done on the render thread for a frame rounds as it would on the game thread.

Three switches act at the boundary between frames. `zr_frame_hold` keeps showing the last picture while frames are still executed: a held frame draws into the game target, which reads and captures see, but the window shows the picture from before the hold. `zr_context_present_last` shows the last picture again with the current overlay while the game submits nothing, which keeps the debug panels alive while the game is paused. `zr_context_set_present_min_interval` lets frames that come too soon after the last present be drawn without being shown, which the program uses when the game runs faster than normal speed so that it does not wait for every refresh of the display.

## Internal resolution

The console drew a 512 x 448 picture, and by default so does the program. The **internal resolution** is the size in pixels of the game target. Raising it does not enlarge a finished picture: every draw, 2D and 3D alike, is rasterised at the target's own size, so edges are finer and the textures show their own detail. The game never learns the size. It keeps drawing in the 512 x 448 drawing space, and the device maps that space onto the whole target (`zr_gpu_texture_set_space`).

`zr_context_set_resolution` chooses the size: `ZR_RESOLUTION_ORIGINAL` for 512 x 448, `ZR_RESOLUTION_WINDOW` for the size of the picture's rectangle in the window (followed when the window or the scale mode changes), or a size in pixels. It applies from the next frame begun. The picture is meant for a 4:3 display, the proportions `ZR_PICTURE_ASPECT_X` to `ZR_PICTURE_ASPECT_Y`, so a size given by its lines takes the width that gives 4:3 with square pixels (`zr_resolution_for_lines`). `zr_resolution_choose` keeps the result within the device's largest texture side (at most 8192) and within `ZR_RESOLUTION_MAX_PIXELS` (3840 x 2880) in all, reducing it in proportion with a line in the log. A size the card cannot make, because it refuses the textures or runs out of memory, gives the original size and a line in the log, and is not tried again until another size is chosen.

When the size changes between frames, the two game targets and the capture slots are drawn again at the new size with linear filtering (`scaled_copy`), so the next frame still starts from the last picture and the effects that read captures still find them. The depth and the mask start cleared.

## Wider pictures

The original picture is 512 drawing units wide for a 4:3 display. A wider picture keeps its 448 lines and the shape of its pixels and has more columns: 614 units for 16:10, 682 for 16:9, 910 for 21:9 and 1366 for 32:9 (`zr_picture_width_for`). The original's 512 units lie in its middle, and it runs `E` units further on each side. Nothing is scaled to fill it. The width is part of the present options (`ZrPresentOptions.picture_width`), a frame takes it when it begins, and the game target, the captures, the internal resolution and the picture's place in the window follow it (`zr_resolution_for_picture`, `zr_present_rect_wide`). The original width gives every value of the original picture.

A game reads the width of each frame it builds (`zr_frame_picture_width`) and widens its own cameras, also when the option changes while it runs: the scene shows more to its sides at the same vertical field of view, and the views give the drawing coordinate of the wide picture's left edge as their origin.

2D coordinates stay those of the original picture. An **anchor** says where they lie in the wide one, named by the state of a draw (`ZrState.anchor`) or set for the draws that follow (`zr_frame_set_anchor`):

| Anchor | Placement |
| --- | --- |
| `ZR_ANCHOR_CENTRE` | In the middle, as given. The default |
| `ZR_ANCHOR_LEFT`, `ZR_ANCHOR_RIGHT` | As far from that edge as from the original picture's edge |
| `ZR_ANCHOR_SPAN` | Each vertex by its side, so a bar across the original picture runs across the wide one |
| `ZR_ANCHOR_FILL` | Scaled about the middle to cover the whole width: for a fade or a fill, which has no shape to distort |
| `ZR_ANCHOR_PICTURE` | Coordinates of the wide picture itself, 0 at its left edge: for a caller that works from the picture's width |
| `ZR_ANCHOR_COVER` | Each vertex by its side to the picture's own edge: a copy of the picture drawn back a little off its place covers the wide picture and keeps that distance in pixels |

The scissor of a state is placed by the same rule. The edge anchors go as far as the interface width allows (`ZrPresentOptions.interface_width`): with the middle 16:9 on a 32:9 picture the interface stays there, and what an edge anchor places beyond that width is not drawn, as a window that waits off the side of its screen is not seen on the original picture.

### What scales and what stays

The table lists how each part of the drawing behaves at a raised internal resolution.

| Part | At a raised internal resolution |
| --- | --- |
| Triangles, strips and fans | Rasterised at the target's size from the same positions |
| 3D positions | The scene renderer keeps the fraction of each screen position instead of cutting it to sixteenths of a pixel, so models move smoothly between pixels |
| Lines | Drawn as a band one picture pixel wide (a quad of one unit of the drawing space), so they keep their width on screen. The card's own lines would be one target pixel wide |
| Sprites whose texels map one to one onto picture pixels | Kept as whole texels on whole picture pixels (`unit_texels`), see below |
| Scissor rectangles | Given in the drawing space and converted to the target pixels whose samples fall inside |
| Capture slots | Made at the target's size, so effects that redraw the picture keep its detail |
| Auxiliary target | Made at its requested size times the game target's scale (at most 8192 a side), with the requested size as its drawing space |
| Texture coordinates and textures | Unchanged: a texture keeps its own resolution |
| Point sampling | A sampling bias per direction (`zr_gpu_tie_bias`) settles samples that fall exactly on a texel border, as at the original size |
| Reads by the game (`zr_target_read`) | In picture pixels: for each picture pixel, the target pixel whose sample lies nearest to that pixel's own sample point (`zr_target_pixel`), without filtering |
| Picks of the debug tools | In picture pixels, read the same way |

The sprites need the special case because of how the console's rasteriser assigned texels. Many 2D sprites, font glyphs among them, reach one texel per pixel at the original size with a texture span one texel longer or shorter than the sprite, or with edges half a pixel off the pixel grid. At 512 x 448 nobody sees the difference. At a larger size the same coordinates would squeeze a texel out, repeat one, or let the neighbour in a texture atlas bleed into the edge. `unit_texels` in `zr_frame.cpp` recognises a sprite whose pixels each took exactly one texel (in order or mirrored), places its edges on the borders of the picture pixels it covered, and sets its coordinates to exactly one texel per picture pixel. Every texel then covers the target pixels of its own picture pixel and nothing else. A sprite drawn with linear filtering keeps the coordinate of its first pixel's sample instead.

## Depth, the mask and alpha

The game target's depth and mask target uses a depth format of at least 24 bits with an 8-bit stencil (`ZR_GPU_FORMAT_DEPTH24_STENCIL8`). The games compute their depth as 24-bit integers from 0 to 16777215, with larger values nearer, and compare with greater-or-equal and greater tests. The device layer divides each value by 2^24 before it reaches the card, which keeps every 24-bit value exact, so two surfaces the console saw at the same depth are at the same depth here too, and decals drawn at a surface's depth do not flicker.

The **mask bit** is the top bit of each pixel's alpha in the console's frame buffer. A draw can set or clear it on the pixels it writes, and a later draw can be limited to pixels where it is set or clear. The games use it to mark areas of the picture for later passes. A colour target cannot test its own alpha this way, so the mask lives in the stencil buffer, and the state's mask write and mask test become stencil operations. A clear writes the top bit of its alpha byte to the mask.

Alpha follows the console's scale, on which 128 is 1.0 and values above 128 are possible in vertex colours and textures. A runtime image stores the alpha byte as it is. A target stores alpha with 1.0 for 128, and the draw shader brings a target's alpha back to the console's scale when a capture or the auxiliary target is used as a texture. Reads of a target give 255 for the console's 128.

## Presentation

Presentation draws the game target into a rectangle of the window, then the overlay and any debug geometry, and shows the result. `zr_context_set_present` takes the options of `ZrPresentOptions`.

The game target's pixels are meant for a 4:3 display, so at 512 x 448 they are 7/6 times wider than tall. The **scale mode** decides the rectangle: `ZR_SCALE_FIT` takes the largest 4:3 picture that fits, `ZR_SCALE_INTEGER` takes whole factors only in the proportions of `integer_aspect`, `ZR_SCALE_SQUARE_PIXELS` takes one whole factor in both directions (an 8:7 picture), and `ZR_SCALE_STRETCH` fills the window. A window too small for a whole factor gets the fit picture. The space around the picture is black. `zr_present_rect` computes the rectangle for a window size, and `zr_context_picture_rect` does it with the current options, which the debug tools use to map the mouse to picture pixels. At another internal resolution the target is shown in the same rectangle.

The **filter** resamples the target into the rectangle: nearest, linear, or sharp. The sharp filter enlarges each direction by the largest whole factor as nearest sampling would and does the rest linearly, which keeps pixel edges crisp without the uneven widths of nearest sampling at factors that are not whole.

The **line blend** reproduces a feature of the console's display: two display circuits read the same picture one line apart and their outputs are mixed, which calms the flicker of an interlaced picture. A game sets it with `zr_frame_line_blend` (the lines and the share), and `ZrPresentOptions.line_blend` shows it as the game sets it, never, or always. It is applied only at presentation, so captures, reads and the run's picture hash never see it. At a raised internal resolution the copy moves by the same distance on screen.

**Vsync** chooses among the graphics library's present modes (`zr_gpu_present_mode_choose`): off prefers immediate, then mailbox, then the plain queue, adaptive prefers the relaxed queue, and on is the plain queue, which every device has. The **frame limiter** spaces presents by at least one display field of the game on a schedule that does not drift, through the pacer of `zp_pace.h` (see [Window, events, time and pacing](platform.md)). It keeps pictures evenly spaced when the display does not wait. The game's own speed never depends on these choices: its frame clock paces it (see [Threads, clock and float mode](runtime.md)).

When the window's surface changes under the device (a resize, a change of display), a present is skipped and the surface is set up again. `zr_context_take_present_intervals` hands the times between presents to the program's performance panel.

## Picture reads and captures

Reads wait for the submitted frames and return RGBA bytes row by row from the top. `zr_target_read` is for the game's own reads of its picture, in picture pixels whatever the internal resolution. `zr_target_read_from` and `zr_target_size` address a source in its own pixels:

| Source | What it reads |
| --- | --- |
| `ZR_SOURCE_FRAME` | The game target of the last executed frame |
| `ZR_SOURCE_SHOWN` | The picture on screen: the last frame that was not held |
| `ZR_SOURCE_CAPTURE` | A capture slot, by index |
| `ZR_SOURCE_AUX` | The auxiliary target used last |
| `ZR_SOURCE_VIEW` | The picture of the debug views while one is on, else the picture on screen |

`zr_target_read_output` reads one of the extra outputs the last executed frame left beside the game target, as stored (see [Per-pixel outputs and the frame before](render-outputs.md#reading-the-outputs)). `zr_context_read_window` reads what the window shows, overlay included, without presenting. The program's `--capture` reads `ZR_SOURCE_VIEW` at the target's size, `--capture-window` reads the window, the problem report saves the window, and the state hash of an automated run always reads `ZR_SOURCE_FRAME`, so neither the overlay nor the debug views change it (see [Automated runs](../guide/automated-runs.md)).

## Runtime images

`zr_image_create`, `zr_image_update` and `zr_image_destroy` manage RGBA pictures with alpha on the console's scale. They may be called from a game thread at any time: the pixels are copied, and the upload or release is done with the next frame executed. A destroyed image is released only after the frames that drew it have been executed. The scene renderer creates the images of its texture sets through the same calls.

## Settings

The module registers no settings of its own. The program's display options in `app/display.cpp` feed `ZrContextDesc`, `ZrPresentOptions`, `zr_context_set_resolution` and the vertex stage. The window's own keys (mode, size, place, display) are described in [Running the program](../guide/running.md).

| Key | Default | Values and meaning |
| --- | --- | --- |
| `video.backend` | `default` | `default`, `vulkan`, `opengl`, `metal`, `dx12`: the system interface the graphics library prefers. Read at start |
| `video.resolution` | `original` | The internal resolution: `original` (512 x 448), `240p`, `480p`, `720p`, `1080p`, `1440p`, `4k` (that many lines at 4:3 with square pixels, for example 1440 x 1080 for `1080p`), `window` (the picture's rectangle). Also `--resolution` |
| `video.scale` | `fit` | `fit`, `integer`, `square-pixels`, `stretch` |
| `video.integer_aspect` | `4:3` | `4:3`, `square`, `640x448`, `whole-pair`: proportions of the integer scale |
| `video.filter` | `nearest` | `nearest`, `linear`, `sharp` |
| `video.line_blend` | `off` | `game`, `off`, `on` |
| `video.vsync` | `on` | `off`, `on`, `adaptive` |
| `video.frame_rate` | `30` | The rate of rendered frames, see [the step service](runtime.md#the-step-service): numbered rates, `display` or `unlimited` |
| `video.frame_limiter` | `true` | At most one present per display field of the game, or per frame of a higher frame rate |
| `video.field_rate` | `console` | `console` (the console's rate) or `60`: the rate of the game's fields, which the limiter follows |
| `video.vertex_stage` | `fast` | `precise`, `fast`, `very_fast`, `compare`: where the scene renderer's vertex stage runs (see [The scene renderer](render-scene.md)) |
| `video.lighting` | `vertex` | `vertex`, `pixel`: where the scene renderer evaluates the light of lit draws (see [The scene renderer](render-scene.md)) |
| `video.shadows` | `original` | `original`, `dynamic`: the original's shadow draws, or shadow maps of the key light with the original's draws left out |
| `video.shadow_quality` | `medium` | `low`, `medium`, `high`: the side of the shadow maps, 1024, 2048 or 4096 |
| `video.shadow_strength` | 1 | 0 to 2: the factor on the darkness of 45/128 |
| `video.shadow_softness` | 1 | 0 to 2: the factor on the width of the filter at the shadow's edge |

All of them except `video.backend` apply while the program runs.

## How it is checked

The device layer, the frame services, internal resolution, the extra outputs, the world effects, the debug views and presentation have tests that draw small frames on the graphics card and compare the pixels read back with arithmetic done in the test. The projection of world effects is also compared, bit for bit, with the projection Episode I's vector functions compute, over many quads and strip points with their edge cases. The device layer's tests run once for each graphics path the machine offers, a software OpenGL rasteriser among them. Automated runs of a game compare the picture hash of the game target, which is independent of the window, the overlay and the debug views. See [Automated checks](../guide/checks.md).
