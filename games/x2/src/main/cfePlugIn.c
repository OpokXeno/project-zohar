#include "common.h"
#include "shared.h"
#include "quadword.h"
#include "main/cfePlugIn.h"
#include "ov01/sb_vm.h"
#include "ov01/sb_natives.h"
#include "main/xgl_thread.h"
#include "main/movie_player.h"
#include "main/sound_driver.h"
#include "main/assert_fail.h"
#include "main/game_camera.h"
#include "main/xgl_mc_request.h"
#include "main/menu_draw.h"
#include "main/effect_request.h"
#include "main/msg_text_draw.h"
#include "main/cfe_entry.h"
#include "main/sef.h"
#include "main/cfe_list.h"
#include "main/cfe_track.h"
#include "main/cfe_node_pool.h"
#include "main/xgl_camera.h"
#include "main/xenoActor.h"
#include "main/xeno_actor_set.h"
#include "main/xgl_2.h"
#include "main/xgl_cd.h"
#include "main/xgl_studio.h"
#include "main/cfeEvaluate.h"
#include "main/face_point.h"
#include "main/cfe_init.h"
#include "main/msg_state.h"
#include "main/TiGlobalColl.h"
#include "main/TiWindBase.h"
#include "main/nml_model_set.h"
#include "main/pad.h"
#include "main/res_get_path.h"
#include "main/se_bank_load.h"
#include "main/xgl_font.h"
#include "main/xgl_render.h"
#include "main/game_data.h"
#include "main/fade_ctrl.h"
#include "main/game_pause_disp.h"
#include "main/xgl_cd_arena.h"

/* The modes of cfeListSetKeyMode / cfeListSetAngleKeyMode: set the key plain or linear (CFE_TRACK_LINEAR), or
 * plain and mark the list's tail to reset its first, second or both direction pairs (CFE_TRACK_RESET_*). */
#define CFE_KEY_MODE_PLAIN 0
#define CFE_KEY_MODE_LINEAR 1
#define CFE_KEY_MODE_RESET_BOTH 2
#define CFE_KEY_MODE_RESET_FIRST 3
#define CFE_KEY_MODE_RESET_SECOND 4

/* The text "0" of the default cases' assert(0). */

/* Sets key `key` of the value list to `value` in a CFE_KEY_MODE_* mode: plain (cfeListSetValue) or
 * linear (cfeListSetValueLinear), or plain with reset flags on the list's tail, which is then updated
 * (cfeTrackUpdateDirections). */
void x2_cfeListSetKeyMode(CfeTrackNode **list, int mode, int key, float value) {
    CfeTrackNode *tail;

    switch (mode) {
    case CFE_KEY_MODE_PLAIN: x2_cfeListSetValue(list, key, value); break;
    case CFE_KEY_MODE_LINEAR: x2_cfeListSetValueLinear(list, key, value); break;
    case CFE_KEY_MODE_RESET_BOTH:
        x2_cfeListSetValue(list, key, value);
        tail = x2_cfeListTail(*list);
        if (tail != 0) {
            tail->flags |= CFE_TRACK_RESET_FIRST | CFE_TRACK_RESET_SECOND;
            x2_cfeTrackUpdateDirections(*list);
        }
        break;
    case CFE_KEY_MODE_RESET_FIRST:
        x2_cfeListSetValue(list, key, value);
        tail = x2_cfeListTail(*list);
        if (tail != 0) {
            tail->flags |= CFE_TRACK_RESET_FIRST;
            x2_cfeTrackUpdateDirections(*list);
        }
        break;
    case CFE_KEY_MODE_RESET_SECOND:
        x2_cfeListSetValue(list, key, value);
        tail = x2_cfeListTail(*list);
        if (tail != 0) {
            tail->flags |= CFE_TRACK_RESET_SECOND;
            x2_cfeTrackUpdateDirections(*list);
        }
        break;
    default: x2_assertFailed("0", "../cfePlugIn.euc.c", 96); break;
    }
}

/* Sets key `key` of the angle list to `value` in a CFE_KEY_MODE_* mode: plain (cfeListSetAngle) or
 * linear (cfeListSetAngleLinear), or plain with reset flags on the list's tail, which is then updated
 * (cfeTrackUpdateDirections). */
void x2_cfeListSetAngleKeyMode(CfeTrackNode **list, int mode, int key, float value) {
    CfeTrackNode *tail;

    switch (mode) {
    case CFE_KEY_MODE_PLAIN: x2_cfeListSetAngle(list, key, value); break;
    case CFE_KEY_MODE_LINEAR: x2_cfeListSetAngleLinear(list, key, value); break;
    case CFE_KEY_MODE_RESET_BOTH:
        x2_cfeListSetAngle(list, key, value);
        tail = x2_cfeListTail(*list);
        if (tail != 0) {
            tail->flags |= CFE_TRACK_RESET_FIRST | CFE_TRACK_RESET_SECOND;
            x2_cfeTrackUpdateDirections(*list);
        }
        break;
    case CFE_KEY_MODE_RESET_FIRST:
        x2_cfeListSetAngle(list, key, value);
        tail = x2_cfeListTail(*list);
        if (tail != 0) {
            tail->flags |= CFE_TRACK_RESET_FIRST;
            x2_cfeTrackUpdateDirections(*list);
        }
        break;
    case CFE_KEY_MODE_RESET_SECOND:
        x2_cfeListSetAngle(list, key, value);
        tail = x2_cfeListTail(*list);
        if (tail != 0) {
            tail->flags |= CFE_TRACK_RESET_SECOND;
            x2_cfeTrackUpdateDirections(*list);
        }
        break;
    default: x2_assertFailed("0", "../cfePlugIn.euc.c", 140); break;
    }
}

const AlignedVector4 x2_cfeForwardVector = {0.0f, 0.0f, 1.0f, 1.0f};

/* The vector cfeForwardVector rotated by angles[0] about X and angles[1] about Y. */
void x2_cfeDirectionFromAngles(float *result, const float *angles) {
    Matrix4 matrix;
    AlignedVector4 vector = x2_cfeForwardVector;

    x2_xglMatrixStackUnit();
    x2_xglMatrixStackRotX(angles[0]);
    x2_xglMatrixStackRotY(angles[1]);
    x2_xglMatrixStackSave(matrix);
    x2_xglVectorMulMat(&vector, matrix, &vector);
    QuadwordCopy(result, &vector);
}

/* Number of characters of `text` equal to `character`; 0 for no text. */
int x2_cfeStrCountChar(const char *text, char character) {
    int count = 0;

    if (text == 0) {
        return 0;
    }
    while (*text != 0) {
        if (*text == character) {
            count++;
        }
        text++;
    }
    return count;
}

const char x2_cfeMesEmpty[8] = {0};
const char x2_cfeMesFontSettings[48] = "$bg3;$prop1;$han1;$xx0,22;$xx1,8;$xx2,0;";

/* The scratchpad, where each line is laid out before it is appended. */
#define CFE_MES_SCRATCHPAD ((char *)0x70000000)
/* The size of the scratchpad line and of the laid-out text. */
#define CFE_MES_BUFFER_SIZE 0x400
/* A leading '@' indents the first line by one space. */
#define CFE_MES_INDENT '@'
/* Where the font settings string is printed and its colour. */
#define CFE_MES_SETUP_Y 390
#define CFE_MES_SETUP_COLOR 0xFFFFFF

/* Lays the message text out line by line: each line gets a header byte of 1 and an x offset of
 * minus half its width (0 becomes 1) in front of it, built on the scratchpad and appended to a local
 * buffer, which then replaces the text. */
void x2_cfeMesLayoutText(char *text) {
    char result[CFE_MES_BUFFER_SIZE];
    char *start;
    int indent = 0;
    char *line;
    char *destination;
    int width;
    int last;

    start = text;
    result[0] = x2_cfeMesEmpty[0];
    memset(result + 1, 0, sizeof(result) - 1);
    x2_xglFontGetStringWidth(x2_cfeMesFontSettings);
    if (*start == CFE_MES_INDENT) {
        indent = 1;
        text = start + 1;
    }
    do {
        destination = CFE_MES_SCRATCHPAD;
        memset(CFE_MES_SCRATCHPAD, 0, CFE_MES_BUFFER_SIZE);
        if (indent) {
            CFE_MES_SCRATCHPAD[0] = ' ';
            destination = CFE_MES_SCRATCHPAD + 1;
            indent = 0;
        }
        line = destination;
        destination = line + 2;
        for (;;) {
            *destination++ = *text++;
            if (*text == '\n' || *text == 0) {
                *destination = *text;
                break;
            }
        }
        x2_xglFontPrint(0, CFE_MES_SETUP_Y, CFE_MES_SETUP_COLOR, x2_cfeMesFontSettings);
        line[0] = 1;
        width = x2_xglFontGetStringWidth(line);
        line[1] = -1 - width / 2;
        if (line[1] == 0) {
            line[1] = 1;
        }
        strcat(result, CFE_MES_SCRATCHPAD);
        last = *text++;
    } while (last != 0);
    strcpy(start, result);
}

