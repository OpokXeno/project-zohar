# The device layer (zr_gpu)

The device layer is the lowest part of the [rendering module](render.md). It rasterises vertices that are already in screen space, with states described in the console's own terms: the selectors of the blend equation `(A - B) * C + D`, the alpha test, the mask bit, a 24-bit depth in which larger is nearer, alpha on a scale where 128 is 1.0. Inside, it maps those terms to pipelines of the graphics library and to a draw shader that computes the console's texture functions. It also runs compute passes, reads pictures back and presents the game picture in the window.

Its header is `base/include/zohar/zr_gpu.h` and its implementation `base/render/gpu/zr_gpu.cpp`, which is the only file of the project that includes the header of the graphics library, wgpu-native. The shaders are WGSL files in `base/render/gpu/shaders/`, embedded in the base library as string constants (`zr_gpu_shader_draw`, `zr_gpu_shader_present` and the others) by `cmake/EmbedText.cmake`. A game never calls this layer. Its callers are the render services, the scene renderer's compute stage, the debug panels, which the code calls the overlay (for the textures of their interface), and tests and tools.

[← Back to the index](README.md)

## The device

`zr_gpu_create(native_window, width, height, backend)` creates a device. With a native window handle (Wayland, X11, Win32 or Metal, from [the platform module](platform.md)) the device can present into the window. With null it is headless, for tests and tools. The backend preference (`ZR_GPU_BACKEND_DEFAULT`, `_VULKAN`, `_GL`, `_METAL`, `_DX12`) narrows the system interfaces the library may use, and default lets the library choose. `zr_gpu_get_info` gives the adapter's name, the backend in use and the largest texture side.

At creation the layer asks the adapter for optional features and records what it got: immediate data for draw parameters, drawing triangles as their edges (for the wireframe view), compute shaders with timestamps. It then makes one compute pipeline as a probe, because some drivers report compute support that the library cannot build for. It writes one line to the log with the adapter, the backend, the largest texture, how draw parameters are passed and the measured upload rate, and a second line with the compute limits.

### Errors and device loss

The graphics library validates every call it receives and reports errors through a callback. Each error is counted (`zr_gpu_error_count`), written to the log, and reported as the problem `gpu.error` to the [problems hub](problems-and-reports.md) while the detector of that name is on. A run limited to a number of frames (`--frames`) ends with an error status when any graphics error was counted, and the run report carries the count.

When the library reports that the device was lost, the layer writes a warning to the log and nothing more: there is no recovery that recreates the device and its textures. When the window's surface changes under the device (a resize, a move to another display, a driver that marks it out of date), `zr_gpu_present` skips that picture, sets the surface up again and returns `Z_ERROR_BUSY`. The next present uses the new surface.

## The recording model

Calls record work. Nothing reaches the card until `zr_gpu_flush`, `zr_gpu_read` or `zr_gpu_present`, which encode the recorded commands into one submission. Recording first lets the layer join draws, choose the uploads, and keep the graphics library's objects to the encoding step.

A flush or a present also ends a frame of the device: it waits until the card has finished the submission two frames back (`kFramesInFlight`). Without that wait, a caller that never reads back, a hidden automated run for example, could queue work faster than the card runs it, and the queued uploads would grow without bound. All calls are for one thread, which in the program is the render thread.

## Vertices

A `ZrGpuVertex` is in pixels of the target's drawing space, with pixel centres on whole numbers. `z` runs from 0 to 16777215, larger nearer. The vertex shader divides it by 2^24, a power of two, so that every 24-bit value stays exact in the depth buffer. `q` is the perspective term: texture coordinates come already divided by q, together with q, as the console took them, and flat drawing uses q = 1. Colours are bytes on the console's scale. `fog` is the share of the vertex's own colour, 0 for all fog colour and 1 for none.

`zr_gpu_vertices` and `zr_gpu_indices` copy vertices and indices into the frame's streams and return where they start. The copy is made before the call returns, so the caller's arrays can be reused at once.

## Pipelines

A `ZrGpuPipelineDesc` describes everything that is fixed in a pipeline of the graphics library:

