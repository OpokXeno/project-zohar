/* Mods: the folders and packs that change a game's files, as the player has them.
 *
 * A mod is a folder or a pack (.zpk) whose files mirror the game's file system, with a manifest
 * mod.toml at its top (an entry "mod.toml" of a pack). A file of a mod replaces the game file of
 * the same path; a file "<container>#<n>" replaces member n of a container (zgame.h,
 * ZGameModding); the folder "<path>.edit/" beside a game path holds the editable forms of that path:
 * "<path>.edit/NN.png" replaces picture NN of the path's twin, "<path>.edit/movie.mkv" plays in place
 * of the movie at path (zv.h, ZV_MOVIE_FORM), and other forms (a model, a sound, a script in a form a
 * person edits) are imported by the game's hooks. The mods of a game live in the
 * user's folder mods/<game id>/ (zp.h, ZP_PATH_MODS), and the player chooses which are active and
 * in which order. A session mounts the active ones above the game's packs, the first lowest, and
 * above them the generated layer: the containers recomposed from the members of every mod, the
 * files and entries imported from editable forms and the twins of the files the mods change, built once per set of mods
 * and kept in a cache folder. docs/base/mods.md describes the whole.
 *
 * These functions are for the program and the tools alike. A list is used from one thread at a
 * time; zmod_layer_prepare may run on a thread of its own while nothing else changes the list. */
#ifndef ZOHAR_ZMOD_H
#define ZOHAR_ZMOD_H

#include "zohar/zbase.h"
#include "zohar/zfs.h"
#include "zohar/zgame.h"

ZOHAR_EXTERN_C_BEGIN

/* What the name of the folder of a path's editable forms adds to the path: "<path>.edit", so that
 * the file and its forms lie side by side on disk and in one mod. */
#define ZMOD_FORMS_SUFFIX ".edit"

/* ---- A mod and its manifest ---- */

/* The fields of mod.toml, all strings. id, name, version and game are required; id holds lowercase
 * letters, digits and the characters - _ . only, since the active list names mods by it. */
typedef struct ZmodManifest {
    char id[64];
    char name[128];
    char version[32];
    char game[16];
    char author[128];
    char description[1024];
} ZmodManifest;

typedef struct ZmodInfo {
    char path[1024]; /* the folder or the pack */
    bool pack;       /* a pack, else a folder */
    bool valid;      /* the manifest was read, is sound and names the game */
    char error[512]; /* why the mod is not valid, empty when it is */
    ZmodManifest manifest;
} ZmodInfo;

/* Parses the text of a manifest. Z_OK, or Z_ERROR_FORMAT with the reason in error. */
int zmod_parse_manifest(const char *text, size_t size, ZmodManifest *out, char *error, size_t error_size);
/* Looks at the mod at path and reads its manifest. game_id, when not null, is the game the mod must
 * name. info->valid and info->error say what was found; the return is Z_OK when the path is a
 * folder or a pack that could be read, Z_ERROR_NOT_FOUND or the pack's error otherwise. */
int zmod_read(const char *path, const char *game_id, ZmodInfo *info);
/* Calls file once for each file of a mod, with its game path (the key the file system finds it by)
 * and its size, the manifest left out. Returns the number of files or a negative ZError. */
int zmod_files(const ZmodInfo *mod, void (*file)(void *user, const char *path, uint64_t size), void *user);

/* Writes every file below a mod folder, its mod.toml included, into one pack of the override kind
 * at out, which mounts like the folder: each file under its game path, a file below the top folder
 * "twin" under the key "twin:<path>". The pack is written beside out and renamed when it is
 * complete. entry (may be null) is called with the key of each file. Returns the number of files,
 * or a negative ZError with the reason in error. */
int zmod_pack_folder(const char *folder, const char *out, void (*entry)(void *user, const char *key), void *user,
                     char *error, size_t error_size);

/* ---- Lists of mods ---- */

typedef struct ZmodList ZmodList;
ZmodList *zmod_list_create(void);
void zmod_list_destroy(ZmodList *list);
int zmod_list_count(const ZmodList *list);
const ZmodInfo *zmod_list_at(const ZmodList *list, int index);
/* Reads the mod at path (zmod_read) and adds it at the end, valid or not. Returns zmod_read's result. */
int zmod_list_add(ZmodList *list, const char *path, const char *game_id);
/* Adds every folder and every .zpk directly inside folder, in the order of their names: the mods of
 * a game in the user's folder. A folder that does not exist adds none. Returns the number added. */