/* Copies a message, turning each "\\n" into a newline; another escaped character is dropped (its place
 * is skipped). */
void x2_cfeMesUnescape(char *destination, const char *source) {
    while (*source != 0) {
        if (*source == '\\') {
            if (source[1] == 'n') {
                *destination = '\n';
            }
            source += 2;
            destination++;
        } else {
            *destination++ = *source++;
        }
    }
    *destination = 0;
}

/* The resource block the cfe object loaders read. */
typedef struct CfeResourceBlock {
    int pack;
    int texture;
    int hierarchy;
    int lookLink;
    int slotTable;
} CfeResourceBlock;

/* Loads resource `id` (waiting for the CD first), creates an actor for it with the block's pack and
 * texture and sets the pack as the culling map. */
XenoActor *x2_cfeLoadResourceObject(int id) {
    void *data;
    CfeResourceBlock *resource;
    XenoActor *actor;

    data = 0;
    do {
    } while (x2_xglCdServiceIfPending() != 0);
    if (x2_GameResLoadID(id, &data, 0, 0) == -1) {
        x2_assertFailed("GameResLoadID(Number, &Adrs, NULL, NULL) != -1", "../cfePlugIn.euc.c", 283);
    }
    resource = data;
    actor = x2_XenoActorAlloc();
    ((XenoActorKindView *)actor)->kind = (void *)id;
    actor->rsrc[XAct_Rsrc_MDL] = resource->pack;
    actor->rsrc[XAct_Rsrc_TEX] = resource->texture;
    if (resource->pack != 0) {
        x2_xglCullingMapSet((const PxyHeader *)resource->pack);
    }
    return actor;
}


/* The record of part `index` with its address computed index first (index * size + records), as the
 * original computes it for the two quadword copies below; `&group->records[index]` adds in the other
 * order (addu operands swapped). */
#define CFE_GROUP_RECORD(group, index) ((CfeEvalRecord *)((index) * sizeof(CfeEvalRecord) + (int)(group)->records))

/* Starts the records of every part of the group from the part's matrix: the position (w = 1), the Euler
 * angles (x from the pitch row, y from the heading of the third row, z the roll, reflected across pi when the
 * up row points down) and unit scale; both are kept as the initial values. */
void x2_cfeMapInitRecords(CfeMap *group) {
    float *matrix;
    int i;

    if (group->parts == 0) {
        return;
    }
    for (i = 0; i < group->parts->geometryCount; i++) {
        matrix = &group->matrices[i][0][0];
        group->records[i].evaluated[0].vector.x = matrix[12];
        group->records[i].evaluated[0].vector.y = matrix[13];
        group->records[i].evaluated[0].vector.z = matrix[14];
        group->records[i].evaluated[0].vector.w = 1.0f;
        group->records[i].evaluated[1].vector.x = asinf(matrix[9]);
        group->records[i].evaluated[1].vector.y = atan2f(matrix[8], matrix[10]);
        if (matrix[5] >= 0.0f) {
            double sine = matrix[1];

            group->records[i].evaluated[1].vector.z = asinf(sine / sqrt(1.0f - matrix[9] * matrix[9]));
        } else {
            double sine = matrix[1];

            group->records[i].evaluated[1].vector.z = 3.1415927f - asinf(sine / sqrt(1.0f - matrix[9] * matrix[9]));
        }
        group->records[i].evaluated[1].vector.w = 1.0f;
        group->records[i].evaluated[2].vector.x = 1.0f;
        group->records[i].evaluated[2].vector.y = 1.0f;
        group->records[i].evaluated[2].vector.z = 1.0f;
        group->records[i].evaluated[2].vector.w = 1.0f;
        QuadwordCopy(&CFE_GROUP_RECORD(group, i)->initial[0], &CFE_GROUP_RECORD(group, i)->evaluated[0]);
        QuadwordCopy(&CFE_GROUP_RECORD(group, i)->initial[1], &CFE_GROUP_RECORD(group, i)->evaluated[1]);
    }
}

/* The head of an actor's hierarchy as cfeLoadActorObject reads it. */
typedef struct CfeHierarchyHeader {
    unsigned char unmodeled_00[0x1C];
    int needsShared; /* +0x1C: set when the hierarchy needs the shared resource */
} CfeHierarchyHeader;

/* The shared resource the hierarchy loads (0x30041). */
#define CFE_SHARED_RESOURCE_ID 0x30041

/* Loads resource `id` as a full actor: pack, texture, hierarchy, slot table and look link from the
 * block (draw mode 6). A hierarchy that needs it also gets the shared resource. The matrices are
 * built and both channels start at 0. */
XenoActor *x2_cfeLoadActorObject(int id) {
    void *data;
    CfeResourceBlock *resource;
    XenoActor *actor;
    int pack;

    data = 0;
    do {
    } while (x2_xglCdServiceIfPending() != 0);
    if (x2_GameResLoadID(id, &data, 0, 0) == -1) {
        x2_assertFailed("GameResLoadID(Number, &Adrs, NULL, NULL) != -1", "../cfePlugIn.euc.c", 346);
    }
    resource = data;
    actor = x2_XenoActorAlloc();
    do {
    } while (x2_xglCdServiceIfPending() != 0);
    pack = resource->pack;
    actor->shadowType = 6;
    actor->rsrc[XAct_Rsrc_MDL] = pack;
    actor->kind = id;
    actor->rsrc[XAct_Rsrc_TEX] = resource->texture;
    actor->rsrc[XAct_Rsrc_XHR] = resource->hierarchy;
    actor->rsrc[XAct_Rsrc_XAP] = resource->slotTable;
    actor->rsrc[XAct_Rsrc_EntryTableC] = resource->lookLink;
    if (actor->rsrc[XAct_Rsrc_XHR] != 0 && ((CfeHierarchyHeader *)actor->rsrc[XAct_Rsrc_XHR])->needsShared != 0) {
        do {
        } while (x2_xglCdServiceIfPending() != 0);
        x2_GameResLoadID(CFE_SHARED_RESOURCE_ID, &data, 0, 0);
        actor->rsrc[XAct_Rsrc_SlotTableB] = data;
        x2_XenoActorSetBlendFramesB(actor, 0.0f);
        x2_XenoActorSetSelector(actor, 0);
    }
    x2_XenoActorAllocMatrices(actor);
    x2_XenoActorSetBlendFrames(actor, 0.0f);
    x2_XenoActorSetBlendFramesB(actor, 0.0f);
    x2_XenoActorSetModeInSlot(actor, 0, 0);
    return actor;
}

/* Script command `cfe.ldAt` (1 argument): loads actor argument 1 into the next entry of cfeActors, copies the play
 * range of its first motion state, sets draw mode 6 and allocates a cleared record block of two words per
 * pack geometry. */
int x2_cfeCmdLoadActor(SbThread *handle) {
    XenoActor *actor;
    CfePackHeader *pack;
    void *block;

    if (x2_VM_PLUGIN_CNT_GET(handle) != 1) {
        x2_assertFailed("VM_PLUGIN_CNT_GET() == 1", "../cfePlugIn.euc.c", 394);
    }
    x2_cfeActors[x2_cfeEntryCount].actor = x2_cfeLoadActorObject(x2_vmArgGet(handle, 1));
    if (x2_cfeActors[x2_cfeEntryCount].actor == 0) {
        x2_assertFailed("actor[numActor].pAct", "../cfePlugIn.euc.c", 398);
    }
    actor = x2_cfeActors[x2_cfeEntryCount].actor;
    /* XenoActor keeps the pack as an int. */
    pack = (CfePackHeader *)actor->rsrc[XAct_Rsrc_MDL];
    x2_cfeActors[x2_cfeEntryCount].playStart = actor->motion[0].range[0];
    x2_cfeActors[x2_cfeEntryCount].playEnd = actor->motion[0].range[1];
    x2_cfeActors[x2_cfeEntryCount].drawMode = 6;
    if (pack != 0 && pack->geometryCount != 0) {
        block = x2_GameResBufferAlloc(pack->geometryCount * 8);
        x2_cfeActors[x2_cfeEntryCount].records = block;
        memset(block, 0, pack->geometryCount * 8);
    } else {
        x2_cfeActors[x2_cfeEntryCount].records = 0;
    }
    x2_cfeEntryCount++;
    return 1;
}

