# Rendering

On the console, Episode I built every frame as a list of packets for the graphics chip. The model library wrote vertex programs and their data, and the 2D code, the font and the menus wrote sprites and register settings. The chip then drew from a texture memory that the game filled with uploads of its files. In the module the drawing code keeps its structure, its decisions and its order, and only the bottom of each layer changes: where it wrote packets, it now calls the render services of the base ([rendering in the base](../base/render.md)). Models become draw items of the scene renderer ([the scene renderer](../base/render-scene.md)). Everything else, sprites, text, windows, fades and pictures, goes through the 2D interface, captures and runtime images of `base/include/zohar/zr.h`.

What the game drew from texture memory comes from twins. A twin is a decoded copy of a model, a texture set or a font, which the converter writes into the render pack once, when the user converts their disc (see [disc conversion](conversion.md)). The game still loads the files themselves from the main pack, because its code reads and changes their bytes. When it draws, it finds the twin that belongs to the data it loaded and hands that to the renderer.

[← Back to Episode I](README.md)

## Source files

| File | Content |
| --- | --- |
| `src/main/xgl_render.c` | Frame control: the render step, clears, the global fade, the pacing on the frame clock and the hand-over of the frame |
| `src/main/nml_model_set.c` | The model library: the setters, `x1_nmlModelEntry` and `x1_nmlModelFlush` |
| `src/main/nml_filter_set.c` | The model library's filters: full-picture and screen-space passes of the flush |
| `src/main/act_3.c` | The actors' shadows and their footstep sounds |
| `src/main/xgl_font.c` | The font module: the print queue, the control codes and the glyphs |
| `src/main/ew_sprt_set_cursor_uv.c`, `src/main/window.c`, `src/main/window_tex_load.c` | The window toolkit of the field and the events, and the loading of the window and menu textures |
| `src/main/end_print.c` | The print module of the menus, described on the [menus](menus.md) page |
| `port/x1_frame.c` | The frame being built, see [start-up, the frame and code overlays](start-up-and-code-overlays.md#the-logic-frame) |
| `port/x1_nml.c` | Frame memory, the pointer check and the twin table of the model library |
| `port/x1_picture.c` | Decoded pictures, and texture sets read into a game buffer |
| `port/x1_window.c`, `port/x1_font.c` | The window texture and the text clip, the font's glyph sheets |
| `port/x1_boot.c` | Texture set twins opened by path (`x1_texture_set_open` and its siblings) |
| `port/x1_xrg_models.c`, `port/x1_bxx_pictures.c` | The twins of the shooting game's models and picture archives |
| `port/x1_item_key.c`, `port/x1_item_key_owner.c` | The keys of model entries |
| `port/x1_pick.c` | The tags of 2D draws, for the pick tool |

Other drawing code (effects, movies, the field's screen effects, the battle interface, the minigames) uses the same services and is described on its own page.

## From the game to the screen

Two threads named "render" take part, and they are different things. The game's renderer thread is one of the four cooperative game threads. Its render step finishes the frame that the game drew and hands it over. The base's render thread belongs to the program. It takes the finished frame, draws it on the graphics card and presents it, while the game threads already build the next one. The following diagram shows the path of one frame.

```mermaid
flowchart LR
    G["Game threads: models entered, 2D drawn, text printed"] --> F["ZrFrame (x1_frame_current)"]
    RS["Game renderer thread: render step (xglRenderMove)"] --> F
    F -->|"x1_frame_flip: zr_frame_submit"| RT["Base render thread: draws the frame on the card"]
    RT --> P["Presenter: scaled to the window"]
```

All positions in the game's drawing are pixels of its 512 by 448 picture. The setting `video.resolution` can make the base draw that picture with more pixels, an internal resolution of up to 2880 by 2160. Models, effects and text are then drawn at that size rather than enlarged, but the game itself still works in 512 by 448 coordinates and never sees the difference. See [rendering in the base](../base/render.md).

## The render step

Every game thread draws into the frame that `x1_frame_current` returns. The game's renderer thread ends it once per round. Its step, `xglRenderMove` in `src/main/xgl_render.c`, keeps the console's order:

1. the clear sprite in the clear colour, over the whole picture at the nearest depth with the depth test "greater" and no depth write, while a clear is on (`x1_xglRenderClearOn`)
2. the effects in 3D (`x1_sefDrawEffect3D`)
3. the model library's flush (`x1_nmlModelFlush`), or only the clearing of its lists while the scene is disabled
4. the final layers, the font queue (`x1_xglFontFlush`) and the global fade
5. the wait on the frame clock (`xglRenderSyncMove`)
6. the frame counters and the hand-over with `x1_frame_flip`

The console had two ways to mix each line with the one below, which calmed the flicker of its interlaced picture. Scan line mode 1 showed the picture through two display circuits one line apart. Mode 2, which the defocus layer of type 9 selects while it needs a circuit for its trail, drew the picture over itself one line higher at the end of the frame. The port hands both to the presenter as the line blend (`zr_frame_line_blend`, set in `x1_xglRenderDispEnvMove`), so the game picture stays as drawn and the mix follows the setting `video.line_blend` at any width and resolution. See [the render services](../base/render.md).

Steps 2 and 3 run inside a drawing scope of the free camera (`x1_freecam_scope_begin` and `_end`). While the free camera of the debug tools is on, the camera getters return a debug copy inside the scope, so the flush opens its views with the free camera and the effects are drawn from it, while the game's logic keeps using its own camera. The models themselves were entered before, by the field's or the battle's world passes, with the game camera. See [debug tools of Episode I](debug-tools.md).

The console's video showed a picture as two display fields, the even and the odd lines, one after the other at about 60 fields per second. The wait uses `zrt_clock_wait_frame` of the base's runtime ([threads, clock and float mode](../base/runtime.md)). A frame lasts two fields (`RENDER_VSYNC_PER_FRAME`), one when the game's 60-frame flag `x1_FLAG_FRAME_60` is set. The console began every frame on an even field, so a late frame that ends on an odd field waits one field more. When three or more fields went by, `x1_sRender.frame_delta` is set, as the console's vertical sync handler did, and the frame counter `x1_sRender.frame_count` takes the extra frame at the next swap. The console's busy flag for a packet list still in transfer cannot occur, because the base takes a whole frame at the hand-over, so `frame_status` stays 0.

Where the console sent drawing, display and clear settings to the chip each frame, the module sends nothing, because every drawing call names its own state. The display settings that matter reach the presenter as calls. `zr_frame_hold` keeps the last presented picture while the game turns the display off. `zr_frame_line_blend` reproduces the console's blend of its two display circuits shifted by one line, which softened the picture vertically, subject to the player's setting.

## The model library

Game code describes a model with the `nmlModelSet*` setters and registers it with `x1_nmlModelEntry`, which copies the settings, sorts the model's blocks into an opaque and an alpha group and resets the settings. A block is one part of a model file drawn with one material. `x1_nmlModelFlush` later walks the groups in the console's pass order. Both keep their logic: checks, culling, fog, the set-up of shadows, the routing of blocks and the sort of the alpha group. The culling decides as before, but a block it leaves out is kept with its reasons rather than dropped, so that the scene renderer can draw it for another camera (see [Which blocks the views draw](#which-blocks-the-views-draw)). `x1_nmlModelEntryEffect` and `x1_nmlModelEntryCard` are the entries of the effect library and of the card game.

### Frame memory

The console copied the settings, the matrices and the clip bytes of every entered model into the upper end of the frame's packet buffer, and the flush read them there. In the module they go into frame memory of the library's own (`include/x1_nml.h`). `x1_nml_frame_alloc` and `x1_nml_frame_copy` hand out 16-byte aligned blocks from a linear allocator in the process scope `x1 model library`, whose first piece is 1 MiB and which grows. The memory has two generations. `x1_nml_frame_flip` empties the older one and gives it the next frame's records, so the records of the frame that was just flushed, and whatever the flush handed on by pointer, stay valid while the next frame is entered.

The console accepted a model or a texture set by its address, above the program and aligned to 16 bytes. `x1_nml_data_pointer_ok` accepts a pointer that is not null, lies inside the game memory range and is aligned to 16 bytes.

### The flush and draw items

The flush keeps its control flow. Every place where the console's code wrote packet data calls one of the `nml_emit_*` hooks in `nml_model_set.c`, and the comment of each says what was written there. Most hooks only record state: depth write, destination alpha, the pixel test, blending, the target, the scissor, texture wrap, fog, the family of the vertex program. `nml_emit_block` chooses the pass (silhouette, projected texture, drop shadow, alpha depth, alpha colour or opaque) and the program rows the console ran for the block, and fills one draw item per row.

A draw item (`zr_draw_item_default`, then filled in) carries what the scene renderer needs to draw one block the way the console did: the model twin and the block's index, the pass and viewport, the render state in the services' terms, fog and the light set, the part and bone matrices from frame memory, and the per-block values the game changes in place every frame, such as a multiply colour, a texture scroll or a transparency. The flush hands the item to `zr_scene_draw` inside a view begun with `zr_scene_begin_view`. Every item also carries the key of its model entry (see below), the role of its pass (the drop shadow pass gives a shadow made of geometry, the projected texture pass a redraw, the alpha depth pass a depth pre-pass, the silhouette a draw into the auxiliary target, every other pass a main draw), the world matrix of its block beside the part matrix (they differ only in the drop shadow pass, whose part matrix flattens the block onto the ground), and the number of its light set.

The scene renderer runs the vertex stage of the item's program family on the twin's vertex arrays and draws the triangles the console kept. Where it runs that stage is the setting `video.vertex_stage`: `precise` on the processor, `fast` (the default) on the graphics card with integer arithmetic that gives the processor's results bit for bit, `very_fast` on the card with its own floats, close to the processor's results but not identical, and `compare`, which draws the processor's results and compares the card's, for developers. A model without a registered twin is not drawn, and the flush logs that once.

The captures, fades and composites of the flush (the back buffer, the filters, the circle of a drop shadow) go through `zr_target_capture`, `zr_fx_draw_capture`, the auxiliary target (`zr_target_aux_begin`, `zr_target_aux_end`) and the 2D interface. `src/main/nml_filter_set.c` draws its full-picture passes into the frame at once. The console's flip buffer becomes the capture slot `X1_FRAME_CAPTURE_FLIP`, the last finished picture becomes a capture slot of its own taken when the filter draws, and the part of texture memory used as a target for a projected shadow's silhouette becomes the auxiliary target. A capture holds the whole width of a picture wider than the original's, so the passes that read one place their texels in it: the grid of the Gnosis filter spreads its columns over the picture's width, the strips of the stealth filter read the picture at their own places and are clipped at the picture's sides, and the sprites that clear the mask or tint the figure cover the whole picture.

### Keys of model entries

The base pairs the draw items of two frames by their keys, and the pick tool asks the game what a key names (see [Per-pixel outputs and the frame before](../base/render-outputs.md#naming-an-item-across-frames)). The model library's own entry number cannot serve as a key, because it counts the entries of a frame in their order: a model entered earlier, or one that leaves, renumbers every model after it. `include/x1_item_key.h` builds the key from who entered the model instead. The callers of the entries name the owner just before the entry (`X1_KEY_OWNER`, `X1_KEY_OWNER_ACTOR`, `X1_KEY_OWNER_UNIT`), the entry builds the key of its entry number (`x1_key_note_entry`), and the flush hands the key of each block with its items.

| Bits | Field |
| --- | --- |
| 63 to 60 | The owner's kind: an actor, the field map, a map unit, the battle stage, a battle effect object, a model particle, the robot game's effect library, a menu |
| 59 to 44 | The owner's number: the actor's slot, the map unit's index, the particle's handle, the menu. A kind without a number of its own takes a 16-bit hash of the model's header, so that two models of one owner differ |
| 43 to 32 | The owner's generation, advanced each time the owner's slot is taken again: an actor or a particle created, a map reset, a battle stage loaded (`x1_key_born`) |
| 31 to 24 | The parent link: 0 for a model entered on its own, else 1 plus its place among the models entered as children of the same parent in the frame |
| 23 to 16 | The copy: the entry's place among the entries of the frame with the same upper bits, for owners that enter one model more than once |
| 15 to 0 | The block index |

The generation is what keeps a key from naming two things: a new actor in a slot that another actor left gets keys the old one never had, so the base does not take the old actor's last positions for the new one's. Culling does not change a key: a model outside the view is entered and keyed like any other. The key table and the current owner are plain variables of the module outside the game's memory, written on every entry.

### Which blocks the views draw

The model library culls in two places. Whole models are tested at the entry against the active windows, and a culled model is flagged on its group. Single blocks are tested by the per-block culls, which test the parts of a skinned model, the map's blocks and named parts against every window and the camera's culling volumes. On the console a block that failed was dropped from the block pool. In the module it is kept, with what the entry's rule said of it: kept untested, kept by a test, or left out with its reasons (outside the view, every joint outside, behind a culling volume), and a sphere around it in the world. These are the `ZR_CULL_` bits of the scene renderer (see [The scene renderer](../base/render-scene.md#which-blocks-a-view-draws)).

Every limit and count of the original still counts only the blocks the rule keeps: the pool's room, the 32 places of the last entry list, the parents' counts and the face model's move inside its parent's group. A left-out block of a model that has a group of its kind sits beside the kept ones in their order. The left-out blocks of a model without such a group form a group of their own, in a region and a group list apart, which the game's own view never walks. The groups of the entry, their indices and their sort are therefore the original's, and the pool has extra room for the left-out blocks.

At the start of each viewport the flush asks the scene, for each block, which of its passes the view draws (`zr_scene_cull_block`), and stores the answer. Every walk of the pool then skips what the view does not draw before it touches any state, so the flush's caches of draw state see the same sequence as without the left-out blocks. The game camera's views carry `ZR_VIEW_CAMERA_CALLER_CULLS`, and the scene keeps for them exactly the blocks the game kept. A view drawn with the free camera does not, so the scene tests every block against the free camera's frustum. When the free camera draws the first window, the flush also sorts that window's alpha groups again from where the free camera stands, from the point and sort offset each group keeps, because the entry sorted them for the game camera. The flush reports the models and blocks its rule culled with `zr_scene_note_culled`, for the counters.

### Camera records and cuts

Every scene view the flush opens carries the camera record of the studio camera it draws (`x1_xglCameraViewParams` in `src/main/xgl_camera.c`): the camera's view matrix and position, the tangent of half its field of view, the aspect and guard band of its screen, its clip range, an id, the game's cut count and a jump distance of 1.0, which is the distance the game's own jump test of the camera uses. The id is 1 plus the studio times 8 plus the camera's slot in the studio (`x1_xglStudioCameraId`), and the free camera's copy has the id of the game camera it draws in place of. The projection's fields are marked valid only once the camera's move has computed a guard band, and the first move after the camera is set up has not computed one.

The game counts a cut (`x1_frame_camera_cut` in `port/x1_frame.c`) wherever it knows that the picture does not follow on from the frame before:

- the game's own jump test of the main camera at the flush, a cancelled main view, and the back buffer's capture or freeze
- the field camera's snap to its target, and a script's switch to another camera
- a battle effect's camera timeline putting the camera on a key point at once
- a map reset, the start and the end of a battle
- the display coming back after it was turned off, and frames without the scene
- the free camera taking the game camera's place or giving it back

The base adds its own check for turns, moves and zooms too large for one frame (see [Per-pixel outputs and the frame before](../base/render-outputs.md#camera-cuts)).

### Lights in the world

A model's lights are brought into the space of each block before its programs take them, so the items' own lights cannot tell a reader where the lights of the scene are. The flush therefore also enters the layout's lights as it holds them just before that step into the frame's light table (`zr_scene_add_light_set`, see [The scene renderer](../base/render-scene.md#the-light-table)), and gives each item the number of its set. The lights the programs take are computed from the same values as before. Light 0 is the key light: the drop shadow, the projected silhouette and the actors' shadows follow its direction. Items whose programs take no light of a set name none: the map's vertex colour programs without point lights, blocks of the single light parameter set, the projected texture pass, which takes a projector's direction and colours, and the drop pass, which draws a flat colour.

### Twins of models and texture sets

The game knows a model as the file in memory. Its code reads the file's header fields and changes some of them while it plays (a flag that hides a block, a colour, a texture scroll). The scene renderer cannot draw that file: its vertex data is a command stream for the console's vector unit and its textures are uploads into texture memory. It draws the model's twin instead, and reads the changeable fields from the game's copy through the draw item.

Whoever loads a model or a texture set registers its twin for the address of the game's data, and the flush finds it with `x1_nml_twin_get`. The table is in `port/x1_nml.c`: 4,096 entries (`TWIN_SLOTS`) hashed by address.

| Function | Registers or releases |
| --- | --- |
| `x1_nml_twin_register_file(path, data)` | The twin of `twin:<path>` for a `.lex` or `.xtx` file read to `data`. For a model with a texture set of its own inside the file (a set offset at +0x6c), it also registers `twin:<path>#set` for the address of that set. Other files, and a session without a render context, register nothing |
| `x1_nml_twin_register_resident` | The same for data that lives for the whole session, such as the resident models of the map objects |
| `x1_nml_twin_register_member(archive, member, path, data)` | Member `member` of a scene archive or another container, `twin:<archive>#<member>`. `path` only gives the kind by its suffix |
| `x1_nml_twin_register_copy(from, to)` | The twin of `from` for a copy of its bytes at `to` |
| `x1_nml_twin_register_effect_chunk` | A model or set chunk of an effect file, `twin:effect:<lookup key>#<chunk offset>`, see [effects](effects.md) |
| `x1_nml_twin_release_data`, `_block`, `_range`, `_all` | Remove registrations for one piece of data, for a memory block before it is freed, for a range whose use ends, or for all files that are not resident |
| `x1_nml_twin_set`, `x1_nml_twin_remove`, `x1_nml_twin_get` | The table itself |

A released twin is closed only after the next flush, because models entered before the release may still be drawn. The resource system, the card game's files, the shooting game and the effect library call these functions when they load or free data, so the registrations follow the game's own memory. `x1_nml_twin_file_count` and `x1_nml_twin_file_path` list them for tests and debug panels.

The flow from a file on the disc to a drawn block is then:

```text
converter (once)                         run time
disc file  --decode-->  twin in render.zpk
   |                        ^  key in twin:<path>
   v                        |
main.zpk -- game reads --> data in game memory --register--> twin table
                                 |                               |
                     game changes header fields       flush looks up twin
                                 |                               |
                                 +-----> draw item (twin + live fields) --> scene renderer
```

## Shadows

`src/main/act_3.c` draws the actors' shadows. The field's shadow pass calls `ACT_DrawShadowBegin`, `ACT_DrawShadow` for each actor that casts one, and `ACT_DrawShadowEnd`. On the console the shadow's points were projected on the main processor and queued as small command blocks for the model library's flush, which sent them right after the opaque models of the main view. The module projects the points the same way, copies them with their draw state into the library's frame memory, and queues a draw function in their place (`nmlModelDirectDraw`), which the flush calls at the same place and which draws with the 2D interface. The points are in the console's drawing coordinates: x and y with four fraction bits, and 24 bits of depth with larger values nearer.

Every other sender of such command blocks works the same way: the radar, the menu background, the gauges of the save and load screens (`tya_draw_gauge.c`), the movie sprites, the sight lines of map objects and the test programs. The model library therefore no longer takes command blocks of its own callers. Its direct list holds the queued draw functions and the upload records of texture sets, which need nothing because the textures are twins.

There are four kinds of shadow. Kinds 3 and 4 are shadow volumes drawn on the picture's alpha byte (a pass that reads the alpha takes a capture of the area its quads cover, not of the whole picture), with several passes per volume that the file's comment lists register by register. The render services keep the top bit of that byte as a mask and the rest as the picture's alpha, and the code tests the top bit through the mask and the rest through the alpha. Two actor filters drawn through `nml_filter_set.c`, the stealth effect and the Gnosis effect (`ACT_filterStealth` and `ACT_filterGuno` in `src/main/near_dir.c`), change the picture only inside the actor's silhouette.

## 2D drawing

The 2D code draws into the frame with `zr_2d_set_state`, which takes a `ZrState` filled in the console's terms (blend, depth test, alpha test, masks, texture), and the primitives `zr_2d_sprite`, `zr_2d_strip`, `zr_2d_fan`, `zr_2d_triangles` and `zr_2d_lines`. Positions are pixels of the 512 by 448 picture, without the offset of the picture inside the chip's drawing space that the console added. Depth uses 24 bits with larger values nearer, and alpha keeps the console's scale where 128 is opaque.

### Layers of the picture

The base names every draw with a layer of the frame: the scene, world effects, the interface or a pass over the whole picture (see [rendering in the base](../base/render.md#layers)). A frame starts in the scene layer, and the game marks the rest with `x1_frame_layer_begin` and `x1_frame_layer_end` (`port/x1_frame.c`), which do nothing in a program that only runs game logic without a session to draw for. The marks change no pixel.

| Layer | What Episode I marks as it |
| --- | --- |
| World effects | The effect library's main pass inside the model library's flush (`x1_sefDrawEffect`) |
| Interface | The font flush, the battle's object pass in the render step's final slot 6 (menus, gauges, cursors and numbers), the field radar drawn inside the model flush, the robot game's 2D batches, and the 2D that game threads draw themselves: the title's labels, the casino, the game over picture, the backdrop of the disc prompt, the pause shade |
| Pass over the picture | The global fade, the scan-line step, the battle's fades and encounter grid, and the cross-fades of the title and the game over screen |

Everything else stays in the scene layer: the models, the model library's screen passes such as filters and stencil shadows, the 2D effect pass, and draws the game hands to the flush.

### The font

`src/main/xgl_font.c` keeps the print queue. A print copies its text with its control codes behind a position into a queue of 0x2860 bytes in 16 buckets, and `x1_xglFontFlush`, called once per frame by the render step, walks the queue and draws every glyph. The game still reads the font file itself and takes the proportional widths from its bytes. On the console a glyph was a sprite that sampled the font's upload blocks in texture memory through one of two palettes. The module draws the same sprite from the sheet images of the font's twin.

`port/x1_font.c` (`include/x1_font.h`) provides the sheets. `x1_font_twin_select(path)` opens the twin of the font file through the entry `twin:<path>`, which holds the 16 bytes of its content key. The path is used and not the loaded bytes for two reasons: a font may be read asynchronously, so its bytes may not be there yet when it is selected, and game code has no hashing. `x1_font_twin_image(sheet)` makes an image of one of the four sheets at first use, with the coverage as the colour and an alpha of `X1_FONT_OPAQUE_ALPHA` (0x80) where the coverage is not zero. A replacement font file must come with its own `twin:` entry and twin, see [translations](translations.md). The Japanese release's fonts place their glyphs a little differently and hold fewer proportional and level-2 kanji glyphs; the font code takes their rules with that release's data ([releases](releases.md#the-fonts)).

### Windows

The window toolkit of the field and the events draws its frames, sprites, masks and clips with the 2D interface, with the same corners, colours, texture regions, blending and order as the console's packets. The console kept the field's window texture loaded and sampled one window of texture memory: 1,024 by 512 texels of 8-bit indices with a palette. `x1_window_texture` (`port/x1_window.c`) returns the image of that window from the twin of the set that `WindowTexLoad` read to the window texture buffer, and `x1_window_texture_palette` the same window read through another of its palettes. `x1_font_clip` limits the text drawn from then on to a rectangle, which the font module uses as its scissor. On the console, the toolkit set the chip's clip rectangle from a callback in the middle of the text queue.

### Pictures and texture sets in game buffers

`port/x1_picture.c` (`include/x1_picture.h`) covers what the console moved with image transfers: decoded pictures, such as the JPEG pictures of the title, the menus and the game over screen, that went into a picture buffer or into texture memory.

| Function | Purpose |
| --- | --- |
| `x1_picture_image(owner, width, height)` | A runtime image tied to a decode destination, any address that stays the same while the picture is in use. The caller fills it with `zr_image_update` |
| `x1_picture_draw` | Draws an image as one sprite into the frame, in pixels of the console's drawing space, with a given state or the state of a plain transfer (`x1_picture_transfer_state`: texels replace colour and alpha, nearest sampling, no blending, no tests, no depth write) |
| `x1_picture_release` | Destroys the image of a destination |
| `x1_picture_area_set`, `x1_picture_read` | The opposite transfer: reading a rectangle of picture memory as RGBA, from a registered area or else from the last finished frame. The JPEG encoder uses it for snapshots and save thumbnails |
| `x1_picture_set_load(buffer, path)` | Opens the twin of the texture set at `path` for the game buffer the set was read to, in place of the buffer's earlier set, and returns its image count or -1 |
| `x1_picture_set`, `x1_picture_set_path`, `x1_picture_set_release`, `x1_picture_set_release_range`, `x1_picture_set_count` | The set of a buffer and its release |

A texture set twin is opened by path with `x1_texture_set_open` (`port/x1_boot.c`), which reads the key from `twin:<path>`, opens the twin as a file with `zfs_twin_open_file`, checks its header and reads the pixels of each image. An image's pixels are freed once the image is made, so that the set keeps only those of the images not drawn yet. `x1_texture_set_image` and `x1_texture_set_image_palette` return the image that the console sampled with a base block, a buffer width, a pixel format and, for the second, a palette block, all counted as the converter recorded them. The image is created at first use and belongs to the set. The drawing code thus asks for a picture in the same terms it used to set the chip's texture registers.

### The shooting game

The shooting game (overlay 12) reads its files through its own file system and keeps them as loaded. `port/x1_xrg_models.c` registers the twins of its `.lex` and `.xtx` files and of the model and set entries of its background containers (`data\nisimori\*.rbg`, entries named `twin:<container>#<entry>`) when a file is read (`x1_xrg_models_file_read`, `x1_xrg_models_files_read`), moves them with a copy (`x1_xrg_models_file_copied`) and takes them back when the buffer or its range is freed. `port/x1_bxx_pictures.c` gives the images of its picture archives (`data\nisimori\*.bxx`). `x1_bxx_set_hash` computes a 64-bit hash over the bytes of the archive's texture set, the render pack names the set's twin `twin:bxx:<16 hex digits>` of that hash, and `x1_bxx_picture_image` returns the image of one rectangle by its pixel format, buffer width, rectangle and palette block. The set is found by its bytes, so the same set gives the same pictures wherever it was read from. See [minigames](minigames.md).

## Picking and the debug drawing

The debug panels, the windows shown with F1, which the code calls the overlay, include a pick tool: a click on the game picture names the model or 2D draw under the pointer. A scene draw names its model through its item's key, whose owner kind and number say who entered the model (see [Keys of model entries](#keys-of-model-entries)), and every draw names its layer. The 2D draws of a frame are also tagged by the pass they come from (`X1_PICK_TAG` of `include/x1_pick.h`: the effect passes, the model library's screen passes, the frame's final passes, a draw queued for the flush) through `zr_frame_set_tag`, and the tool describes a tag for draws of the scene layer, where the layer alone does not say what a draw is. The tags are set only while the tool is in use, so otherwise each step costs one test of `x1_pick_on`. `port/x1_debug_pick.c` turns a key or a tag into a description. The world drawing of the debug tools, the walk mesh, camera zones and trigger areas drawn over the scene, is drawn by the base from the game's data (`port/x1_debug_world.c`). See [debug tools of Episode I](debug-tools.md) and [world drawing, free camera, picking and render views](../base/debug-world-tools.md).

## Limits

- A model whose twin is not registered is not drawn.
- A texture window that the converter could not cover from the paired set is drawn untextured. The known data set has three such windows, see [disc conversion](conversion.md#pairing-models-with-texture-sets).
- Drawing that the console did through chip features without a counterpart in the render services is described in each site's comment, for example the alpha byte tests of the shadow volumes.

## How it is checked

Tests against the user's converted packs and a graphics device check the render step's order, that the entry side groups the blocks of real models as the routing rules say, that the draw items of a flush follow the flush order, that the keys of a map and a character stay the same over frames where other models enter before them, leave or are culled, that the light sets hold the layout's lights, that shadows darken only their footprint, and that text, windows, the menus' print module, JPEG pictures and the shooting game's twins come out as expected. Tests that need data or a device skip when they are missing. See [automated checks](../guide/checks.md).