| Field | Meaning |
| --- | --- |
| `blend_enable`, `blend_a` to `blend_d` | The blend equation `(A - B) * C + D`. A, B and D are the source colour, the destination colour or zero. C is the source alpha, the destination alpha, the fixed share FIX, or `ZR_SEL_ONE` |
| `depth_test`, `depth_write` | Always, greater or equal, greater, never |
| `mask_test`, `mask_write` | The mask bit, kept in the stencil buffer: test where set or where clear, set or clear on drawn pixels |
| `color_mask` | Colour and alpha written separately (red, green and blue always together, as on the console) |
| `topology` | Triangles, lines or points |
| `has_depth` | The pass has a depth and mask attachment |
| `view`, `polygon_lines` | A debug view of the picture replaces the colour (see [World drawing, free camera, picking and render views](debug-world-tools.md)), and triangles drawn as their edges |
| `outputs`, `output_write`, `output_source` | The extra outputs of the pass, those the draw writes, and what it writes to them (see [Extra outputs](#extra-outputs)) |

`ZR_SEL_ONE` is not a selector of the console. The console allowed source alpha and FIX above 128, factors above 1.0, which a normalised target cannot hold as a blend factor. For those states the draw multiplies the source colour by the factor in the fragment stage (`ZrGpuDrawParams.premultiply`) and blends with a factor of one. A coefficient of the form 1 + C has no blend factor at all, and the nearest state is used.

`zr_gpu_pipeline_get` returns the pipeline of a description, creating it on first use and keeping it for the device's life. `zr_gpu_pipeline_count` tells how many exist. A pipeline of a debug view that the device cannot build (some views need optional features) is kept as invalid, `zr_gpu_pipeline_valid` says so, and its draws are skipped.

## The draw record

`zr_gpu_pass_begin` opens a pass on a colour target and an optional depth and mask target, with an optional clear (`ZrGpuClear`: colour as stored, a 24-bit depth, the mask bit). Inside the pass, `zr_gpu_draw` and `zr_gpu_draw_indexed` record one draw: a pipeline, a texture or none, a sampler (linear or point, clamp or repeat in each direction), a range of the vertex or index stream, and a `ZrGpuDrawParams`.

The draw parameters are what changes from draw to draw without changing the pipeline:

| Parameter | Meaning |
| --- | --- |
| `tfx`, `tcc` | The texture function (modulate, decal, highlight, highlight 2) and whether the texture's alpha takes part |
| `alpha_test`, `alpha_ref`, `alpha_test_invert` | The test, numbered as on the console, and a flag that discards the pixels that pass instead, for the second draw of a state whose failing pixels still write |
| `fog_enable`, `fog_r`, `fog_g`, `fog_b` | Fog as a mix toward the fog colour |
| `fix` | The fixed share of the blend, 128 for 1.0 |
| `premultiply` | Scale the source colour by alpha / 128 or by FIX / 128 before blending |
| `scissor_enable`, `scissor_*` | A scissor rectangle in the drawing space |
| `texture_is_target` | The texture is a target, which stores alpha with 1.0 for 128 |

The parameters reach the shader as immediate data where the adapter offers that feature, which spares a bind group change per draw, and otherwise as blocks of a uniform buffer, each written once per distinct value. The draw records the parameters with the draw, and the layer compares each new draw with the one before it: a draw that continues the previous one (same pipeline, texture, sampler, parameters and scissor, and the next vertices in the stream) extends it instead of adding a draw call. `zr_gpu_pass_end` closes the pass. `zr_gpu_copy` copies a whole texture to another of the same size and format, outside a pass.

### The draw shader

`draw.wgsl` works on values from 0 to 255 as the console's units did. It applies the texture function, rounds the alpha to a whole number before the alpha test, mixes toward the fog colour, applies the premultiply, and writes alpha as `alpha / 128` clamped to 1.0. When the texture is a target, its alpha is brought back to the console's scale first.

With point sampling the console took the texel that contains the coordinate. When a draw maps one texel to one pixel, every sample lands exactly on a texel border, and the card's rounding could pick either neighbour. A bias of a thirty-second of a texel settles the choice. On a target whose size differs from its drawing space the samples fall elsewhere, and `zr_gpu_tie_bias` gives the bias for that scale: a quarter of the smallest step between the samples and the whole units, small enough to move no sample across a border except those that lie on one.

## Extra outputs

A pass can carry, beside its picture, **extra outputs**: per-pixel data that its draws write in colour attachments of their own. The render services use them to describe the surface each pixel of the game target shows (its motion since the frame before, its normal, its colour before light and the identity of its object). What they mean and which draws write them is explained in [Per-pixel outputs and the frame before](render-outputs.md). This section covers the mechanism.

The output of kind k is always colour attachment 1 + k, whichever other kinds the pass has, so a shader names each output by a fixed location. `zr_gpu_pass_begin_outputs(device, color, outputs, depth_mask, clear)` opens such a pass, with `outputs[k]` the texture of kind k (of the target's size, the kind's format from `zr_gpu_output_format`, made with the target usage) or null when the pass has none of that kind. `ZrGpuClear.clear_outputs` sets them to zero with the pass's clear.

Every pipeline drawn in such a pass names the same set of outputs in `ZrGpuPipelineDesc.outputs`, as the graphics library requires of pipelines that share a pass. `output_write` is a write mask per attachment: the kinds whose bit is clear keep what they hold. `output_source` says what a draw writes: `ZR_GPU_OUTPUT_ZERO` writes zero to every lane, for a surface without such data, and `ZR_GPU_OUTPUT_VERTEX` writes what the draw's vertices carry. Such a draw reads a `ZrGpuSurface` per vertex as a second vertex stream. For draws from the frame's streams, `zr_gpu_vertex_surface(device, first_vertex, surface, count)` gives the records of a range of vertices, copied at once like the vertices. Calls of one frame name increasing vertices, and a vertex never given one reads an unknown value, which is why a caller sends records only for the ranges its writing draws use. For draws from storage buffers, `zr_gpu_draw_indexed_from_surface` takes a buffer with a record for every vertex at the same place, and `zr_gpu_buffer_create_for` makes buffers in either layout.

The draw program is split into `place`, which turns a vertex into a position on the target, and `draw_color`, which computes a pixel's colour. The plain entry points, the debug views (`fs_view`) and the entry points of the outputs (`vs_outputs`, `fs_outputs`, `fs_zero`) all call them, so a draw computes the same colour with outputs or without, and the picture cannot change. The program of a pass with outputs is made per set of kinds from the draw program, with an output structure of just those kinds. `fs_outputs` takes its texel and the derivatives of the world position before `draw_color`, whose alpha test may discard the pixel, because a shader may only take derivatives where every pixel of a group still runs. A draw that writes no output in such a pass keeps the plain program with empty write masks. The debug views never have outputs.

`zr_gpu_outputs_supported(device, set)` tells whether the device can draw passes with a set of outputs. It tries once per set: a small texture of each format, and the pipelines that write from the vertices, write zeros and write nothing, under an error scope that catches what the library refuses. The OpenGL path always says no, because on one driver the library cannot build the pipelines and on the software rasteriser the draws that write zeros draw nothing at all. The render services ask for all four kinds, then for the motion alone, and otherwise go without.

`zr_gpu_read_raw` reads a texture of any colour format back as stored, `zr_gpu_format_bytes` per pixel, row by row without padding.

## Textures

`zr_gpu_texture_create` makes a texture of one of five formats with usage flags for sampling, drawing into, copying from and copying to: RGBA bytes (`ZR_GPU_FORMAT_RGBA8`), a depth and mask texture (`ZR_GPU_FORMAT_DEPTH24_STENCIL8`), and the formats of the extra outputs, two half floats (`ZR_GPU_FORMAT_RG16F`), four half floats (`ZR_GPU_FORMAT_RGBA16F`) and two 32-bit unsigned integers (`ZR_GPU_FORMAT_RG32UI`). `zr_gpu_format_bytes` gives the size of a pixel of a format, and the layer's count of texture bytes follows it. A depth and mask texture made with the sampling usage can be read by the resolve passes below, which is how the game target's depth is made readable. `zr_gpu_texture_write` writes a rectangle of pixels, and `zr_gpu_texture_destroy` frees the texture once the submitted work no longer needs it.

`zr_gpu_texture_try_create` is for large targets that may fail: it returns null when a side exceeds the device's limit or the library reports a validation or out-of-memory error while it is made, instead of letting the error count rise. The internal resolution uses it, and falls back to the original size when it fails.

Every texture has a **drawing space**, set with `zr_gpu_texture_set_space`, which starts as its own size. Draws into a target take positions and scissor rectangles in that space, and the device maps the space onto the whole texture. A target larger than its space rasterises the same drawing with more pixels. This is the whole mechanism of the internal resolution at this level: the render services make a game target of the chosen size and give it a 512 x 448 space.

## Uploads

Each frame's vertices, indices and draw parameters go to the card through streams, buffers that grow when a frame needs more and are reused frame after frame. Before writing, the layer compares the new contents with a copy of what the buffer already holds, block by block of 16 KiB, and sends only the blocks that changed (`write_changed`). A scene whose geometry did not move sends almost nothing. `ZrGpuStats.upload_skipped_bytes` counts what was left out. A frame writes the surface records of the extra outputs in ranges with gaps between them, so each stream counts the bytes it was given, not how far it was written, and the upload counters add those.

At creation the layer times one upload of a few megabytes through the path frames use. On some systems the library's upload memory lands in the small window of video memory that the processor can map, shared with other programs, and every upload then crawls. Below `ZR_GPU_SLOW_UPLOAD_MIB_S` (512 MiB/s) the layer writes a warning that says what to do. `zr_gpu_upload_timing` keeps running totals of the time spent on large writes (at least `ZR_GPU_TIMED_UPLOAD_BYTES`) on every device, which the detector `gpu.slow_upload` reads to notice the same condition while the program runs.

## Compute work

The layer runs compute shaders over storage buffers, in two forms.

The first form is for tools and tests. `zr_gpu_buffer_create`, `zr_gpu_buffer_write` and `zr_gpu_buffer_read` manage storage buffers, `zr_gpu_compute_create` builds a compute pipeline from WGSL source, and `zr_gpu_compute_run` runs one dispatch and waits for it, optionally measuring its time on the card. `zr_gpu_compute_caps` tells what the device offers: whether compute runs at all, timestamps, and the limits of buffers, bindings and workgroups.

The second form lives inside the frames and serves the [scene renderer's vertex stage on the card](render-scene.md). `zr_gpu_buffer_create_for` makes a storage buffer that draws can also read vertices or indices from. `zr_gpu_buffer_write_changed` sends only the 16 KiB blocks that changed since the last write through it. `zr_gpu_compute_record` records a dispatch in the order of the recorded work, so a dispatch recorded before a pass runs before the pass's draws. `zr_gpu_draw_indexed_from` draws with the vertices and indices of such buffers instead of the streams. `zr_gpu_readback_record` records a copy of part of a buffer that nothing waits for, and returns a ticket. A frame or two later `zr_gpu_readback_take` gets the bytes, or says they have not come yet. This is how the triangle counts of the vertex stage come back to the processor without stalling a frame.

`zr_gpu_resolve` records a full-target pass that turns a depth texture or an overdraw count into a picture for a person, for the debug views. At most four are allowed per frame.

## Presentation

`zr_gpu_present(device, game_target, desc)` runs the recorded work and shows the game target in the window. `ZrGpuPresentDesc` gives the rectangle of the window that the picture takes, the filter (`ZR_PRESENT_NEAREST`, `_LINEAR`, `_SHARP`), the line blend (a copy of the picture moved up by some rows, mixed in at a share), and an optional overlay list. The present shader (`present.wgsl`) resamples the picture into the rectangle, black around it.

The overlay is a `ZrGpuUiList`: vertices in window pixels with a texture coordinate and a colour, 32-bit indices, and commands that each name a texture, an index range, a base vertex and a clip rectangle. It is the form the debug interface library produces, converted by the [debug panels](debug.md), and the layer draws it over the picture after the resampling. `zr_gpu_present_read` draws the same picture and overlay into an image of the window's size and reads it back without presenting, for captures of the window.

`zr_gpu_set_vsync_mode` chooses a present mode for a vsync choice (`zr_gpu_present_mode_choose`, order of preference in [Rendering](render.md#presentation)) and sets the surface up again. `zr_gpu_present_mode` and `zr_gpu_present_mode_name` say which mode is in use. `zr_gpu_resize` follows the window's drawable size.

## Counters

`zr_gpu_last_stats` gives the counters of the last present or flush of any device, from any thread. `ZrGpuStats` holds draws given and draw calls encoded after joining, passes, pipeline, bind group and scissor changes, distinct parameter blocks, bytes uploaded and bytes skipped, textures and their size, the layer's own buffers, the upload rate measured at creation, the compute dispatches, and the time on the card of the last timed span of dispatches (one or two frames late). The Scene debug panel shows them.

## Environment variables

The layer reads a few environment variables that exist for diagnosis and for tests of rarely taken paths. A player never needs them.

| Variable | Effect |
| --- | --- |
| `ZOHAR_GPU_VALIDATION=1` | Turns on the system's own validation layers in addition to the library's checks, for debugging the layer itself |
| `ZOHAR_GPU_IMMEDIATES=0` | Passes draw parameters in a uniform buffer even where the adapter offers immediate data |
| `ZOHAR_GPU_POLYGON_LINES=0` | Leaves the drawing of triangle edges off, to test the wireframe view's other path |
| `ZOHAR_GPU_OUTPUTS=0` | `zr_gpu_outputs_supported` says no to every set, to test the path without extra outputs |
| `ZOHAR_GPU_TARGET_LIMIT=N` | Refuses targets of more than N pixels in `zr_gpu_texture_try_create`, as a card short of memory would, to test the fallback of the internal resolution |

The render services and the scene renderer read their own variables, listed in [The scene renderer](render-scene.md#environment-variables).

## How it is checked

The device layer's test draws known geometry with every blend equation, depth test, alpha test, texture function and the mask, on each graphics path of the machine (the default, Vulkan, OpenGL and a software OpenGL rasteriser), and compares the pixels read back with arithmetic done in the test. It also draws one frame with and without extra outputs, checks that the pictures are equal, and reads the outputs and a sampled depth back. A path the machine lacks is skipped. Details are in [Automated checks](../guide/checks.md).