int x2_cfeCmdLoadMotion(SbThread *handle) {
    char buffer[0x80];
    void *data;
    int slot;
    int index;
    int kind;
    struct XenoActor **slotActor;
    struct XenoActor *actor;

    data = 0;
    if (x2_VM_PLUGIN_CNT_GET(handle) != 3) {
        x2_assertFailed("VM_PLUGIN_CNT_GET() == 3", "../cfePlugIn.euc.c", 430);
    }
    slot = x2_vmArgGet(handle, 1);
    index = x2_vmArgGet(handle, 2);
    kind = x2_vmArgGet(handle, 3);
    strcpy(buffer, x2_vmKeyedEntryGet(handle, kind));
    x2_GameResLoadName(buffer, &data, 0, 0);
    do {
    } while (x2_xglCdServiceIfPending() != 0);
    if (data != 0) {
        slotActor = &x2_cfeActors[slot].actor;
        actor = *slotActor;
        actor->rsrc[XAct_Rsrc_XAP + index] = (int)data;
        if (index == 0) {
            x2_XenoActorSetModeInSlot(actor, 0, 0);
            x2_XenoActorSetSelector(*slotActor, 0);
        }
    }
    return 1;
}

/* The initial scale of a command (1, 1, 1). */
const AlignedVector4 x2_cfeUnitScale = {1.0f, 1.0f, 1.0f, 1.0f};

/* Script command `cfe.ldEf` (2 or 3 arguments): starts the effect of the next command of cfeEffects (page index
 * and offset; the 3-argument form also gives the bank flag) and sets the command's position and
 * rotation to the origin and its scale to cfeUnitScale. */
int x2_cfeCmdLoadEffect(SbThread *handle) {
    AlignedVector4 position;
    AlignedVector4 rotation;
    AlignedVector4 scale;
    CfeEffect *command;

    memset(&position, 0, sizeof(position));
    position.w = 1.0f;
    memset(&rotation, 0, sizeof(rotation));
    rotation.w = 1.0f;
    scale = x2_cfeUnitScale;
    command = &x2_cfeEffects[x2_cfeCommandCount];
    if (x2_VM_PLUGIN_CNT_GET(handle) == 2) {
        command->page_index = x2_vmArgGet(handle, 1);
        command->page_offset = x2_vmArgGet(handle, 2);
        x2_sefStartEffectKeyDefault(0, (command->page_index << CFE_PAGE_SHIFT) | command->page_offset | CFE_BANK_PLAIN);
    } else if (x2_VM_PLUGIN_CNT_GET(handle) == 3) {
        command->flag = x2_vmArgGet(handle, 1);
        command->page_index = x2_vmArgGet(handle, 2);
        command->page_offset = x2_vmArgGet(handle, 3);
        if (command->flag != 0) {
            x2_sefStartEffectKeyDefault(0,
                                     (command->page_index << CFE_PAGE_SHIFT) | command->page_offset | CFE_BANK_FLAGGED);
        } else {
            x2_sefStartEffectKeyDefault(0,
                                     (command->page_index << CFE_PAGE_SHIFT) | command->page_offset | CFE_BANK_PLAIN);
        }
    }
    QuadwordCopy(&command->position, &position);
    QuadwordCopy(&command->rotation, &rotation);
    QuadwordCopy(command->scale, &scale);
    x2_cfeCommandCount++;
    return 1;
}

/* Script command `cfe.ldMp` (1 argument): loads resource argument 1 as the object of the next group; when its
 * pack has a part pack, the group gets it, its matrices and one cleared record per geometry. */
int x2_cfeCmdLoadMap(SbThread *handle) {
    CfeMap *group;
    XenoActor *object;
    CfePackHeader *pack;
    CfePackHeader *parts;
    int offset;
    CfeEvalRecord *records;

    if (x2_VM_PLUGIN_CNT_GET(handle) != 1) {
        x2_assertFailed("VM_PLUGIN_CNT_GET() == 1", "../cfePlugIn.euc.c", 502);
    }
    object = x2_cfeLoadResourceObject(x2_vmArgGet(handle, 1));
    /* XenoActor keeps the pack as an int. */
    pack = (CfePackHeader *)object->rsrc[XAct_Rsrc_MDL];
    offset = pack->subPackOffset;
    group = &x2_cfeMaps[x2_cfeGroupCount];
    group->object = object;
    /* subPackOffset is a byte offset from the pack. */
    parts = (CfePackHeader *)((unsigned char *)pack + offset);
    if (offset != 0) {
        group->parts = parts;
        /* matrixOffset is a byte offset from the part pack. */
        group->matrices = (Matrix4 *)((unsigned char *)parts + parts->matrixOffset);
        records = x2_GameResBufferAlloc(parts->geometryCount * sizeof(CfeEvalRecord));
        group = &x2_cfeMaps[x2_cfeGroupCount];
        group->records = records;
        memset(records, 0, group->parts->geometryCount * sizeof(CfeEvalRecord));
    } else {
        group->parts = 0;
        group->matrices = 0;
        group->records = 0;
    }
    x2_cfeMapInitRecords(&x2_cfeMaps[x2_cfeGroupCount]);
    x2_cfeGroupCount++;
    return 1;
}


int x2_cfeCmdLoadMapCollision(SbThread *handle) {
    char buffer[0x40];
    void *data;
    int slot;
    char *text;

    data = 0;
    slot = x2_vmArgGet(handle, 1);
    text = x2_vmKeyedEntryGet(handle, x2_vmArgGet(handle, 2));
    sprintf(buffer, "motion/cfevent/%s", text);
    x2_GameResLoadName(buffer, &data, 0, 0);
    do {
    } while (x2_xglCdServiceIfPending() != 0);
    x2_cfeMaps[slot].collision = data;
    return 1;
}

const char x2_cfeMovieOpenFailedText[24] = "failed movie open\n";

/* Script command `cfe.ldMnt` (1 argument): opens the movie named by argument 1 in the next entry of
 * cfeMonitors: reads the file into a new block (walking the block table when the allocation
 * fails), opens it and allocates its two frame buffers. */
int x2_cfeCmdLoadMonitor(SbThread *handle) {
    CfeMonitor *entry = &x2_cfeMonitors[x2_cfeEvalEntryCount];
    unsigned int slot;

    strcpy(entry->name, x2_vmKeyedEntryGet(handle, x2_vmArgGet(handle, 1)));
    x2_xglMovieInfoInit(&entry->movie);
    do {
    } while (x2_xglCdServiceIfPending() != 0);
    entry->movie.sourceSize = x2_xglCdGetFileSize(entry->name);
    entry->movie.source = x2_GameResBufferAlloc(entry->movie.sourceSize);
    if (entry->movie.source == 0) {
        /* An empty walk to the first unused slot; the result is not used. */
        for (slot = 1; slot < GAME_RES_BLOCK_COUNT - 1 && x2_gameResBlockTable[slot + 1].owner != -1; slot++) {
        }
    }
    do {
    } while (x2_xglCdServiceIfPending() != 0);
    x2_xglCdReadFile(entry->name, entry->movie.source, 0, CD_NOTIFY_DUMMY);
    entry->movie.loop = 1;
    /* assert(!"failed movie open
") inside `if (xglMovieOpen(...) != 0)`: the string is the assert's own
     * condition, so the test of cfeMovieOpenFailedText is the assert. */
    if (x2_xglMovieOpen(&entry->movie, 0) != 0 && x2_cfeMovieOpenFailedText != 0) {
        x2_assertFailed("!\"failed movie open\\n\"", "../cfePlugIn.euc.c", 604);
    }
    entry->movie.imageAddress[0] = x2_GameResBufferAlloc(entry->movie.imageQwords * 16 + 0x20);
    entry->movie.imageAddress[1] = x2_GameResBufferAlloc(entry->movie.imageQwords * 16 + 0x20);
    x2_cfeEvalEntryCount++;
    return 1;
}

