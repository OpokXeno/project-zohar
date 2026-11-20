# The scene renderer (zr_scene)

The scene renderer draws the 3D models of a game. On the console, the games' model libraries kept the models in memory, walked them each frame, and sent each piece to the console's vector unit, a small processor beside the main one that ran short vertex programs: it transformed the vertices to the screen, tested them against the view, computed their colour from the lights, and passed the result on to be rasterised. The scene renderer implements that vertex and lighting model. A game's model library keeps its own logic (which models are entered, their animation, their passes) and hands the renderer **draw items**, and the renderer does the work of the vertex programs and gives the surviving triangles to the frame.

The vertex and lighting model is the one the games' model libraries use, and it is a base module for that reason. Its families of vertex programs are numbered as Episode I's model library numbers them, and its models come from Episode I's converted data. The header is `base/include/zohar/zr_scene.h`, the implementation `base/render/services/zr_scene.cpp` for the processor's stage, the views and the culling, `zr_scene_history.cpp` for the notes of the frame before, and `base/render/services/zr_vstage.cpp` with the shaders `base/render/gpu/shaders/vstage_*.wgsl` for the stage on the graphics card. How Episode I's model library enters models and fills the items is described in [Episode I: rendering](../x1/rendering.md).

[← Back to the index](README.md)

## Models and texture sets

The renderer does not read the game's own model files. The converter writes, beside each model and each texture set of the game's data, a **twin**: a file in a layout the renderer reads directly, with the vertex arrays, materials and matrices of the model, or the decoded images of the texture set, little-endian (see [Episode I: disc conversion](../x1/conversion.md)). A model twin starts with `"ZMD1"` and has version 2, or version 3, whose material records are longer and also state the material kind, the blend register, the texture window and the frames of a texture animation. A texture set twin starts with `"ZTX1"` and has version 1. A twin of another version is refused with a line in the log. The repository holds no game data: the twins exist only in the data packs that the user's converter makes from their own disc.

`zr_model_open` opens a model twin by its 16-byte content key from the mounted packs, `zr_model_open_path` through the `"twin:<path>"` entry of a game path, and `zr_model_open_memory` from bytes, for tools and tests. `zr_texture_set_open` and its two companions do the same for texture sets, and `"twin:<model path>#set"` names the set embedded in a model. A texture set creates the runtime image of an index on first use (`zr_texture_set_image`), and closing it destroys its images with the next submitted frame, so frames that drew them stay valid.

A model is made of **blocks**, each a set of **runs**: triangle strips that share one material. A block names its vertex program family, its lighting variant, the arrays it has (normals, colours, joint weights, shape targets, face normals) and the matrices of its part and its joints. The queries `zr_model_info`, `zr_model_block`, `zr_model_material`, `zr_model_matrix`, `zr_model_binding` and `zr_model_block_skin` read these, from any thread while the model is open.

The materials of a model name **texture windows**: a region of a texture with its wrap modes, filter and texture function. `zr_model_bind` resolves them for a texture set, through the binding the converter recorded for that set's content key, or, when the twin has none, by matching the window values with the set's image list (reported once per pair in the log). It returns the number of windows without an image, which draw untextured. `zr_scene_draw` binds on first use, so the call is only needed to learn the result. A window whose wrap mode repeats or clamps a region of the texture needs no shader of its own: `window_state` puts into the state the part of the texture the wrap modes reach, as an image, and maps the texture coordinates onto it.

## Views and draw items

A frame's 3D drawing happens between `zr_scene_begin_view` and `zr_scene_end_view`. A view (`ZrViewParams`) gives the clip matrix (world to clip space), the camera record described below, the scale and offset that turn the result of the divide into drawing coordinates and depth, the drawing coordinate of the picture's top left pixel, the fog colour and parameters, and a scissor. Matrices are 16 floats, rows first, with the translation in the last row: a point is a row vector multiplied from the left, as in the games' data.

