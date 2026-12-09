# World drawing, free camera, picking and render views

Four debug tools work on the game's world and picture rather than on its records. **World drawing** draws lines, shapes and labels in the game's world coordinates over the picture: walk meshes, trigger areas, the positions of characters. The **free camera** lets a person fly through the world while the game goes on with its own camera. The **pick tool** answers "what is this pixel": which draw put it there and in which layer, which model and who entered it, which world point lies under it, which world shapes cover it. The **render views** show the picture in other ways: wireframe, depth, overdraw, the state of each draw, the first N draws only.

All four only look. They change what is drawn in the window, never the game's records, so they are there without the tester tools, and they never reach the game picture: captures of the game picture, `zr_target_read` and the picture hash of an automated run are the same with any of them on. The base provides the mechanism and its panels and actions, and works for every game. A game supplies what only it knows: its camera, its layers, the names of its draws. The usage tour is in [Debug tools](../guide/debug-tools.md), the panel and action machinery in [Debug panels](debug.md) (which the code calls the overlay), and what Episode I provides in [Debug tools of Episode I](../x1/debug-tools.md).

[← Back to the index](README.md)

## World drawing

`zdbg_world.h` lets a game declare **layers**: named sets of shapes, each switched on or off by a person. While a layer is on, the overlay object calls the layer's `emit` function each time the overlay object builds its interface, and the function submits primitives in world coordinates by reading the game's records. Layers only read. While every layer is off nothing is called and nothing is drawn.

### Layers

A `ZdbgWorldLayerDesc` gives an id (`x1.walk_mesh`), a title and an optional help text (string keys, since layers are for testers), the `emit` function, an optional `unavailable` function that says why the layer has nothing to show now ("only in a field place"), and an optional `describe` function for the pick tool. `zdbg_add_world_layer` adds a layer, off. A layer added again with the same id replaces the old one in its place and keeps its switch, and a switch set before the layer exists (from the command line, at the start of a run) is kept for it.

The overlay object registers the panel `base.world` and three actions. `world.layer name=ID on=0|1` switches a layer, or every layer with the name `all`. `world.labels on=0|1` shows or hides the labels. `world.depth on=0|1` chooses whether shapes are hidden by the scene in front of them. A game can add a block of its own at the end of the panel (`zdbg_world_set_panel_extra`), for example a link to its own drawing switches.

### The camera and the projection

The base cannot know a game's camera, so the game gives a **view source** (`zdbg_world_set_view_source`): a function that fills a `ZdbgWorldView` with the camera of the picture shown now, or returns false when the game shows no world (a menu, a movie). The view is a 4 x 4 matrix from world to clip space, the scale and offset from the result of the divide to pixels of the 512 x 448 game picture, and the picture's size. The view source is asked each time the overlay object builds its interface while a layer is on.

Lines and filled shapes are clipped against the near plane, the far plane and w = 0 before the divide, so a shape that passes behind the camera is cut where it leaves the view instead of being drawn mirrored. They are not clipped in x and y: the drawing is cut at the edges of the picture instead. The overlay object maps the picture's pixels to the rectangle the picture takes in the window (`zdbg_overlay_set_picture_rect`), so the shapes stay on the picture at any window size, scale mode and internal resolution.

The interface built in the program's main turn is shown with the next frame the game draws, and that frame draws with the camera the turn saw. The shapes therefore match the picture also while the camera moves.

### Primitives

Inside `emit`, a layer submits:

| Call | Shape |
| --- | --- |
| `zdbg_world_line` | A segment |
| `zdbg_world_polygon` | An outline, closed or open, up to 16 points |
| `zdbg_world_convex`, `zdbg_world_triangle` | A filled convex polygon or triangle, with an optional outline |
| `zdbg_world_box` | The twelve edges of a box along the world's axes |
| `zdbg_world_circle` | A circle of 24 segments in a plane through the centre, normal to one axis (axis 1 is the ground plane of x and z) |
| `zdbg_world_sphere` | Three circles, one in each plane of two axes |
| `zdbg_world_text` | A short label centred on a world point, while labels are on and the point is in view |

Colours are RGBA with red in the low byte.

### On top or hidden by walls