int x2_cfeCmdLoadDev(void) {
    return 1;
}

int x2_cfeCmdLoadSound(SbThread *handle) {
    int count;
    CfeSndRecord *record;
    char *text;

    text = x2_vmKeyedEntryGet(handle, x2_vmArgGet(handle, 1));
    strcpy(x2_cfeSndRecords[x2_cfeSndRecordCount].name, text);
    count = x2_cfeSndRecordCount;
    record = &x2_cfeSndRecords[count];
    count = count + 1;
    x2_cfeSndRecordCount = count;
    x2_seBgmNameSet(record->name);
    return 1;
}

extern int x2_cfePaused;
extern int x2_cfeStartDelay;

/* The position the parked record actors are moved to before they are released. */
const AlignedVector4 x2_cfeParkedPosition = {99999.0f, 99999.0f, 99999.0f, 1.0f};

/* The uwamonoRecords entries and the two flags this command sets on every used record. */
#define CFE_RECORD_COUNT MAP_RECORD_COUNT
#define CFE_RECORD_FLAG_400000 0x400000
#define CFE_RECORD_FLAG_800000 0x800000

/* Script command `cfe.init`: ends the map scene for a cut scene. Waits for the CD, resets the messages, the
 * font, the path slot and the sound levels, restarts the cut-scene state, releases the actors of the
 * player and part records (moved to cfeParkedPosition first) and marks every used record, then frees all
 * actors and resets the camera and the fade. */
int x2_cfeCmdInit(SbThread *handle) {
    AlignedVector4 parked;
    int i;

    do {
    } while (x2_xglCdServiceIfPending() != 0);
    x2_msgResetAll();
    x2_xglFontLoad(0, CD_NOTIFY_CURRENT);
    x2_resPlayerSlotUpdate(-3);
    x2_xglMovieInit();
    x2_cfePaused = 0;
    x2_cfeStartDelay = 0;
    x2_soundSlotSetPause(0, 0);
    x2_soundSlotSetPause(1, 0);
    x2_cfeInit();
    x2_cfeEntryCount = 0;
    x2_tiGlobalCollClearHandle();
    x2_pxyTickScaleDouble = 0;
    x2_studioSceneFlagSet();
    x2_gameWork.control |= CONTROL_CFE_NO_FADE | CONTROL_CFE_SCENE;
    for (i = 0; i < CFE_RECORD_COUNT; i++) {
        switch (x2_uwamonoRecords[i].kind) {
        case 0: break;
        case 4:
        case 5:
            parked = x2_cfeParkedPosition;
            QuadwordCopy(&x2_uwamonoRecords[i].body.actor->position, &parked);
            QuadwordCopy(&x2_uwamonoRecords[i].position, &parked);
            QuadwordCopy(&x2_uwamonoRecords[i].moveFrom, &parked);
            QuadwordCopy(&x2_uwamonoRecords[i].moveTo, &parked);
            x2_XenoActorRelease(x2_uwamonoRecords[i].body.actor);
            x2_uwamonoRecords[i].body.actor = 0;
            /* fall through */
        case 1:
        case 2:
        case 3:
        case 6:
        default:
            x2_uwamonoRecords[i].flags |= CFE_RECORD_FLAG_400000;
            x2_uwamonoRecords[i].flags |= CFE_RECORD_FLAG_800000;
            break;
        }
    }
    x2_XenoActorReleaseAll();
    x2_XenoActorPoolInitDefault();
    x2_xglStudioGetCamera2(0)->state = 1;
    x2_fadeClear();
    return 1;
}

/* Script command `cfe.stKyAt` (5 arguments): sets key `key` of track `sub` (CFE_ACTOR_TRACK_*) of actor `index` to
 * the 8.8 value. Lists 3 to 5 hold angles (cfeListSetAngleLinear / cfeListSetAngle), the others plain values
 * (cfeListSetValueLinear / cfeListSetValue); the linear forms are used when `linear` is set. */
int x2_cfeCmdSetActorKey(SbThread *handle) {
    int index;
    int sub;
    int key;
    int linear;
    int value;

    if (x2_VM_PLUGIN_CNT_GET(handle) != 5) {
        x2_assertFailed("VM_PLUGIN_CNT_GET() == 5", "../cfePlugIn.euc.c", 756);
    }
    index = x2_vmArgGet(handle, 1);
    sub = x2_vmArgGet(handle, 2);
    key = x2_vmArgGet(handle, 3);
    linear = x2_vmArgGet(handle, 4);
    value = x2_vmArgGet(handle, 5);
    if (sub >= 3 && sub < 6) {
        if (linear != 0) {
            x2_cfeListSetAngleLinear(&x2_cfeActors[index].track[sub], key, CFE_FIXED_TO_FLOAT(value));
        } else {
            x2_cfeListSetAngle(&x2_cfeActors[index].track[sub], key, CFE_FIXED_TO_FLOAT(value));
        }
    } else {
        if (linear != 0) {
            x2_cfeListSetValueLinear(&x2_cfeActors[index].track[sub], key, CFE_FIXED_TO_FLOAT(value));
        } else {
            x2_cfeListSetValue(&x2_cfeActors[index].track[sub], key, CFE_FIXED_TO_FLOAT(value));
        }
    }
    return 1;
}

/* Script command `cfe.stKyAtHd` (5 arguments): sets key `key` of head track `sub` of actor `index`
 * (CFE_ACTOR_HEAD_*) to the 8.8 value, with flag
 * linear (cfeListSetValueLinear) when `linear` is set. */
int x2_cfeCmdSetActorHeadKey(SbThread *handle) {
    int index;
    int sub;
    int key;
    int linear;
    int value;

    if (x2_VM_PLUGIN_CNT_GET(handle) != 5) {
        x2_assertFailed("VM_PLUGIN_CNT_GET() == 5", "../cfePlugIn.euc.c", 795);
    }
    index = x2_vmArgGet(handle, 1);
    sub = x2_vmArgGet(handle, 2);
    key = x2_vmArgGet(handle, 3);
    linear = x2_vmArgGet(handle, 4);
    value = x2_vmArgGet(handle, 5);
    if (linear != 0) {
        x2_cfeListSetValueLinear(&x2_cfeActors[index].headTrack[sub], key, CFE_FIXED_TO_FLOAT(value));
    } else {
        x2_cfeListSetValue(&x2_cfeActors[index].headTrack[sub], key, CFE_FIXED_TO_FLOAT(value));
    }
    return 1;
}

/* Script command `cfe.stKyAtPrts` (6 arguments): sets key `key` of track `column` of flag record `row` of entry `entry`
 * to the 8.8 value (linear through cfeListSetValueLinear when `linear` is set), then walks that track to its
 * end. */
int x2_cfeCmdSetActorPartKey(SbThread *handle) {
    int entry;
    int row;
    int column;
    int key;
    int linear;
    int value;
    CfeTrackNode *node;

    if (x2_VM_PLUGIN_CNT_GET(handle) != 6) {
        x2_assertFailed("VM_PLUGIN_CNT_GET() == 6", "../cfePlugIn.euc.c", 821);
    }
    entry = x2_vmArgGet(handle, 1);
    row = x2_vmArgGet(handle, 2);
    column = x2_vmArgGet(handle, 3);
    key = x2_vmArgGet(handle, 4);
    linear = x2_vmArgGet(handle, 5);
    value = x2_vmArgGet(handle, 6);
    if (linear != 0) {
        x2_cfeListSetValueLinear(&x2_cfeActors[entry].records[row].track[column], key, CFE_FIXED_TO_FLOAT(value));
    } else {
        x2_cfeListSetValue(&x2_cfeActors[entry].records[row].track[column], key, CFE_FIXED_TO_FLOAT(value));
    }
    for (node = x2_cfeActors[entry].records[row].track[column]; node != 0; node = node->next) {
    }
    return 1;
}

/* Script command `cfe.stKyCm` (4 arguments): fetches the studio camera and sets key `key` of camera track `index`
 * (CFE_CAMERA_TRACK_*) to the 8.8 value in `mode`; lists 3 to 5 go through cfeListSetAngleKeyMode, the others
 * through cfeListSetKeyMode. */