The clip matrix is the one the vertices go through, computed by the caller in its own arithmetic, so that the positions are the game's to the bit. A clip matrix mixes the camera's place with its projection, and code that needs either one alone (the culling of other views, the cut test, readers of the depth) cannot take them apart reliably. The view therefore also carries a **camera record** (`ZrViewCamera`) with the two apart:

| Field | Meaning |
| --- | --- |
| `id` | Names the camera across frames: the caller gives one camera the same id in every frame. 0 means the view has no camera, as for a projection of its own or a layout |
| `cut` | The caller's count of camera cuts: it changes when what the camera shows does not follow on from the frame before (see [Per-pixel outputs and the frame before](render-outputs.md#camera-cuts)) |
| `flags` | `ZR_VIEW_CAMERA_VALID` when the projection's fields are known, and the culling flags described in [Which blocks a view draws](#which-blocks-a-view-draws) |
| `view` | World to camera space, where the camera looks along -z |
| `position` | The camera's position in the world |
| `tan_half_fov`, `aspect` | The tangent of half the vertical field of view, and the width over the height with the pixels' aspect included |
| `guard` | How many times wider and higher than the visible window the clip volume is. The games' clip test works on a volume larger than the visible window, the guard band, so that a triangle across the edge of the screen is still drawn |
| `near_z`, `far_z` | The distances of the near and the far planes |
| `jump_distance` | A move of the camera this far or farther in one frame counts as a cut, 0 for no limit |

`zr_scene_draw(frame, items, count)` draws items in the order given. A `ZrDrawItem` is one block of an entered model in one pass of the model library. It names the model and texture set, the block, the family and variant, the sides the pass draws, flags, the pass's state (blend, tests, mask, fog), the part matrix, the joint matrices, the lights, fog, colours, the UV scroll, the shape weight and the transparency. The families that need more take projection parameters (`ZrProjectionParams`) or highlight and reflection parameters (`ZrHighlightParams`). `zr_draw_item_default` fills an item with what the twin states.

Four more fields say what the item is to the scene, for code that reads the frame's scene rather than its picture, the [per-pixel outputs](render-outputs.md) and the debug tools among them:

- The **item key** (`key`) names the block's geometry across frames: the caller gives the same block of the same object the same key in every frame it draws it, whatever else enters, leaves or is culled. The passes of one block, its viewports and its program rows share it. The caller builds it from who entered the model, and `zr_draw_item_default` sets the block index alone. The renderer keeps it in the item's record, pairs items of two frames by it, writes it to the id output and gives it to the [pick tool](debug-world-tools.md), which asks the game what it names.
- The **role** (`role`) says what the item's draws are, so that a reader takes each surface once and leaves out what only stands for something else. The roles are listed below.
- The **world matrix** (`world_matrix`) takes the block's space to the world where the part matrix does not. A pass that changes the geometry on its way to the picture, as the drop shadow flattens it, gives the part matrix with the change and this matrix without it. Null means the part matrix is the world matrix. The vertices are drawn through the part matrix alone.
- The **light set** (`light_set`) is the number of the frame's light set whose lights the item's programs take, or 0 when they take none (see [The light table](#the-light-table)).

| Role | What the item's draws are |
| --- | --- |
| `ZR_ROLE_MAIN` | The block's surface as the picture shows it, its opaque or its alpha colour pass |
| `ZR_ROLE_DEPTH_PREPASS` | The same surface drawn into the depth before its colour pass |
| `ZR_ROLE_REDRAW` | A surface drawn again over itself, as the receivers of a projected texture are |
| `ZR_ROLE_FAKE_SHADOW` | A shadow made of geometry: a model flattened onto the ground |
| `ZR_ROLE_AUX` | A draw into an auxiliary target rather than the picture, as the silhouette is |

The vertex stage runs inside `zr_scene_draw`, on the calling thread, so the data an item points to only has to live until the call returns. The thread must be in the float mode of `zrt_float_mode_enter` (rounding toward zero, tiny values flushed to zero, see [Threads, clock and float mode](runtime.md)), and the call asserts it: the vertex programs' arithmetic depends on it.

### Families and variants

A **family** is a group of vertex programs that share their purpose. A **variant** is the lighting a block's program computes. The families, by Episode I's numbers:

| Family | What it draws |
| --- | --- |
| `ZR_FAMILY_ENV` | Skinned blocks: each vertex is a weighted sum over its joints |
| `ZR_FAMILY_PLAIN` | Ordinary rigid blocks |
| `ZR_FAMILY_PROREAL` | A receiver drawn again with a texture projected onto it (projected shadows) |
| `ZR_FAMILY_ADD_ENV` | Skinned blocks with point lights added |
| `ZR_FAMILY_ADD` | Rigid blocks with point lights added |
| `ZR_FAMILY_TEX_ENV` | The silhouette pass |
| `ZR_FAMILY_DROP` | The drop shadow |

The variants are the vertex colour alone, three directional lights with ambient, two specular highlight forms (added to the strip or drawn as a second strip), and a reflection map drawn as a second strip. A **second strip** is the same run drawn again with other colours and texture coordinates and its own state, which is how the programs added a highlight or a reflection.

### The light table

An item's lights (`ZrLightParams`) are given in the block's own space, because that is where the vertex programs compute with them, and every block of a scene has its own copy brought into its space. Code that reads the scene and needs the lights in one place cannot get them back from those copies. The caller therefore also enters, once per frame, each set of lights as it holds them in the world (`ZrSceneLightSet`): three directional lights with their directions and colours, the ambient colour, up to three point lights, and which directional light the caller's own shadows follow (the **key light**, -1 for none). `zr_scene_add_light_set` returns the set's number for `ZrDrawItem.light_set`: 1 for the first set of the frame, the number of an equal set entered before, so a set shared by many items is kept once, and 0 when the table already holds `ZR_SCENE_LIGHT_SET_LIMIT` (256) sets. The vertex stage never reads this table. `zr_scene_last_light_sets` copies the sets of the last frame, from any thread, set n at index n - 1.

### Where the light is evaluated

By default the vertex stage lights each vertex and the picture interpolates the colours, as the original does. This is the reference picture. `zr_scene_set_lighting` with `ZR_LIGHTING_PIXEL` evaluates the same programs for each pixel instead, in the fragment program of `lighting.wgsl`. Each pixel uses its interpolated normal brought to length 1, its interpolated world position and a **lighting record** (`ZrGpuLighting`) built once per item and once per material of its runs: light directions and point light positions from the light table, the colours of the item's lights, the material and specular colours and the camera position. Every term is computed in floats in the order of the vertex program, and the result is clamped once at the end.

Per-pixel lighting covers the directional lights with ambient, both highlight forms, the first strip of the reflection program and the point lights, for blocks with normals whose item names a light set of the frame. The rest keeps the light of its vertices:

- The vertex colour programs, which draw the map. The map's light is in its vertex colours, also under point lights, whose normals come from a table of 114 directions.
- The reflection strip, whose texture coordinates are an environment lookup and not a light term.
- Lit blocks without normals, whose light is the ambient alone.
- The projected texture, the silhouette and the drop shadow.
- Runs with signed byte colours or wide normals, and items without a light set.

Vertex positions, alpha and every test are those of the vertex stage in both modes, so the two modes differ only in the colour of lit pixels. Between vertices whose normals are θ apart the diffuse term is brighter per pixel by up to 1/cos(θ/2) − 1, and highlights can appear inside a triangle. Lit pipelines take a storage buffer in a third bind group, which the OpenGL path does not offer: `zr_scene_set_lighting` returns `ZR_LIGHTING_VERTEX` there and the program logs it.

## Which blocks a view draws

A game's model library decides which blocks to leave out before it draws: blocks outside its camera's view, every joint of a skinned block outside it, blocks behind one of its occlusion volumes. That **view rule** runs for the game's own camera and its result is part of the game's picture, so the renderer must keep it exactly. But a view drawn from another camera, such as the debug tools' free camera, needs blocks the rule left out for the game's camera, and could not get them back once they were dropped.

The caller therefore hands every block to the scene, the left-out ones too, with what its rule said, and the scene decides per view. Before a view's passes the caller asks, for each block, `zr_scene_cull_block(frame, camera, block)` with the camera the view is or will be opened with and a `ZrCullBlock`: a sphere around the block in the world and the rule's bits. A reason bit means the rule left the block out for that reason. `ZR_CULL_TESTED` means the rule tested the block's own bounds, so the block was kept by a test rather than kept untested.

| Reason | The rule left the block out because |
| --- | --- |
| `ZR_CULL_MODEL` | The bounds of the whole model lie outside the camera's view |
| `ZR_CULL_BOUNDS` | The block's own bounds lie outside |
| `ZR_CULL_JOINTS` | Every joint of a skinned block lies outside |
| `ZR_CULL_OCCLUDED` | The block is behind one of the caller's occlusion volumes, which are valid for the caller's camera alone |
| `ZR_CULL_WINDOW` | The block lies outside this view's window, where the caller draws several windows |

The answer depends on the camera record's flags:

| Camera | The view draws |
| --- | --- |
| `ZR_VIEW_CAMERA_DRAW_ALL` | Every block, whatever its bounds: a debug choice that shows what any camera leaves out |
| `ZR_VIEW_CAMERA_CALLER_CULLS`, the camera the caller's rule ran for | Exactly the blocks without a reason, so that the picture is the caller's |
| Any other camera with a known projection | The blocks whose sphere reaches into the camera's visible frustum (`zr_scene_sphere_in_view`) |
| A camera without a known projection | Every block |

The scene's own test takes the frustum around the camera's -z axis with the half extents `tan_half_fov * aspect` across and `tan_half_fov` up per unit of depth, between the near and the far planes. The guard band is not part of it, since it widens only the clip volume and not what the camera shows. A sphere that touches a plane counts as outside, as in the games' own test. The caller's occlusion volumes do not count for another camera.

For the caller's own camera the scene runs its test beside the caller's decision without changing it, and counts where they disagree: blocks the caller left out that the test keeps, by the caller's first reason, and blocks the caller kept that the test leaves out, split by whether the caller had tested them. The two need not agree, since the caller's rule may test other bounds and planes than the block's sphere against the visible frustum, and the counts show by how much the scene's test differs from the caller's rule on the camera where both apply.

A block that a view does not draw costs the test alone. The caller keeps it in its lists, and a caller that walks its lists skips such blocks before it touches any draw state, so that state it caches from draw to draw sees what it would without the left-out blocks. The caller also reports what its rule found outside every view (`zr_scene_note_culled`), whole models and single blocks, for the counters.

## The vertex stage

The steps below are the vertex math the games' renderer performed, in its order. Each step's comment in `zr_scene.cpp` says what it computes and, where the port differs, how.

1. For the skinned families, the weighted sum of the vertex through the matrices of its joints (up to four). For blocks with shape targets, the blend of the two targets by the shape weight.
2. One multiplication by the clip matrix, a clip test of x, y and z against w, the divide, the scale and offset to the drawing space, and the conversion of the position to sixteenths of a pixel by truncation.
3. The texture coordinates with the UV scroll, and the fog value `clamp(z + w * Q, x, y)` from the fog parameters.
4. The colour of the variant: the vertex colour times the multiply colour, or the lights, or a highlight, or a reflection strip, with point lights for the `ADD` families. Each colour lane is clamped above, cut to a whole number and reduced to 8 bits, so a negative value wraps to a high byte as it did on the console.
5. The face test for passes that draw one side: the stored face normals for rigid blocks, a normal built from the strip's last three positions for skinned blocks, compared with the direction to the camera.
6. A triangle of a strip is dropped whole when one of its three vertices failed the clip test or the face test marked it. Nothing is clipped at the screen edges: like the console, the renderer drops such triangles whole.

The survivors are handed to the frame as indexed triangles through the same path as the 2D interface, with the state of each run: the pass's blend and tests, and the texture, filter, wrap and texture function of the run's material (or of the item's state with `ZR_ITEM_STATE_TEXTURE`). They are then drawn in the frame's order like any other draw (see [Rendering](render.md)).

At a raised internal resolution the stage keeps the fraction of each screen position instead of truncating it to sixteenths, so models move smoothly between pixels. The clip and face decisions are the same.

Beside the vertices the picture takes, the stage computes for each vertex a **surface record** for the extra outputs of the game target: where the vertex was drawn in the frame before, where it lies in the world, which way its surface faces there, its colour before light and its item's key. The positions of the frame before come from the item's inputs of the frame before, which the renderer keeps for one frame and finds again by the item's key. None of it changes the picture. [Per-pixel outputs and the frame before](render-outputs.md) explains these computations and the rules of the outputs.

## Where the vertex stage runs

The stage can run in four places, chosen by the setting `video.vertex_stage` and applied with `zr_scene_set_vertex_stage` from the next frame.

| Value | Where | Result |
| --- | --- | --- |
| `precise` | The processor, inside `zr_scene_draw` | The reference |
| `fast` (the setting's default) | The graphics card, with the processor's float arithmetic done in integers | Identical to `precise`: every word of the drawn vertices and every triangle decision. The surface records of the extra outputs are computed in the card's own floats |
| `very_fast` | The graphics card, with the card's own floats | Close to `precise`: a few pixels may differ by a shade, and small decals that lie on a surface may sparkle |
| `compare` | The processor draws, the card computes beside it | For developers: the differences are counted. The settings page hides this value |

A context starts with `precise`, and the program's setting, whose default is `fast`, replaces it at start. Tools and tests that create a context without the program can name a stage with the environment variable `ZOHAR_VERTEX_STAGE`.

### What "computed on the card" means

With the stage on the card, the processor no longer touches a model's vertices each frame. A block's arrays (positions, normals, colours, joint data, shape targets) are copied once into a large storage buffer on the card, the **model arena**, the first time an item draws the block on the card, and freed with the model. Each frame, the processor still walks the items and does the per-run set-up that decides states (the texture window, the material, the state), and writes small tables: the views, the items, the runs, and lights, materials and joint matrices, each kept once per frame however many items name them. Unchanged parts of those tables are not sent again.

The render thread then records two compute passes before the frame's first render pass. The **vertex pass** computes every vertex as the steps above do. The **triangle pass** makes the clip and face decisions and writes the index list of the triangles kept. The frame's draws of those runs read their vertices and indices straight from the passes' output (`zr_gpu_draw_indexed_from`), so the vertices never travel back to the processor.

The `fast` stage gets results identical to the processor's because the processor itself runs the stage in a special float mode: results rounded toward zero, tiny values flushed to zero, the way the console's vector unit computed. A card's floats do not round that way, and shader compilers may fuse or reorder operations. The integer passes therefore never compute with a float: `soft_float.wgsl` implements each single-precision operation over 32-bit integer bit patterns with the processor's rounding and its rules for infinities and not-a-number values, one call per operation of the processor's code, in the same order. `base/render/gpu/zr_soft_float.h` is the same algorithm in C++, line for line, so it can be checked against the processor without a card. The `very_fast` passes use the card's own floats and accept small differences for less work on weak cards.

### The self-test and the cases kept on the processor

The first request for a card stage builds the passes and runs a self-test: a small known input that covers every family and program, with joints, the shape blend and the second strips, goes through the integer passes and through the processor's stage, and the vertices, flags, kept triangles and per-item triangle counts must be the same. A device without compute shaders, one whose passes cannot be built, or one whose results differ, keeps `precise` for the life of the context with one line in the log, and the settings page says so. `zr_scene_vertex_stage_card` tells the outcome. When `very_fast` is asked for and its passes in the card's own floats cannot be built, `fast` is used.

Three cases stay on the processor in every stage, and the record of each item says which (`ZR_ITEM_STAGE_*`):

| Stage | Why the item stays on the processor |
| --- | --- |
| `ZR_ITEM_STAGE_WIDE` | Its block has wide normals or wide shape targets. Some blocks of Episode I's data carry normals that the console's vector unit read as numbers near 2^128, which a host float cannot hold. The processor follows the console's saturating arithmetic for them in double precision, and that path stays on the processor. Decided once per block |
| `ZR_ITEM_STAGE_JOINTS` | A skinned item whose block names a joint beyond the matrices the item gives |
| `ZR_ITEM_STAGE_ROOM` | The model arena or the frame's vertex limit had no room |

### Alpha ranges of strips on the card

The frame services leave out a variant of an alpha-tested state that cannot reach a pixel, judged from the range of the vertex alphas (see [Rendering](render.md#from-a-state-to-card-draws)). With the stage on the card, the vertex alphas are not known when the frame is built. The renderer therefore gives each such strip a range that holds every alpha byte the card's stage can write for it, computed from the vertex colour alphas of the run (kept with the model) and the program's alpha path: the multiply alpha, the material alpha with the program's limit, the flat colour of the drop shadow and silhouette, the highlight or reflection colour. A strip whose shape blend changes its colours gets no range and is never left out. Where the card later finds that every triangle of a strip is dropped, the strip still sets its state, so a following 2D draw that relies on the state a scene draw left behind draws as it would with the processor. `zr_scene_inherited_state_draws` counts such draws, so that a difference would show.

The environment variable `ZOHAR_CARD_ALPHA_CHECK=1` runs each card strip through the processor's stage as well, checks its alphas against the range, and writes the totals to the error output when the program ends.

### Kept and dropped triangles

The triangle pass counts, for each item, the triangles kept, those dropped by the clip test and those dropped by the face test. The counts come back to the processor through a read-back that nothing waits for, a frame or two after the frame was drawn, and complete that frame's item records and counters. `zr_scene_stats` on a frame under construction leaves the card's items out of the triangle counters. `zr_scene_last_stats` and `zr_scene_last_items` give the newest frame whose counts are complete. `zr_scene_settle` waits for the frames submitted so far and their counts, so that the two calls describe the last submitted frame: the run report calls it before it writes the draw counters, which makes the report the same whichever stage runs.

### The comparison

With `compare`, the processor's results are drawn and the card runs the integer passes, and the `very_fast` passes too when `ZOHAR_VERTEX_STAGE_COMPARE_NATIVE=1` is set for the program, on the same input. The outputs are read back and compared field by field: x and y in sixteenths of a pixel, depth, q, texture coordinates, the colour lanes, fog and the clip flag, plus every triangle decision. `zr_scene_vertex_stage_compare` gives the totals by family and variant since the start, with the largest difference of each field and the number of vertices beyond the looser bar of the `very_fast` passes (one sixteenth in x and y, four units of depth, one level of colour and fog). The detector `render.compare_differs` reports a difference as a problem.

## Statistics and the inspector

`ZrSceneStats` counts the scene work of a frame: views, items and skipped items, strips, vertices in (and how many were skinned or shape-blended), triangles in, out, outside the clip volume and dropped by the face test, draws, strips whose image is missing, the time spent in `zr_scene_draw`, items by family and by stage, and for the card: vertices, strips and items it computed, blocks sent and refused this frame, bytes of model arrays sent and held, and the size of the frame's tables. An item of a family the renderer does not draw, or with a bad block, is skipped and counted.

Further counters describe the scene rather than the work:

| Counters | What they count |
| --- | --- |
| `models_culled_by_caller`, `blocks_culled_by_caller` | What the caller's view rule found outside every view of its camera, as it reported with `zr_scene_note_culled` |
| `blocks_given`, `blocks_hidden` | Blocks given to `zr_scene_cull_block`, and of them those not drawn in their view |
| `cull_kept_by_test`, `cull_left_by_test_tested`, `cull_left_by_test_untested` | For the caller's own camera, where the scene's test disagrees with the caller's rule (see [Which blocks a view draws](#which-blocks-a-view-draws)) |
| `depth_writes_after_scene` | 2D draws into the game target that write depth after the frame's first scene draw there. After such a draw the depth is not the scene's alone |
| `camera_cuts`, `camera_cuts_detected` | Views whose camera does not follow on from the frame before, and of them those the caller did not count as a cut |
| `items_matched`, `items_camera_only`, `items_without_previous`, `items_still` | Items by where the positions of their vertices in the frame before came from, and those whose vertices did not move (see [Per-pixel outputs and the frame before](render-outputs.md#the-previous-frame-store)) |

`zr_scene_last_items` copies the records of the last frame (`ZrSceneItemRecord`, at most `ZR_SCENE_RECORD_LIMIT`, 4096): for each item, its key, model and block names, family, variant, pass, role, light set, blend, whether it was drawn and textured, its image, its vertex and triangle counts and where its stage ran. `zr_scene_inspector_panel` draws these as the Scene panel of the [debug panels](debug.md) (`base.scene`), with sentences on the culling and the camera cuts at the top and the device layer's counters below. The run report writes the frame's counters under `draw`, the culling counters and `depth_writes_after_scene` among them, and the stage's figures under `vertex_stage` (see [Problems, detectors, stand-ins and the run report](problems-and-reports.md)). The statistics line of `--stats-every` gives the culling and depth counters as averages per turn of the program and the cuts as a total since the line before.

## Threads

Models and texture sets are opened, bound, drawn and closed by the thread that builds frames. Their info queries are safe from any thread while they are open. `zr_scene_set_vertex_stage` is for that thread too: its first request for the card waits for the submitted frames and uses the device. The frame's scene slot (`zr_frame_scene_slot`) holds the renderer's per-frame data and is destroyed with the frame, possibly on the render thread. `zr_scene_last_items`, `zr_scene_last_stats`, `zr_scene_last_light_sets`, `zr_scene_last_views`, `zr_scene_sphere_in_view`, `zr_scene_vertex_stage_compare` and `zr_scene_inherited_state_draws` may be called from any thread. `zr_scene_cull_block`, `zr_scene_add_light_set` and `zr_scene_note_culled` belong to the thread that builds the frame.

## Environment variables

These variables exist for development and for tests. A player never needs them.

| Variable | Read by | Effect |
| --- | --- | --- |
| `ZOHAR_VERTEX_STAGE` | `zr_frame.cpp`, at context creation | `precise`, `fast`, `very_fast` or `compare`: the stage a context starts with. The program's setting replaces it |
| `ZOHAR_VERTEX_STAGE_COMPARE_NATIVE=1` | `app/display.cpp` | The comparison computes and compares the `very_fast` passes too |
| `ZOHAR_CARD_ALPHA_CHECK=1` | `zr_scene.cpp` | Checks every card strip's alphas against its range and prints the totals at exit |

## How it is checked

Tests write small twins from their documented layouts, draw them with known matrices and lights, and compare positions, depth order, dropped triangles, colours, fog, joints, the shape blend and the face test with arithmetic written in the test. The integer float library is checked against the processor's own operations, and the card stages against the processor's stage. Other tests check the culling of other cameras against the frustum, the cut test, and the distances read back from stored depth through the view depth records. Details are in [Automated checks](../guide/checks.md).