int zmod_discover(ZmodList *list, const char *folder, const char *game_id);
/* The active mods: the valid mods of found that the list names, ids separated by ',', in that
 * order, added to out (the first lowest). problem gets one line for each id that names no mod or
 * names one that is not valid, and for each id named twice (the first place counts). Returns the
 * number added. problem may be null. */
int zmod_activate(const ZmodList *found, const char *active, ZmodList *out,
                  void (*problem)(void *user, const char *text), void *user);

/* ---- Mounting ---- */

/* The generated layer's place: above every mod. */
#define ZMOD_LAYER_PRIORITY (ZFS_OVERRIDE_PRIORITY + 1000)
/* Mounts the valid mods of list, mod i at ZFS_OVERRIDE_PRIORITY + i, each logged with its number of
 * files on log_channel, a mod that cannot be mounted logged as an error and left out. Returns the
 * number mounted. */
int zmod_mount(ZfsSystem *files, const ZmodList *list, int log_channel);

/* ---- Conflicts ---- */

enum {
    ZMOD_CONFLICT_FILE = 0,           /* two mods hold the same file */
    ZMOD_CONFLICT_MEMBER = 1,         /* two mods replace the same member of a container */
    ZMOD_CONFLICT_IMAGE = 2,          /* two mods replace the same picture of a twin (<path>\NN.png) */
    ZMOD_CONFLICT_FILE_AND_MEMBER = 3 /* one mod holds a whole container, another a member of it */
};

typedef struct ZmodConflict {
    int kind;         /* ZMOD_CONFLICT_ */
    const char *path; /* the file, the member ("<container>#<n>") or the picture's file */
    /* Places in the list: the mod whose file the game sees and the one whose file it hides. For a
     * whole container and a member, the member of a mod above the container's wins, and a container
     * above the member's hides it. */
    int winner, loser;
} ZmodConflict;

/* Calls conflict for each conflict between the valid mods of list, in the order of their paths.
 * modding (null for none) says which paths are containers. Returns the number of conflicts. */
int zmod_conflicts(const ZmodList *list, const ZGameModding *modding,
                   void (*conflict)(void *user, const ZmodConflict *c), void *user);

/* ---- The generated layer ---- */

typedef struct ZmodLayerJob {
    const ZGameModule *game;
    const ZmodList *mods;     /* the active mods, in order */
    const char *main_pack;    /* the game's main pack: the pack of each disc and render.zpk are beside it */
    const char *cache_folder; /* the folder of the generated layers, <data>/<game id>/modcache/ */
    int keep;                 /* the layers the folder keeps, the newest first: 0 for 4 */
    /* As in ZGameConvertJob, and a line for each file that was left without its twin or member. Each
     * may be null. Called on the thread that runs zmod_layer_prepare. */
    void (*progress)(void *user, const ZGameConvertProgress *progress);
    bool (*stop_requested)(void *user);
    void (*note)(void *user, const char *text);
    void *user;
    /* Filled by zmod_layer_prepare. */
    bool needed;           /* the mods change containers, forms or files with twins: the layer is mounted */
    bool built;            /* built by this call, not found in the cache folder */
    char path[1024];       /* the layer, when needed */
    uint8_t identity[16];  /* what the layer was built from: the mods and the game's packs */
    uint64_t containers;   /* containers recomposed from members */
    uint64_t forms;        /* paths whose editable forms were imported (ZGameModding.import_forms) */
    uint64_t twins, paths; /* twins and twin path entries written */
    double seconds;        /* the time the build took */
    char error[1024];
} ZmodLayerJob;

/* Finds the generated layer of job->mods in the cache folder, or builds it there when it is missing,
 * and deletes the oldest layers past job->keep. Z_OK with job->needed false when the mods change
 * nothing the layer would hold; Z_ERROR_BUSY when stopped (nothing is left behind); another ZError
 * with job->error. The layer is a pack to mount at ZMOD_LAYER_PRIORITY. */
int zmod_layer_prepare(ZmodLayerJob *job);

ZOHAR_EXTERN_C_END

#endif