int x2_cfeCmdSetCameraKey(SbThread *handle) {
    int index;
    int mode;
    int key;
    int value;

    if (x2_VM_PLUGIN_CNT_GET(handle) != 4) {
        x2_assertFailed("VM_PLUGIN_CNT_GET() == 4", "../cfePlugIn.euc.c", 856);
    }
    index = x2_vmArgGet(handle, 1);
    key = x2_vmArgGet(handle, 2);
    mode = x2_vmArgGet(handle, 3);
    value = x2_vmArgGet(handle, 4);
    x2_xglStudioGetCamera(&x2_cfeCamera.eval.camera, 0);
    if (index >= 3 && index < 6) {
        x2_cfeListSetAngleKeyMode(&x2_cfeCamera.eval.track[index], mode, key, CFE_FIXED_TO_FLOAT(value));
    } else {
        x2_cfeListSetKeyMode(&x2_cfeCamera.eval.track[index], mode, key, CFE_FIXED_TO_FLOAT(value));
    }
    return 1;
}

/* Script command `cfe.stKyEf` (5 arguments): sets key `key` of track `sub` (CFE_COMMAND_TRACK_*) of command `index`
 * to the 8.8 value. Lists 3 to 5 hold angles (cfeListSetAngleLinear / cfeListSetAngle), the others plain values
 * (cfeListSetValueLinear / cfeListSetValue); the linear forms are used when `linear` is set. */
int x2_cfeCmdSetEffectKey(SbThread *handle) {
    int index;
    int sub;
    int key;
    int linear;
    int value;

    if (x2_VM_PLUGIN_CNT_GET(handle) != 5) {
        x2_assertFailed("VM_PLUGIN_CNT_GET() == 5", "../cfePlugIn.euc.c", 896);
    }
    index = x2_vmArgGet(handle, 1);
    sub = x2_vmArgGet(handle, 2);
    key = x2_vmArgGet(handle, 3);
    linear = x2_vmArgGet(handle, 4);
    value = x2_vmArgGet(handle, 5);
    if (sub >= 3 && sub < 6) {
        if (linear != 0) {
            x2_cfeListSetAngleLinear(&x2_cfeEffects[index].track[sub], key, CFE_FIXED_TO_FLOAT(value));
        } else {
            x2_cfeListSetAngle(&x2_cfeEffects[index].track[sub], key, CFE_FIXED_TO_FLOAT(value));
        }
    } else {
        if (linear != 0) {
            x2_cfeListSetValueLinear(&x2_cfeEffects[index].track[sub], key, CFE_FIXED_TO_FLOAT(value));
        } else {
            x2_cfeListSetValue(&x2_cfeEffects[index].track[sub], key, CFE_FIXED_TO_FLOAT(value));
        }
    }
    return 1;
}

/* Script command `cfe.stKyLgt` (5 arguments): sets key `key` of track `sub` (CFE_LIGHT_TRACK_*) of light `index` to
 * the 8.8 value. Lists 3 to 5 hold angles (cfeListSetAngleLinear / cfeListSetAngle), the others plain values
 * (cfeListSetValueLinear / cfeListSetValue); the linear forms are used when `linear` is set. */
int x2_cfeCmdSetLightKey(SbThread *handle) {
    int index;
    int sub;
    int key;
    int linear;
    int value;

    if (x2_VM_PLUGIN_CNT_GET(handle) != 5) {
        x2_assertFailed("VM_PLUGIN_CNT_GET() == 5", "../cfePlugIn.euc.c", 933);
    }
    index = x2_vmArgGet(handle, 1);
    sub = x2_vmArgGet(handle, 2);
    key = x2_vmArgGet(handle, 3);
    linear = x2_vmArgGet(handle, 4);
    value = x2_vmArgGet(handle, 5);
    if (sub >= 3 && sub < 6) {
        if (linear != 0) {
            x2_cfeListSetAngleLinear(&x2_cfeLights[index].track[sub], key, CFE_FIXED_TO_FLOAT(value));
        } else {
            x2_cfeListSetAngle(&x2_cfeLights[index].track[sub], key, CFE_FIXED_TO_FLOAT(value));
        }
    } else {
        if (linear != 0) {
            x2_cfeListSetValueLinear(&x2_cfeLights[index].track[sub], key, CFE_FIXED_TO_FLOAT(value));
        } else {
            x2_cfeListSetValue(&x2_cfeLights[index].track[sub], key, CFE_FIXED_TO_FLOAT(value));
        }
    }
    return 1;
}

/* Script command `cfe.stKyMp` (6 or 5 arguments): sets key `key` of a list of group `group` to the 8.8 value. With
 * 6 arguments the list is source `sub` of the record of part `part` (sources 3 to 5 hold angles),
 * with 5 the group's own list `sub`; the linear forms are used when `linear` is set. */
int x2_cfeCmdSetMapKey(SbThread *handle) {
    int group;
    int part;
    int sub;
    int key;
    int linear;
    int value;

    if (x2_VM_PLUGIN_CNT_GET(handle) == 6) {
        group = x2_vmArgGet(handle, 1);
        part = x2_vmArgGet(handle, 2);
        sub = x2_vmArgGet(handle, 3);
        key = x2_vmArgGet(handle, 4);
        linear = x2_vmArgGet(handle, 5);
        value = x2_vmArgGet(handle, 6);
        if (sub >= 3 && sub < 6) {
            if (linear != 0) {
                x2_cfeListSetAngleLinear(&x2_cfeMaps[group].records[part].source[sub], key, CFE_FIXED_TO_FLOAT(value));
            } else {
                x2_cfeListSetAngle(&x2_cfeMaps[group].records[part].source[sub], key, CFE_FIXED_TO_FLOAT(value));
            }
        } else {
            if (linear != 0) {
                x2_cfeListSetValueLinear(&x2_cfeMaps[group].records[part].source[sub], key, CFE_FIXED_TO_FLOAT(value));
            } else {
                x2_cfeListSetValue(&x2_cfeMaps[group].records[part].source[sub], key, CFE_FIXED_TO_FLOAT(value));
            }
        }
    } else {
        group = x2_vmArgGet(handle, 1);
        sub = x2_vmArgGet(handle, 2);
        key = x2_vmArgGet(handle, 3);
        linear = x2_vmArgGet(handle, 4);
        value = x2_vmArgGet(handle, 5);
        if (linear != 0) {
            x2_cfeListSetValueLinear(&x2_cfeMaps[group].tracks[sub], key, CFE_FIXED_TO_FLOAT(value));
        } else {
            x2_cfeListSetValue(&x2_cfeMaps[group].tracks[sub], key, CFE_FIXED_TO_FLOAT(value));
        }
    }
    return 1;
}

/* Script command `cfe.stKyFog` (4 arguments): sets key `key` of fog track `index` (cfeFog.source) to the 8.8
 * value, linear (cfeListSetValueLinear) when `linear` is set. */
int x2_cfeCmdSetFogKey(SbThread *handle) {
    int index;
    int key;
    int linear;
    int value;

    if (x2_VM_PLUGIN_CNT_GET(handle) != 4) {
        x2_assertFailed("VM_PLUGIN_CNT_GET() == 4", "../cfePlugIn.euc.c", 1021);
    }
    index = x2_vmArgGet(handle, 1);
    key = x2_vmArgGet(handle, 2);
    linear = x2_vmArgGet(handle, 3);
    value = x2_vmArgGet(handle, 4);
    if (linear != 0) {
        x2_cfeListSetValueLinear(&x2_cfeFog.source[index], key, CFE_FIXED_TO_FLOAT(value));
    } else {
        x2_cfeListSetValue(&x2_cfeFog.source[index], key, CFE_FIXED_TO_FLOAT(value));
    }
    return 1;
}

/* Script command `cfe.stKyMnt` (5 arguments): sets key `key` of track `sub` of monitor `index` (cfeMonitors)
 * (140 per row) to the 8.8 value, linear (cfeListSetValueLinear) when
 * `linear` is set. */
