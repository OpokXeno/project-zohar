# Models

Every 3D model of both games, characters, places, objects and the models inside effects, is extracted as a glTF 2.0 file, the common format that Blender and most 3D programs open. You can reshape a model, move its vertices, add or delete triangles and repaint its vertex colours. The skeleton and the animations stay the game's.

[← Back to Modding](README.md)

## Where a model goes

A model lives in `models/`, in the folder of the game path of its file, as `model.gltf` with its data file `model.bin`:

```text
models/data/char/pc/kosmos.lex/model.gltf      KOS-MOS's model
models/data/char/pc/kosmos.lex/model.bin
```

A model that lies further inside its file is named by its place, such as `model@64.gltf` (a model inside an effect file). Keep the name the extraction gave.

The model shows its textures from the extracted pictures in `textures/`, so extract its texture file together with it to see them in your 3D program:

```text
zmod extract --game x1 my-tree data/char/pc/kosmos.lex data/char/pc/kosmos.xtx
```

A picture you repaint in `textures/` then shows on the model too. The pictures themselves go into a mod as PNG files ([Pictures](pictures.md)), never inside the model.

## How a model is organised

A model is made of numbered blocks, one object in the 3D program each, named by its number first: `000 kosmos_kubi`, `001 kosmos_body` and so on. The game finds the blocks by those numbers, which the file also keeps in each object's custom properties (`zohar_block`). The joints of the skeleton are named by their number too (`part 00`, `part 01` and so on), and the materials are `material 00`, `material 01` and so on.

## What you can change

| Change | Allowed |
| --- | --- |
| Move, add and delete vertices and triangles of a block | Yes |
| Texture coordinates (UVs), normals, vertex colours | Yes |
| Move, turn or scale the object of a block that is not bound to the skeleton | Yes, its vertices move with it |
| Weights of a vertex, among the joints its block already uses | Yes |
| Give triangles another material of the same model | Yes |
| The colour values of a material: `color`, `specular`, `specular_exponent`, `alpha_scale` | Yes, in the material's custom properties |
| Delete a block's object | The block is drawn empty |
| Add a new object, a block the model does not have | No: the game addresses the blocks by their numbers |
| Add, rename or reorder joints | No: the game's animations drive the joints by their place |
| Add a material, or change any other value of a material | No |
| Animations, poses | Not in the file: the game uses its own animation data |

A vertex colour of 0.5 (128 of 255) is the console's full brightness. Higher values brighten the texture, lower ones darken it.

## Saving

Save the model into the same folder under the same name, either as `model.gltf` with its `model.bin`, or as one binary file `model.glb`. When you switch to `.glb`, delete `model.gltf` and `model.bin`, because a folder may hold only one of the two forms.

Then run `zmod diff` and `zmod check` as for any change ([Making your first mod](first-mod.md)). `check` builds the model as the game will and names anything it refuses, such as a vertex weighted to a joint its block does not use, with the joints that block may use.

## Notes for Blender

- Open the model with File > Import > glTF 2.0 and choose `model.gltf`.
- New geometry has to belong to an existing block: model it inside that object, or join it into the object.
- Keep the names of the objects and of the materials. The game finds a block by its custom properties first and by the number its name starts with when they are missing.
- Leave the armature (the skeleton) as it is.
- Export with File > Export > glTF 2.0 into the same folder, as glTF Separate (`model.gltf` with `model.bin`) or glTF Binary (`model.glb`). Tick Custom Properties under Include, so that the block numbers and the material values are written with the model.
- If the exporter writes picture files beside the model, delete them. Pictures belong in `textures/`, and `zmod check` reports a picture below `models/` as an error.

## More detail

[Models as glTF](../base/model-forms.md) describes every part of the file, what the import keeps and how the game finds an edited model.