Shapes are drawn in one of two ways. By default the overlay object draws them into its background list, over everything in the picture, which shows a trigger area even behind a wall. With `zdbg_world_set_hidden_by_walls(true)` (the action `world.depth`), lines and fills become **debug geometry** of the renderer instead: `zdbg_world_geometry` gives them as a `ZrDebugGeometry`, and the program passes it to `zr_context_set_debug_geometry`. The render services draw that geometry after the frame and before the overlay object, with a depth test against the frame's own depth buffer, so the scene in front of a shape hides it. The depth of the shapes is computed through the shown frame's scene view whose clip matrix equals the view source's matrix. When no such view exists, the geometry is drawn on top. Labels stay on top in both ways.

`zdbg_world_layer_info` gives, for each layer, its switch and what it submitted and drew in the last frame. `zdbg_world_layer_measure` runs one layer's `emit` through the projection without drawing, which tests and checks use to see that a layer produces shapes in a given place.

## The free camera

The free camera (`zdbg_freecam.h`) is a debug view of the world from any place, flown with the mouse and keyboard or a gamepad. The game goes on underneath with its own camera: characters still walk relative to it, and the game's logic sees nothing different. Only the drawing uses the free pose.

### What the base does

The base keeps the controller: the pose, its movement, the input it takes, the panel `base.freecam` and the actions `freecam.*`. The pose (`ZdbgFreecamPose`) is a position, yaw, pitch, roll and field of view in one convention for every game: up is +y, at yaw and pitch 0 the view looks along -z with +x to its right, yaw turns left as it grows and pitch looks up as it grows, in radians. A game whose world or angles differ converts in its callbacks.