int x2_cfeCmdSetMonitorKey(SbThread *handle) {
    int index;
    int sub;
    int key;
    int linear;
    int value;

    if (x2_VM_PLUGIN_CNT_GET(handle) != 5) {
        x2_assertFailed("VM_PLUGIN_CNT_GET() == 5", "../cfePlugIn.euc.c", 1047);
    }
    index = x2_vmArgGet(handle, 1);
    sub = x2_vmArgGet(handle, 2);
    key = x2_vmArgGet(handle, 3);
    linear = x2_vmArgGet(handle, 4);
    value = x2_vmArgGet(handle, 5);
    if (linear != 0) {
        x2_cfeListSetValueLinear(&x2_cfeMonitors[index].source[sub], key, CFE_FIXED_TO_FLOAT(value));
    } else {
        x2_cfeListSetValue(&x2_cfeMonitors[index].source[sub], key, CFE_FIXED_TO_FLOAT(value));
    }
    return 1;
}

/* Script command `cfe.stKyScrEff` (5 arguments): sets key `key` of track `sub` (CFE_SLOT_SOURCE_*) of screen effect
 * `index` (6 per row) to the 8.8 value, linear (cfeListSetValueLinear) when `linear` is set. */
int x2_cfeCmdSetScreenEffectKey(SbThread *handle) {
    int index;
    int sub;
    int key;
    int linear;
    int value;

    if (x2_VM_PLUGIN_CNT_GET(handle) != 5) {
        x2_assertFailed("VM_PLUGIN_CNT_GET() == 5", "../cfePlugIn.euc.c", 1073);
    }
    index = x2_vmArgGet(handle, 1);
    sub = x2_vmArgGet(handle, 2);
    key = x2_vmArgGet(handle, 3);
    linear = x2_vmArgGet(handle, 4);
    value = x2_vmArgGet(handle, 5);
    if (linear != 0) {
        x2_cfeListSetValueLinear(&x2_cfeScreenEffects[index].source[sub], key, CFE_FIXED_TO_FLOAT(value));
    } else {
        x2_cfeListSetValue(&x2_cfeScreenEffects[index].source[sub], key, CFE_FIXED_TO_FLOAT(value));
    }
    return 1;
}

/* Script command `cfe.stKySnd` (5 arguments): sets key `key` of track `sub` (CFE_SND_TRACK_*) of sound `index`
 * (20 per row) to the 8.8 value, linear (cfeListSetValueLinear) when
 * `linear` is set. */
int x2_cfeCmdSetSoundKey(SbThread *handle) {
    int index;
    int sub;
    int key;
    int linear;
    int value;

    if (x2_VM_PLUGIN_CNT_GET(handle) != 5) {
        x2_assertFailed("VM_PLUGIN_CNT_GET() == 5", "../cfePlugIn.euc.c", 1099);
    }
    index = x2_vmArgGet(handle, 1);
    sub = x2_vmArgGet(handle, 2);
    key = x2_vmArgGet(handle, 3);
    linear = x2_vmArgGet(handle, 4);
    value = x2_vmArgGet(handle, 5);
    if (linear != 0) {
        x2_cfeListSetValueLinear(&x2_cfeSndRecords[index].track[sub], key, CFE_FIXED_TO_FLOAT(value));
    } else {
        x2_cfeListSetValue(&x2_cfeSndRecords[index].track[sub], key, CFE_FIXED_TO_FLOAT(value));
    }
    return 1;
}

/* One 0x44C-byte message record of cfeMessages (cfeCmdAllocMessages allocates them). */
typedef struct CfeMessageRecord {
    int firstFrame;   /* +0x000: script argument 2, the first frame the text is shown */
    int endFrame;     /* +0x004: script argument 3, the frame it is gone again */
    int soundSlot;    /* +0x008: script argument 5 (5-argument form only), the sound slot */
    char text[0x400]; /* +0x00C */
    char name[0x40];  /* +0x40C: script argument 4 (5-argument form), else empty */
} CfeMessageRecord;

extern CfeMessageRecord *x2_cfeMessages;

/* Script command `cfe.allocMes` (1 argument): allocates and clears argument 1 message records for cfeMessages. */
int x2_cfeCmdAllocMessages(SbThread *handle) {
    int count;
    int size;

    if (x2_VM_PLUGIN_CNT_GET(handle) != 1) {
        x2_assertFailed("VM_PLUGIN_CNT_GET() == 1", "../cfePlugIn.euc.c", 1124);
    }
    count = x2_vmArgGet(handle, 1);
    size = count * sizeof(CfeMessageRecord);
    if (count <= 0) {
        return 1;
    }
    x2_cfeMessages = x2_GameResBufferAlloc(size);
    if (x2_cfeMessages == 0) {
        x2_assertFailed("message", "../cfePlugIn.euc.c", 1131);
    }
    memset(x2_cfeMessages, 0, size);
    return 1;
}

extern int x2_cfeMessageCount;
extern const char x2_cfeEmptyName[];

/* Script command `cfe.setMes` (3 or 5 arguments): fills the next message record with the unescaped, laid-out text
 * of argument 1 and arguments 2 and 3; the 5-argument form also sets the name (argument 4) and the
 * sound slot (argument 5). */
int x2_cfeCmdSetMessage(SbThread *handle) {
    CfeMessageRecord *record = &x2_cfeMessages[x2_cfeMessageCount];

    if (x2_VM_PLUGIN_CNT_GET(handle) == 3) {
        memset(record->text, 0, sizeof(record->text));
        x2_cfeMesUnescape(record->text, x2_vmKeyedEntryGet(handle, x2_vmArgGet(handle, 1)));
        x2_cfeMesLayoutText(record->text);
        record->firstFrame = x2_vmArgGet(handle, 2);
        record->endFrame = x2_vmArgGet(handle, 3);
        /* The empty name: the original copies the one byte of the empty string cfeEmptyName (an inlined
         * strcpy). */
        record->name[0] = x2_cfeEmptyName[0];
        x2_cfeMessageCount++;
    } else if (x2_VM_PLUGIN_CNT_GET(handle) == 5) {
        memset(record->text, 0, sizeof(record->text));
        x2_cfeMesUnescape(record->text, x2_vmKeyedEntryGet(handle, x2_vmArgGet(handle, 1)));
        x2_cfeMesLayoutText(record->text);
        record->firstFrame = x2_vmArgGet(handle, 2);
        record->endFrame = x2_vmArgGet(handle, 3);
        x2_cfeMesUnescape(record->name, x2_vmKeyedEntryGet(handle, x2_vmArgGet(handle, 4)));
        record->soundSlot = x2_vmArgGet(handle, 5);
        x2_cfeMessageCount++;
    }
    return 1;
}

int x2_cfeCmdSetMessageScr(void) {
    return 1;
}

int x2_cfeCmdSetStartFrame(SbThread *handle) {
    int value;
    if (x2_VM_PLUGIN_CNT_GET(handle) != 1) {
        x2_assertFailed("VM_PLUGIN_CNT_GET() == 1", "../cfePlugIn.euc.c", 1201);
    }
    value = x2_vmArgGet(handle, 1);
    x2_cfeRangeSetMin(value);
    return 1;
}

int x2_cfeCmdSetEndFrame(SbThread *handle) {
    int value;
    if (x2_VM_PLUGIN_CNT_GET(handle) != 1) {
        x2_assertFailed("VM_PLUGIN_CNT_GET() == 1", "../cfePlugIn.euc.c", 1217);
    }
    value = x2_vmArgGet(handle, 1);
    x2_cfeRangeSetMax(value);
    return 1;
}

void x2_cfeSoundSlotStartWait(const char *file, int id) {
    x2_soundSlotSetPause(id, 1);
    x2_soundSlotSetVolume(id, -1, 0);
    x2_adxSetSlotFile(id, file);
    while (x2_soundSlotStatus(id) != 3) {
        x2_xglSleep();
    }
}

/* The running fade (nonzero while a fade is under way). */
extern int fadeUpdateHook;

extern const char x2_cfeMesFontSettings[];

/* Frames after the start of the cut scene before start can pause it, and the sound of pausing. */
#define CFE_PAUSE_DELAY 31
#define CFE_PAUSE_SOUND 0x2000011
/* Triangle while paused jumps this many frames ahead (past the end of any cut scene). */
#define CFE_SKIP_FRAMES 30000
/* The subtitle line: one line low on the screen, two or more lines higher up. */
#define CFE_SUBTITLE_Y 370
#define CFE_SUBTITLE_Y2 348
#define CFE_SUBTITLE_COLOR 0xFFFFFF
/* The slot value scale for effectRequestToCommand; kinds 0x22 and 0x23 take 0.03 of it as kinds 0x1A and 0x1B. */
#define CFE_SLOT_SCALE 16777215.0f
#define CFE_SLOT_SHORT 0.03f

