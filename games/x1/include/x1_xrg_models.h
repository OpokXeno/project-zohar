/* The models of the shooting game (overlay 12) and their twins.
 *
 * The shooting game reads its files through its own file system (src/ov12/rg_filesys.c):
 * every file is read whole into a buffer of its heap and kept as loaded. Two kinds of file
 * hold models:
 *
 *   - the robots and weapons are actors of the main game, drawn by the actor library from
 *     a model file (.lex), a texture set file (.xtx) and a joint file (.jnt) of data\robo\
 *     and data\weapon\robo\ (xrg_actor.c). The model is read as a private copy of the file
 *     (RgFileSysDup), the set is shared between the actors that read it
 *   - the backgrounds, the floor of the selection screen and the shot models are entries of
 *     the background containers data\nisimori\*.rbg (NBGL, the link container of
 *     rg_linkdata.c), drawn by xrg_dispmodel_impl.c straight out of the container's buffer
 *
 * The converter gives each model and set a twin (games/x1/convert/x1_convert.h): a file by
 * its path, an entry of a container as "twin:<container>#<entry index>". This file registers
 * the twins with the model library when the file system reads a file, moves them with a
 * copy, and takes them back when the buffer is freed, so that the model library's draw calls
 * find the twin of the bytes they are given. The bytes stay as loaded. */
#ifndef X1_XRG_MODELS_H
#define X1_XRG_MODELS_H

#include <stddef.h>

/* A file of the shooting game was read into data from the game path path (root and name as
 * the file system joined them). Registers the twins of a .lex, an .xtx or the model and set
 * entries of an .rbg container. Other files are ignored. */
void x1_xrg_models_file_read(const char *path, const void *data);

/* The bytes of a file were copied from one buffer to another (RgFileSysDup): the twins of
 * the copy are those of the original. */
void x1_xrg_models_file_copied(const void *from, const void *to);

/* The buffer data of a file is about to be freed: its twins and those of its entries are
 * taken back. */
void x1_xrg_models_file_freed(const void *data);

/* The selection screen reads the files of the robot it shows by itself, into buffers of
 * an arena of its own (rg_select_robot.c): count files, the game path of file i at
 * paths + i * path_stride and its bytes at buffers[i]. Registers them like
 * x1_xrg_models_file_read. */
void x1_xrg_models_files_read(const char *paths, int path_stride, void *const *buffers, int count);

/* The memory from base to base + size is about to be freed: every twin registered here for
 * bytes inside it is taken back. */
void x1_xrg_models_range_freed(const void *base, size_t size);

/* The number of model and set entries of the containers registered now (for tests). */
int x1_xrg_models_entry_count(void);

#endif