The camera moves on the wall clock, once per main turn (`zdbg_freecam_turn`), whatever the game's speed, also while the game is paused. Movement eases in and out over a short time so that a tap does not jerk the view. The speed is constant, 15 units per second at the start, about three times the games' run. The wheel changes the base speed by half at each step, and the program shows the new speed over the picture for a moment (`zdbg_freecam_notice`, among the overlay's notices at the top right). A long gap between turns, such as a load, moves it no further than a tenth of a second would. The camera starts **attached** to the game camera: until something moves it, it follows the game camera's pose. `zdbg_freecam_home` attaches it again.

Input reaches the camera through `zdbg_freecam_event`, which the program calls twice for each event: before the overlay object, where it takes only an ongoing mouse look or orbit (so a drag that began on the picture is not stolen by a panel), and after the overlay object, for the events the overlay object did not use. An event the camera takes goes neither to the overlay object nor to the game. While the camera is on it takes its movement keys, the right mouse button for looking, the left button with Alt for orbiting, the wheel for speed (with Alt, the field of view), and with the gamepad mode the sticks and triggers. Releases always reach the game's input too. F9 turns the camera on and off (the program checks that key itself), and F10 leaves the keyboard to the game while the camera stays where it is, so the player can be walked under a fixed view (`zdbg_freecam_set_game_keys`). The full key list is in [Debug tools](../guide/debug-tools.md).

| Action | Effect |
| --- | --- |
| `freecam.on [force=1]`, `freecam.off` | On, attached to the game camera, or off with the input given back |
| `freecam.home` | Back to the game camera |
| `freecam.player` | Behind and above the game's player point, looking at it |
| `freecam.save` | Gives the pose drawn now to the program (`zdbg_freecam_set_save`), which adds it to `camera_shots.toml` in the data folder (`app/camera_shots.cpp`) with the place, the moment and the `freecam.set` line that shows it again, and the picture, which tells the exact frame of a cut scene |
| `freecam.set pos=X,Y,Z yaw= pitch= fov= roll=` | A given pose, detached. Angles in degrees, parameters left out keep their value |
| `freecam.no_culling`, `freecam.no_filters`, `freecam.no_fog` `on=0|1` | Drawing switches, below |
| `freecam.pad on=0|1` | The gamepad flies the camera |
| `freecam.game_keys on=0|1` | The keyboard stays with the game |
| `freecam.speed value=` | The base speed in world units per second |

The free camera changes the pictures of a run. While an input recording is being made or played it is refused (`zdbg_freecam_refusal` says why), because the recording's pictures would no longer be the game's. A request with `force=1` passes, for automated checks that use the camera on purpose.

### What a game must provide

A game makes the free camera work by doing three things.

First, it gives the controller two callbacks with `zdbg_freecam_set_game`: `game_pose`, the game camera's pose now in the base's convention (false when the game shows no world), and `player_point`, a point to look at for `freecam.player`, such as the controlled character's chest or the battle camera's target.

Second, at each **drawing scope** (each place in its drawing code where the game sets up its camera for drawing the world) it asks `zdbg_freecam_active`, one atomic read, and when the camera is on it takes `zdbg_freecam_view` and draws with that pose instead of its own camera's. This replacement must be limited to drawing: every computation that uses the camera for the game's logic (movement relative to the camera, which objects are active, where text balloons go) keeps the game's camera. While the view is **attached**, the game must draw with its own camera's pose through the same path, and that must give the same picture as without the free camera. That is the check that the redirection is right. The view's `serial` changes with every change of the pose, so a game can rebuild its camera only when needed.

Third, it applies the switches (`zdbg_freecam_switches`), which are 0 while the camera is off: `ZDBG_FREECAM_NO_CULLING` draws every block the game hands to the scene, whatever its bounds, `ZDBG_FREECAM_NO_FILTERS` turns off screen filters (motion trails, blurs, effects that redraw captures of the picture), and `ZDBG_FREECAM_NO_FOG` turns off fog. Each changes only what is drawn.

### Culling for the free view

A game decides which blocks to draw with a view rule that runs for its own camera. If the free view took that decision over, the game's level of detail, sort and culling state would follow the free pose and the game would no longer run as without the tool. If it kept the decision, the free view would miss everything the game left out for its own camera. The scene renderer resolves this (see [The scene renderer](render-scene.md#which-blocks-a-view-draws)). The game enters its models with its own camera, as without the free camera, and hands every block to the scene with the reasons its rule gave. It marks the camera of its own views as the one its rule ran for (`ZR_VIEW_CAMERA_CALLER_CULLS`), and the scene keeps exactly the game's decision for those. The free view's camera does not carry that mark, so the scene tests every block against the free camera's own frustum, the blocks the game's rule left out included, and the switch "no culling" marks it to draw every block (`ZR_VIEW_CAMERA_DRAW_ALL`). A game that gives the free view's camera the id of the game camera it stands in for, as Episode I does, counts a camera cut when the free camera takes or gives back that place, so that nothing kept from frame to frame mixes the two views.

What the game decides before it enters a model is still the game camera's: a character the game leaves out because it stands too far from its own camera stays out of the free view. Very large faces close to the camera can vanish because the vertex stage drops a triangle whole when a vertex leaves the clip volume.

## Picking

The pick tool (`zdbg_pick.h`) tells, for one pixel of the game picture:

- The draw of the frame that put the pixel there: 3D scene, 2D or effect, its layer, its model and block, texture, family, blend and depth state, its item key and its number in the frame, with what the game says about who entered the item or about the 2D draw's tag.
- The world point of the 3D scene under the pixel, from the scene's depth.
- The shapes of the world layers that are on under the pixel.

With the panels shown (F1), a click with Ctrl on the picture where no panel is picks. With the tool armed (the panel's switch or `pick.arm on=1`), a plain click picks, and moving the pointer shows a one-line preview of what is under it. The overlay object takes such a click, so the game does not see it. `pick.at x=X y=Y` picks from the console or the command line (with `window=1` the coordinates are window pixels) and writes the result to the log. `pick.clear` forgets the pick. The picked draw is marked in magenta in the window (`zr_views_set_highlight`), never in the game picture, and the mark follows the same item into later frames while the game runs: the draws of the item with the same key, pass, model and block.

### How a pick finds its draw

A pick needs the draws of the frame on screen, which the render services do not normally keep. While the tool is **in use** (its panel open, armed, a pick shown or one waiting), `zdbg_pick_turn` asks the renderer to keep each frame's draws (`zr_views_keep_frames`), and the game tags its 2D draws (`zdbg_pick_tags_on`). Otherwise nothing is kept and the cost is one test per tag the game would set. A request made when the frame on screen was not kept waits for the next kept frame, or is answered at once while the game is paused.

`zr_views_pick` in the render services does the work. It draws the kept frame again into targets of its own, each draw writing its own number as its colour instead of its colour, with the frame's own depth and alpha tests, so a pixel ends up holding the number of the draw that wrote it last. A blended draw counts only where it changes the picture noticeably (its alpha or colour above 2 of 255), so a fade at alpha 0 or the clear corners of a sprite do not hide what is under them. An effect that draws a copy of the picture over it, as screen filters do, is told apart and reported as "over" the real draw. A second pass draws the 3D scene alone for its depth, and the world point comes from that depth through the frame's scene view (`zr_views_unproject`). Both passes run once per kept frame, at the first pick, and are read back whole, so later picks of the same frame read memory.

The pick takes pixels of the 512 x 448 picture at any internal resolution: the target pixel that samples that point is read.

### Keys, layers and tags

The renderer knows models and blocks but not what they mean in the game. Three labels let the game say:

- A scene draw item carries its **item key** (`ZrDrawItem.key`), the 64-bit value that names the block's geometry across frames. The game builds it from who entered the model, so it also says, in the game's terms, whose model it is: an actor, the map, an effect. The renderer keeps it in the item's record.
- Every draw belongs to a **layer** of the frame: the scene, world effects, the interface or a pass over the whole picture (see [Rendering](render.md#layers)). The pick tool shows it for every draw.
- A 2D draw can carry a **tag**, set with `zr_frame_set_tag` before the draws it covers: a 32-bit number of the game's choosing that names the pass the draw comes from. Tags are kept only while the views keep the frame, so they cost nothing otherwise.

The game gives two describe functions with `zdbg_pick_set_game`: one that turns a scene item's record (key, model, block, texture set) into a few lines of text, and one for a 2D tag, which the tool asks only for draws of the scene layer, since outside it the layer says what the draw is. A world layer tags its shapes with `zdbg_world_pick_tag` and describes a tag with its `describe` function. `zdbg_world_pick` runs every layer that is on through the projection without drawing and keeps the shapes under the pixel: a line within a few pixels, the inside of a filled shape, the inside of a ring on the ground. Hits come nearest first, and between two at about the same distance, the one covering the smaller part of the picture first, so a ring on a floor comes before the floor.

`zdbg_pick_world_point` gives the world point of the last pick. The program passes it to the free camera as the point that orbiting turns around (`zdbg_freecam_set_orbit_point`), so a person can pick something and orbit around it.

## Render views

The render views (`zr_views.h`, with the panel and actions of `zdbg_render_views.h`) draw the last executed frame again, from the draws it recorded, into targets of their own, and show that picture in the window instead of the game target. The game target, the capture slots the game draws from and the game's depth are never written by a view, so the game's frames, its reads of its picture and the run's picture hash are the same with a view on. The window, `zr_context_read_window` and the source `ZR_SOURCE_VIEW` show the view, so `--capture` captures it.

| View | What it shows |
| --- | --- |
| `normal` | The picture as drawn, subject to the switches and the draw limit |
| `wireframe` | The edges of every triangle on black |
| `wireframe_over` | The same over the picture |
| `depth` | The depth buffer as a grey ramp, near is light |
| `no_textures` | Vertex colour and lighting alone |
| `textures_only` | The textures without the vertex colour |
| `overdraw` | How many draws wrote each pixel, as a heat ramp |
| `states` | Each draw tinted by its blend and tests: grey opaque, yellow without depth write, green alpha-tested, blue blended, red added, purple subtracted, magenta other |
| `layout` | Each 2D draw tinted by its anchor across a wide picture, over the scene as drawn: green in the middle, blue to the left edge, red to the right edge, yellow from edge to edge, purple scaled to fill, grey in the picture's own coordinates. White lines mark the sides of the original picture and yellow lines the interface width |
| `texture_levels` | Each pixel of a mipmapped texture coloured by its level: blue at level 0, then cyan, green, yellow, red, magenta, and white at level 6. Scenery drawn with the card's level (`video.mipmaps` `scenery`, `video.anisotropy`) shows the level it uses, blue wherever it samples as without levels. Other draws are grey |

Switches leave out kinds of drawing: the 2D interface, the 3D scene, effects (2D draws that sample a capture or the auxiliary target), fog, or the scene draws of one vertex program family. The **draw limit** shows only the first N draws of the frame, the last one marked in magenta, which lets a person step through a frame draw by draw.

The depth view maps depth to grey from the nearest depth drawn in the picture to the farthest, both taken from the picture itself (its 99th and 1st percentiles), because the games' projections put their far plane almost at infinity and a fixed ramp would show nothing. The mapping is either the raw stored depth, which crowds far things into the dark end, or the linear distance along the view, derived from the frame's first perspective scene view (`zr_views_depth_mapping`). A range setting moves the black end closer. In the depth view the 2D interface and the effects do not write depth, so the ramp is the 3D scene's.

| Action | Effect |
| --- | --- |
| `render.view name=` | One of the views above |
| `render.option name= on=0|1` | `hide_2d`, `hide_scene`, `hide_effects`, `hide_fog`, `hide_interface`, `hide_family_N` (N from 1 to 7), `depth_linear` |
| `render.step n=` | 0 for every draw, N for the first N draws |
| `render.depth_range percent=` | The far end of the depth ramp, 1 to 100 percent |
| `render.heat max=` | The overdraw count shown white |
| `render.layout` | Counts the draws of the kept frame that a wide picture reveals, and lists the first by their number in the frame |

A draw is **revealed** when it is anchored to the middle and shows something in the picture outside the sides of the original one: a window that waits beside the original screen, or a bar that the original screen's edge cut. A screen laid out for a wide picture has none but what it means to show there. `render.step n=` with a listed number shows the draw. The counts and the mark of each draw are in `ZrViewStatus.layout_revealed` and `ZrViewDrawInfo`.

### How a view is drawn

A frame is kept for the views only while a view is on, debug geometry is set, or a tool asks for it. Each executed frame then copies its draw records (pipeline description, draw parameters, texture, vertex range, kind, layer, scene item and tag), its vertices and indices, its scene views and its starting picture. A view is drawn once per frame, and again when its settings change while no frame comes, so a paused game can be inspected view by view. With every view off, the frame services keep nothing, and the cost is a test of one flag per frame and per scene item.

The device layer draws a view with pipelines that have a `view` field (`ZR_GPU_VIEW_*`), which replace the colour the fragment stage computes after its texture function and alpha test: a flat colour, a tint, a count for overdraw, the texture alone, or a draw's number for picking. The wireframe uses the card's drawing of triangle edges where the device offers it. Without that feature, ordinary draws get their edges drawn as lines, and the draws whose vertices the card's vertex stage computed are left out of the wireframe, which `ZrViewStatus.card_lines_missing` reports. The depth and overdraw pictures are made by resolve passes of the device layer.

Some things cannot be drawn again exactly. The game's depth and mask buffer cannot be copied, so a view starts from the frame's starting picture with depth and mask cleared: a frame that clears them itself, as the games' frames do, is unaffected. Draws into an auxiliary target are counted but not drawn again, and draws that sample an auxiliary target read it as the frame left it. The same holds for a stretch the game draws into a page of an effect (`zr_target_page_begin`, see [Rendering](render.md#what-a-game-draws-in-one-logic-frame)): its draws, clears and captures are left out, and the draws that read the page's slot read the page as the frame made it.

A view captures its own picture where the frame captures the game's, and keeps those captures into the next frames as the frame keeps its slots. A draw that reads a capture (a screen filter, a trail of the frame before, a fade between pictures, the page of an effect added over the picture) is drawn as the frame drew it in the views that recolor draws (no textures, textures only, states and layout): from a capture the view made it carries the view's own picture, where a recolored copy would cover everything drawn before it with one colour, and from a capture the view did not make, such as the page of an effect, it adds what the frame added. The overdraw counts it like any other draw. When the settings change, the view is drawn twice from the same frame, so that the first drawing fills the captures that the second one reads before the frame captures them again.

The glow of the render services (`video.glow`) is drawn again at its place in the frame, from the page the frame made, with the frame's base colour output and options, in the normal, wireframe-over and layout views, unless the effects are hidden.

At a raised internal resolution the views' targets take the game target's size and drawing space, so a view has the pixels of the picture it shows.

`zr_views_status` tells what the views know (whether a frame is kept, its draw counts by kind, the depth mapping and the depth range found), and `zr_views_draw_info` describes one draw of the kept frame: its kind, layer, family, state class, texture, blend selectors, tests, scissor, scene item with its key, and tag. The panel `base.render_views` lists the draws with these.

## How it is checked

Tests project known shapes through known views and check the clipping, the pixels and the pick order of world drawing. The free camera's pose, movement and input routing are checked without a window. Render views and picks draw known frames on the card and compare the pictures and pick results with what the test expects. Details are in [Automated checks](../guide/checks.md).