/* Script command `cfe.stFrm` (1 argument): one frame of the cut scene at the time in argument 1. Start pauses and
 * resumes (triangle while paused skips 30000 frames ahead), the cut scene is evaluated (camera, directions, nodes,
 * groups, commands, entries, slots, sound) and drawn with its subtitles, and the time to continue with is returned:
 * one frame later unless paused. */
int x2_cfeCmdStepFrame(SbThread *handle) {
    CfeActor *entry;
    int time;
    int i;
    int y;

    if (x2_VM_PLUGIN_CNT_GET(handle) != 1) {
        x2_assertFailed("VM_PLUGIN_CNT_GET() == 1", "../cfePlugIn.euc.c", 1250);
    }
    while (x2_xglCdServiceIfPending() != 0) {
    }
    time = x2_vmArgGet(handle, 1);
    x2_cfeRangeSetValue(time);
    if (x2_cfeStartDelay != 0) {
        x2_cfeStartDelay--;
    }
    if (x2_cfeRangeGetValue() - x2_cfeRangeGetMin() >= CFE_PAUSE_DELAY && fadeUpdateHook == 0 &&
        (x2_PadData[0].pressed & PAD_START)) {
        x2_cfeStartDelay = 2;
        x2_cfePaused = x2_cfePaused == 0;
        x2_seVoiceStartDefault(CFE_PAUSE_SOUND);
        if (x2_cfePaused != 0) {
            x2_xglClockSampleDayTime();
        }
    }
    if (x2_cfeMessageCount > 0 && time == x2_cfeRangeGetMin() && strcmp(x2_cfeMessages->name, x2_cfeEmptyName) != 0) {
        x2_cfeSoundSlotStartWait(x2_cfeMessages->name, x2_cfeMessages->soundSlot);
    }
    if (x2_cfePaused == 0) {
        x2_cfeCameraEvaluate(time, 0);
    }
    x2_cfeLightTableEvaluate(time);
    x2_cfeGlobalEvaluate(time);
    x2_cfeActorTableEvaluate(time);
    x2_cfeGroupTableEvaluate(time);
    x2_cfeCommandTableEvaluate(time);
    x2_cfeGlobalEvaluate(time);
    x2_cfeEntryTableEvaluate(time);
    x2_cfeSlotTableEvaluate(time);
    x2_cfeSndTableEvaluate(time);
    x2_pxySetDefaultLight(&x2_cfeLightSet);
    if (x2_cfeFog.fogEnabled != 0) {
        x2_nmlModelSetGlobalFogDist(x2_cfeFog.evaluated[1].x, x2_cfeFog.evaluated[1].y, x2_cfeFog.evaluated[1].z,
                                 x2_cfeFog.evaluated[1].w);
        x2_nmlModelSetGlobalFogCol(&x2_cfeFog.evaluated[0]);
    }
    for (i = 0; i < x2_cfeEntryCount; i++) {
        entry = &x2_cfeActors[i];
        if (entry->flags & CFE_ACTOR_LOOK_ENABLED) {
            x2_XenoActorSetFocusTarget(entry->actor, &entry->lookTarget);
        }
        x2_cfeDampDirOffset(entry->actor, entry->dampOffset);
    }
    if (time == x2_cfeRangeGetMin()) {
        x2_fadeReset();
        x2_fadeStartIn(30);
    }
    for (i = 0; i < x2_cfeMessageCount; i++) {
        if (x2_cfeMessages[i].firstFrame <= time && time < x2_cfeMessages[i].endFrame && x2_cfeMessages[i].firstFrame == time &&
            strcmp(x2_cfeMessages[i].name, x2_cfeEmptyName) != 0 && x2_cfePaused == 0) {
            x2_soundSlotSetPause(x2_cfeMessages[i].soundSlot, 0);
        }
    }
    for (i = 0; i < x2_cfeMessageCount; i++) {
        if (x2_cfeMessages[i].firstFrame <= time && time < x2_cfeMessages[i].endFrame &&
            (x2_SaveData.caption_all != 0 || x2_cfeMessages[i].text[0] == ' ')) {
            y = CFE_SUBTITLE_Y;
            if (x2_cfeStrCountChar(x2_cfeMessages[i].text, '\n') >= 2) {
                y = CFE_SUBTITLE_Y2;
            }
            x2_xglFontPrint(0, y, CFE_SUBTITLE_COLOR, x2_cfeMesFontSettings);
            x2_xglFontPrintDirect(x2_cfeMessages[i].text);
        }
    }
    if (x2_cfePaused != 0) {
        x2_xglClockAccumulate();
        x2_recordUpdatesHold();
        x2_XenoActorSetHoldFlag();
        x2_soundSlotSetPause(0, 1);
        x2_soundSlotSetPause(1, 1);
        x2_seSetMuted(1, 1);
        x2_pauseDrawScreen();
        if ((x2_PadData[0].pressed & PAD_TRIANGLE) && x2_cfeStartDelay == 0) {
            x2_PadData[0].pressed &= ~PAD_TRIANGLE;
            time += CFE_SKIP_FRAMES;
            x2_soundSlotStop(0);
            x2_soundSlotStop(1);
            x2_soundSlotSetPause(0, 0);
            x2_soundSlotSetPause(1, 0);
            x2_seSetMuted(1, 0);
            x2_seVolumeSet(0, 0);
            x2_seVoiceStartDefault(CFE_PAUSE_SOUND);
            x2_sefKillEffect(-1);
            return time;
        }
    } else {
        if (x2_PadData[0].pressed & PAD_START) {
            x2_soundSlotSetPause(0, 0);
            x2_soundSlotSetPause(1, 0);
            x2_seSetMuted(1, 0);
            x2_XenoActorClearHoldFlag();
        }
        time++;
    }
    if (x2_PadData[0].pressed & PAD_START) {
        if ((x2_PadData[0].held & PAD_SOFT_RESET_HELD) == PAD_SOFT_RESET_HELD) {
            x2_gameWork.control |= CONTROL_SOFT_RESET;
        }
    }
    for (i = 0; i < 3; i++) {
        if ((unsigned int)(x2_cfeScreenEffects[i].effectKind - 1) < 2 && x2_cfeScreenEffects[i].sample_int > 0) {
            x2_fadeClear();
        }
        if (x2_cfeScreenEffects[i].effectKind == 0x22) {
            x2_effectRequestToCommand(i, 0x1A, x2_cfeScreenEffects[i].sample_float * CFE_SLOT_SCALE * CFE_SLOT_SHORT,
                                   x2_cfeScreenEffects[i].sample_int);
        } else if (x2_cfeScreenEffects[i].effectKind == 0x23) {
            x2_effectRequestToCommand(i, 0x1B, x2_cfeScreenEffects[i].sample_float * CFE_SLOT_SCALE * CFE_SLOT_SHORT,
                                   x2_cfeScreenEffects[i].sample_int);
        } else {
            x2_effectRequestToCommand(i, x2_cfeScreenEffects[i].effectKind, x2_cfeScreenEffects[i].sample_float * CFE_SLOT_SCALE,
                                   x2_cfeScreenEffects[i].sample_int);
        }
    }
    x2_cfeEntryTableUpdate(x2_cfePaused);
    x2_XenoActorDoit();
    x2_XenoActorDisp();
    if (x2_cfePaused == 0) {
        x2_sefExecEffect();
    }
    return time;
}

/* Script command `cfe.stFdIn`: starts no fade; it only kills every running sound effect (sefKillEffect(-1)). */
int x2_cfeCmdKillEffects(SbThread *handle) {
    if (x2_VM_PLUGIN_CNT_GET(handle) != 1) {
        x2_assertFailed("VM_PLUGIN_CNT_GET() == 1", "../cfePlugIn.euc.c", 1456);
    }
    x2_sefKillEffect(-1);
    return 1;
}

int x2_cfeCmdFadeOut(SbThread *handle) {
    int value;
    if (x2_VM_PLUGIN_CNT_GET(handle) != 1) {
        x2_assertFailed("VM_PLUGIN_CNT_GET() == 1", "../cfePlugIn.euc.c", 1475);
    }
    value = x2_vmArgGet(handle, 1);
    x2_fadeStartOut(value);
    return 1;
}

int sceGsSyncPath(int mode, int timeout);

/* The record flag the cut-scene end clears on the current record. */
#define CFE_RECORD_FLAG_2 0x2

/* Script command `cfe.destroy`: ends a cut scene. Stops both sound slots and the owned effects, copies the shown
 * frame to the drawn one, clears the scene control bits and the current record's flag 0x2, frees the
 * message records, the group and entry buffers, the collision, wind, actors and resource slots, and
 * gives the player and part records new actors. */
int x2_cfeCmdDestroy(SbThread *handle) {
    int i;
    int current;

    x2_soundSlotStop(0);
    x2_soundSlotStop(1);
    x2_sefKillEffect(-1);
    x2_xglRenderClearDepth();
    sceGsSyncPath(0, 0);
    x2_xglRenderCopyDisp2Draw();
    x2_xglSleep();
    x2_xglSleep();
    x2_xglRenderCopyDisp2Draw();
    current = x2_uwamonoCurrentIndex;
    x2_gameWork.control &= ~CONTROL_CFE_SCENE;
    x2_uwamonoRecords[current].flags &= ~CFE_RECORD_FLAG_2;
    x2_gameWork.control &= ~CONTROL_CFE_NO_FADE;
    if (x2_cfeMessages != 0) {
        x2_GameResBlockFreeByBuffer(x2_cfeMessages);
        x2_cfeMessages = 0;
    }
    for (i = 0; i < x2_cfeGroupCount; i++) {
        if (x2_cfeMaps[i].records != 0) {
            x2_GameResBlockFreeByBuffer(x2_cfeMaps[i].records);
        }
        x2_GameResBlockFreeByOwner(x2_cfeMaps[i].object->kind);
    }
    x2_cfeGroupCount = 0;
    for (i = 0; i < x2_cfeEvalEntryCount; i++) {
        if (x2_cfeMonitors[i].movie.source != 0) {
            x2_GameResBlockFreeByBuffer(x2_cfeMonitors[i].movie.source);
        }
        if (x2_cfeMonitors[i].movie.imageAddress[0] != 0) {
            x2_GameResBlockFreeByBuffer(x2_cfeMonitors[i].movie.imageAddress[0]);
        }
        if (x2_cfeMonitors[i].movie.imageAddress[1] != 0) {
            x2_GameResBlockFreeByBuffer(x2_cfeMonitors[i].movie.imageAddress[1]);
        }
    }
    x2_cfeEvalEntryCount = 0;
    x2_tiGlobalCollClearHandle();
    x2_tiWindDisableAll();
    x2_XenoActorReleaseAll();
    x2_GameResourceReset();
    x2_resPlayerSlotsReset();
    for (i = 0; i < CFE_RECORD_COUNT; i++) {
        switch (x2_uwamonoRecords[i].kind) {
        case 4:
        case 5: x2_uwamonoRecords[i].body.actor = x2_XenoActorAlloc(); break;
        }
    }
    x2_xglFontLoad(1, CD_NOTIFY_CURRENT);
    x2_pxyResetLightToDefault();
    return 1;
}

const char x2_cfeNativeNameDestroy[8] = "destroy";
const char x2_cfeNativeNameStEndFrm[16] = "stEndFrm";
const char x2_cfeNativeNameStStrtFrm[16] = "stStrtFrm";
const char x2_cfeNativeNameSetMesScr[16] = "setMesScr";
const char x2_cfeNativeNameSetMes[8] = "setMes";
const char x2_cfeNativeNameAllocMes[16] = "allocMes";
const char x2_cfeNativeNameStKySnd[8] = "stKySnd";
const char x2_cfeNativeNameStKyScrEff[16] = "stKyScrEff";
const char x2_cfeNativeNameStKyMnt[8] = "stKyMnt";
const char x2_cfeNativeNameStKyFog[8] = "stKyFog";
const char x2_cfeNativeNameStKyMp[8] = "stKyMp";
const char x2_cfeNativeNameStKyLgt[8] = "stKyLgt";
const char x2_cfeNativeNameStKyEf[8] = "stKyEf";
const char x2_cfeNativeNameStKyCm[8] = "stKyCm";
const char x2_cfeNativeNameStKyAtPrts[16] = "stKyAtPrts";
const char x2_cfeNativeNameStKyAtHd[16] = "stKyAtHd";
const char x2_cfeNativeNameStKyAt[8] = "stKyAt";
const char x2_cfeNativeNameStFrm[8] = "stFrm";
const char x2_cfeNativeNameStFdOut[8] = "stFdOut";
const char x2_cfeNativeNameStFdIn[8] = "stFdIn";
const char x2_cfeNativeNameLdSnd[8] = "ldSnd";
const char x2_cfeNativeNameLdDev[8] = "ldDev";
const char x2_cfeNativeNameLdMnt[8] = "ldMnt";
const char x2_cfeNativeNameLdMpDev[8] = "ldMpDev";
const char x2_cfeNativeNameLdMp[8] = "ldMp";
const char x2_cfeNativeNameLdEf[8] = "ldEf";
const char x2_cfeNativeNameLdMt[8] = "ldMt";
const char x2_cfeNativeNameLdAt[8] = "ldAt";
const char x2_cfeNativeNameInit[8] = "init";

int x2_cfePaused = 0;
int x2_cfeStartDelay = 0;
int x2_cfeMessageCount = 0;
CfeMessageRecord *x2_cfeMessages = 0;
const char x2_cfePlugInName[16] = "cfe";

SbNativeMethod x2_cfePlugInTable[30] = {
    {x2_cfeNativeNameInit, x2_cfeCmdInit},
    {x2_cfeNativeNameLdAt, x2_cfeCmdLoadActor},
    {x2_cfeNativeNameLdMt, x2_cfeCmdLoadMotion},
    {x2_cfeNativeNameLdEf, x2_cfeCmdLoadEffect},
    {x2_cfeNativeNameLdMp, x2_cfeCmdLoadMap},
    {x2_cfeNativeNameLdMpDev, x2_cfeCmdLoadMapCollision},
    {x2_cfeNativeNameLdMnt, x2_cfeCmdLoadMonitor},
    {x2_cfeNativeNameLdDev, x2_cfeCmdLoadDev},
    {x2_cfeNativeNameLdSnd, x2_cfeCmdLoadSound},
    {x2_cfeNativeNameStFdIn, x2_cfeCmdKillEffects},
    {x2_cfeNativeNameStFdOut, x2_cfeCmdFadeOut},
    {x2_cfeNativeNameStFrm, x2_cfeCmdStepFrame},
    {x2_cfeNativeNameStKyAt, x2_cfeCmdSetActorKey},
    {x2_cfeNativeNameStKyAtHd, x2_cfeCmdSetActorHeadKey},
    {x2_cfeNativeNameStKyAtPrts, x2_cfeCmdSetActorPartKey},
    {x2_cfeNativeNameStKyCm, x2_cfeCmdSetCameraKey},
    {x2_cfeNativeNameStKyEf, x2_cfeCmdSetEffectKey},
    {x2_cfeNativeNameStKyLgt, x2_cfeCmdSetLightKey},
    {x2_cfeNativeNameStKyMp, x2_cfeCmdSetMapKey},
    {x2_cfeNativeNameStKyFog, x2_cfeCmdSetFogKey},
    {x2_cfeNativeNameStKyMnt, x2_cfeCmdSetMonitorKey},
    {x2_cfeNativeNameStKyScrEff, x2_cfeCmdSetScreenEffectKey},
    {x2_cfeNativeNameStKySnd, x2_cfeCmdSetSoundKey},
    {x2_cfeNativeNameAllocMes, x2_cfeCmdAllocMessages},
    {x2_cfeNativeNameSetMes, x2_cfeCmdSetMessage},
    {x2_cfeNativeNameSetMesScr, x2_cfeCmdSetMessageScr},
    {x2_cfeNativeNameStStrtFrm, x2_cfeCmdSetStartFrame},
    {x2_cfeNativeNameStEndFrm, x2_cfeCmdSetEndFrame},
    {x2_cfeNativeNameDestroy, x2_cfeCmdDestroy},
    {0, 0},
};

void x2_cfeRegisterPlugIn(void) {
    x2_sbNativeOwnerAdd(x2_cfePlugInName, x2_cfePlugInTable);
}

const char x2_cfeEmptyName[8] = {0};
