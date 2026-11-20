#include "common.h"
#include "shared.h"
#include "main/cfePlugIn.h"
#include "main/sef.h"
#include "main/xgl_camera.h"
#include "main/se_bank_load.h"
#include "main/cfe_entry.h"
#include "main/xgl_cur_mul.h"
#include "gs.h"
#include "main/pxy_packet_state.h"
#include "main/cfeEvaluate.h"
#include "main/cfe_track.h"
#include "main/xgl_studio.h"
#include "main/nml_model_set.h"
#include "main/gr_screen.h"
#include "main/xgl_cur_matrix.h"
#include "main/xgl_2.h"
#include "main/xgl_light.h"
#include "main/assert_fail.h"
#include "main/game_camera.h"
#include "main/xenoActor.h"
#include "main/TiGlobalColl.h"
#include "main/TiMRPackage.h"
#include "main/ti_dynamics_node.h"
#include "main/nml_packet_add.h"

#include "main/cur_matrix_asm.h"
/* 1 when the list exists and has items. */
int x2_cfePackHasGeometries(CfePackHeader *list) {
    if (list != 0 && list->geometryCount != 0) {
        return 1;
    }
    return 0;
}

/* Samples a flag record: its track at `time` into its value and into visibility bit `index` of the
 * actor. */
void x2_cfeRecordSample(int time, struct XenoActor *owner, CfeFlagRecord *record, int index) {
    int value;

    if (record->track[0] != 0) {
        value = (int)x2_cfeTrackSampleStep(record->track[0], time);
        record->value = value;
        if (value != 0) {
            owner->visibility[index >> 5] |= 1 << (index & 0x1F);
        } else {
            owner->visibility[index >> 5] &= ~(1 << (index & 0x1F));
        }
    }
}

/* Samples one record per geometry of the actor's pack (records[i] into visibility bit i). */
void x2_cfeRecordListSample(int time, struct XenoActor *owner, CfeFlagRecord *records) {
    /* XenoActor keeps the pack as an int. */
    CfePackHeader *list = (CfePackHeader *)owner->rsrc[XAct_Rsrc_MDL];
    int i;

    if (x2_cfePackHasGeometries(list)) {
        for (i = 0; i < list->geometryCount; i++) {
            x2_cfeRecordSample(time, owner, &records[i], i);
        }
    }
}

/* XenoActor's vector at +0x90 as the node's scale tracks write it. The original reaches it through a
 * union here: after a store to a component the node's actor pointer is loaded again (alias set 0).
 * uwamonoPlayerUpdate needs the plain member of XenoActor, so the union is this file's view. */
typedef struct CfeActorScale {
    unsigned char unmodeled_000[0x90];
    union {
        AlignedVector4 scale;
    };
} CfeActorScale;

/* XenoActor drawFlags: hidden, translucent and drawn with the alpha. */
#define CFE_ACTOR_HIDDEN 0x4
#define CFE_ACTOR_ALPHA 0x10000
#define CFE_ACTOR_TRANSLUCENT 0x2000000

/* Evaluates one entry of cfeActors at `time`: every track that is set drives its value (the actor's transform,
 * channel values, mode, selector, play range, speeds, draw state and attachment, the flag records and the entry
 * position), and the entry position is moved from the world into the space in front of the actor. */
void x2_cfeActorEvaluate(CfeActor *entry, int time) {
    struct XenoActor *actor;
    struct XenoActor *shown;
    float alpha;
    Vector4 offset;
    int slot;
    int changed;

    if (entry->track[CFE_ACTOR_TRACK_POSITION + 0] != 0) {
        entry->actor->position.x = x2_cfeTrackSample(entry->track[CFE_ACTOR_TRACK_POSITION + 0], time);
    }
    if (entry->track[CFE_ACTOR_TRACK_POSITION + 1] != 0) {
        entry->actor->position.y = x2_cfeTrackSample(entry->track[CFE_ACTOR_TRACK_POSITION + 1], time);
    }
    if (entry->track[CFE_ACTOR_TRACK_POSITION + 2] != 0) {
        entry->actor->position.z = x2_cfeTrackSample(entry->track[CFE_ACTOR_TRACK_POSITION + 2], time);
    }
    if (entry->track[CFE_ACTOR_TRACK_ROTATION + 0] != 0) {
        entry->actor->rotation.x = x2_cfeTrackSample(entry->track[CFE_ACTOR_TRACK_ROTATION + 0], time);
    }
    if (entry->track[CFE_ACTOR_TRACK_ROTATION + 1] != 0) {
        entry->actor->rotation.y = x2_cfeTrackSample(entry->track[CFE_ACTOR_TRACK_ROTATION + 1], time);
    }
    if (entry->track[CFE_ACTOR_TRACK_ROTATION + 2] != 0) {
        entry->actor->rotation.z = x2_cfeTrackSample(entry->track[CFE_ACTOR_TRACK_ROTATION + 2], time);
    }
    if (entry->track[CFE_ACTOR_TRACK_SCALE + 0] != 0) {
        ((CfeActorScale *)entry->actor)->scale.x = x2_cfeTrackSample(entry->track[CFE_ACTOR_TRACK_SCALE + 0], time);
    }
    if (entry->track[CFE_ACTOR_TRACK_SCALE + 1] != 0) {
        ((CfeActorScale *)entry->actor)->scale.y = x2_cfeTrackSample(entry->track[CFE_ACTOR_TRACK_SCALE + 1], time);
    }
    if (entry->track[CFE_ACTOR_TRACK_SCALE + 2] != 0) {
        ((CfeActorScale *)entry->actor)->scale.z = x2_cfeTrackSample(entry->track[CFE_ACTOR_TRACK_SCALE + 2], time);
    }
    offset.x = entry->lookTarget.x - entry->actor->position.x;
    offset.y = entry->lookTarget.y - entry->actor->position.y;
    offset.z = entry->lookTarget.z - entry->actor->position.z;
    entry->lookTarget.z = __builtin_sqrtf(offset.x * offset.x + offset.z * offset.z);
    entry->lookTarget.y = offset.y;
    entry->lookTarget.x = 0.0f;
    x2_xglCurSetRotateY(entry->actor->rotation.y);
    x2_xglCurApplyVector(&entry->lookTarget, &entry->lookTarget);
    entry->lookTarget.x += entry->actor->position.x;
    entry->lookTarget.y += entry->actor->position.y;
    entry->lookTarget.z += entry->actor->position.z;
    if (entry->track[CFE_ACTOR_TRACK_CHANNEL] != 0) {
        entry->channelValue = x2_cfeTrackSampleStep(entry->track[CFE_ACTOR_TRACK_CHANNEL], time);
        x2_XenoActorSetBlendFrames(entry->actor, entry->channelValue);
        x2_XenoActorSetBlendFramesB(entry->actor, entry->channelValue);
    }
    slot = entry->slot;
    if (entry->track[CFE_ACTOR_TRACK_SLOT] != 0) {
        slot = x2_cfeTrackSampleStep(entry->track[CFE_ACTOR_TRACK_SLOT], time);
    }
    if (entry->track[CFE_ACTOR_TRACK_SPEED_A] != 0) {
        entry->speedA = x2_cfeTrackSampleStep(entry->track[CFE_ACTOR_TRACK_SPEED_A], time);
        x2_tiMRStateSetSpeed(XenoActorMotionState(entry->actor, 0), entry->speedA);
    }
    if (entry->track[CFE_ACTOR_TRACK_SPEED_B] != 0) {
        entry->speedB = x2_cfeTrackSampleStep(entry->track[CFE_ACTOR_TRACK_SPEED_B], time);
        x2_tiMRStateSetSpeed(XenoActorMotionState(entry->actor, 1), entry->speedB);
    }
    if (entry->track[CFE_ACTOR_TRACK_FORCE_MODE] != 0) {
        entry->forceMode = x2_cfeTrackSampleStep(entry->track[CFE_ACTOR_TRACK_FORCE_MODE], time);
    }
    if (entry->track[CFE_ACTOR_TRACK_MODE] != 0) {
        entry->mode = x2_cfeTrackSampleStep(entry->track[CFE_ACTOR_TRACK_MODE], time);
        if (entry->actor->mode != entry->mode || slot != entry->slot || time == x2_cfeRangeGetMin() ||
            entry->forceMode != 0) {
            entry->slot = slot;
            x2_XenoActorSetBlendLocal(entry->actor);
            x2_XenoActorSetModeInSlot(entry->actor, entry->slot, entry->mode);
            entry->playStart = entry->actor->motion[0].range[0];
            entry->playEnd = entry->actor->motion[0].range[1];
        }
    }
    changed = 0;
    if (entry->track[CFE_ACTOR_TRACK_PLAY_START] != 0) {
        entry->playStart = x2_cfeTrackSampleStep(entry->track[CFE_ACTOR_TRACK_PLAY_START], time);
        changed = 1;
    }
    if (entry->track[CFE_ACTOR_TRACK_PLAY_END] != 0) {
        entry->playEnd = x2_cfeTrackSampleStep(entry->track[CFE_ACTOR_TRACK_PLAY_END], time);
        changed = 1;
    }
    if (changed) {
        x2_XenoActorSetPlayRange(entry->actor, entry->playStart, entry->playEnd);
    }
    if (entry->track[CFE_ACTOR_TRACK_SELECTOR] != 0) {
        entry->selector = x2_cfeTrackSampleStep(entry->track[CFE_ACTOR_TRACK_SELECTOR], time);
        if (entry->actor->selector != entry->selector || time == x2_cfeRangeGetMin()) {
            x2_XenoActorSetBlendLocalB(entry->actor);
            x2_XenoActorSetSelector(entry->actor, entry->selector);
        }
    }
    if (entry->track[CFE_ACTOR_TRACK_DRAW_MODE] != 0) {
        entry->drawMode = x2_cfeTrackSampleStep(entry->track[CFE_ACTOR_TRACK_DRAW_MODE], time);
        entry->actor->shadowType = entry->drawMode;
    }
    if (entry->track[CFE_ACTOR_TRACK_TRANSLUCENT] != 0) {
        entry->translucent = x2_cfeTrackSampleStep(entry->track[CFE_ACTOR_TRACK_TRANSLUCENT], time);
    }
    if (entry->translucent != 0) {
        entry->actor->drawFlags |= CFE_ACTOR_TRANSLUCENT;
    } else {
        entry->actor->drawFlags &= ~CFE_ACTOR_TRANSLUCENT;
    }
    if (entry->track[CFE_ACTOR_TRACK_ALPHA] != 0) {
        alpha = x2_cfeTrackSample(entry->track[CFE_ACTOR_TRACK_ALPHA], time);
        actor = entry->actor;
        actor->alpha = alpha;
        if (alpha == 1.0f) {
            actor->drawFlags &= ~CFE_ACTOR_ALPHA;
        } else {
            actor->drawFlags |= CFE_ACTOR_ALPHA;
        }
        shown = entry->actor;
        if (shown->alpha <= 0.0f) {
            shown->shadowType = 0;
            shown->drawFlags |= CFE_ACTOR_HIDDEN;
        } else {
            shown->shadowType = entry->drawMode;
            shown->drawFlags &= ~CFE_ACTOR_HIDDEN;
        }
    }
    if (entry->track[CFE_ACTOR_TRACK_PARENT_ACT] != 0) {
        entry->parentActId = x2_cfeTrackSampleStep(entry->track[CFE_ACTOR_TRACK_PARENT_ACT], time);
    }
    if (entry->track[CFE_ACTOR_TRACK_PARENT_MAT] != 0) {
        entry->parentMatId = x2_cfeTrackSampleStep(entry->track[CFE_ACTOR_TRACK_PARENT_MAT], time);
    }
    if (entry->parentActId >= 0) {
        if (entry->actor->parent != 0) {
            if (x2_XenoActorReleaseChild(entry->actor->parent, entry->actor) != 1) {
                x2_assertFailed("XenoActorReleaseChild(pAct->pAct->pParent, pAct->pAct) == true", "../cfeEvaluate.euc.c",
                             393);
            }
        }
        if (x2_XenoActorAppendChildOnJoint(x2_cfeActors[entry->parentActId].actor, entry->actor, entry->parentMatId) != 1) {
            x2_assertFailed(
                "XenoActorAppendChildOnJoint(actor[pAct->parentActID].pAct, pAct->pAct, pAct->parentMatID) == true",
                "../cfeEvaluate.euc.c", 396);
        }
    } else if (entry->actor->parent != 0) {
        if (x2_XenoActorReleaseChild(entry->actor->parent, entry->actor) != 1) {
            x2_assertFailed("XenoActorReleaseChild(pAct->pAct->pParent, pAct->pAct) == true", "../cfeEvaluate.euc.c", 402);
        }
    }
    if (entry->track[CFE_ACTOR_TRACK_DAMP_OFFSET] != 0) {
        entry->dampOffset = x2_cfeTrackSampleStep(entry->track[CFE_ACTOR_TRACK_DAMP_OFFSET], time);
    }
    if (entry->track[CFE_ACTOR_TRACK_FIRST_WORD] != 0) {
        entry->firstWord = x2_cfeTrackSampleStep(entry->track[CFE_ACTOR_TRACK_FIRST_WORD], time);
        x2_XenoActorSetSolverPasses(entry->actor, entry->firstWord);
    }
    x2_cfeRecordListSample(time, entry->actor, entry->records);
    if (entry->headTrack[CFE_ACTOR_HEAD_LOOK_ENABLED] != 0) {
        if (x2_cfeTrackSampleStep(entry->headTrack[CFE_ACTOR_HEAD_LOOK_ENABLED], time) != 0.0f) {
            entry->flags |= CFE_ACTOR_LOOK_ENABLED;
        } else {
            entry->flags &= ~CFE_ACTOR_LOOK_ENABLED;
        }
    }
    if (entry->headTrack[CFE_ACTOR_HEAD_POSITION + 0] != 0) {
        entry->lookTarget.x = x2_cfeTrackSample(entry->headTrack[CFE_ACTOR_HEAD_POSITION + 0], time);
    }
    if (entry->headTrack[CFE_ACTOR_HEAD_POSITION + 1] != 0) {
        entry->lookTarget.y = x2_cfeTrackSample(entry->headTrack[CFE_ACTOR_HEAD_POSITION + 1], time);
    }
    if (entry->headTrack[CFE_ACTOR_HEAD_POSITION + 2] != 0) {
        entry->lookTarget.z = x2_cfeTrackSample(entry->headTrack[CFE_ACTOR_HEAD_POSITION + 2], time);
    }
}

/* Evaluates every actor entry of cfeActors (cfeEntryCount of them) with cfeActorEvaluate. */
int x2_cfeActorTableEvaluate(int sample_param) {
    CfeActor *entry;
    int result;
    int i;

    result = x2_cfeEntryCount;
    if (result != 0) {
        i = 0;
        if (result > 0) {
            entry = x2_cfeActors;
            do {
                i++;
                x2_cfeActorEvaluate(entry, sample_param);
                entry++;
                result = i < x2_cfeEntryCount;
            } while (result != 0);
        }
    }
    return result;
}

/* Builds the record's matrix into dest_matrix: translation from evaluated[0], rotations from evaluated[1], scale from
 * evaluated[2]. */
void x2_cfeRecordBuildMatrix(CfeEvalRecord *record, f32 dest_matrix[4][4]) {
    x2_xglCurSetTranslate(&record->evaluated[0].vector);
    x2_xglCurMulRotateZ(record->evaluated[1].vector.z);
    x2_xglCurMulRotateY(record->evaluated[1].vector.y);
    x2_xglCurMulRotateX(record->evaluated[1].vector.x);
    x2_xglCurMulScaleXYZ(&record->evaluated[2].vector.x);
    x2_xglCurMatrixGet(dest_matrix);
}

/* Samples the nine sources of a record into its three vectors, then builds its matrix (cfeRecordBuildMatrix). */
void x2_cfeRecordEvaluate(CfeEvalRecord *record, f32 dest_matrix[4][4], int sample_param) {
    if (record->source[0] != 0) {
        record->evaluated[0].vector.x = x2_cfeTrackSample(record->source[0], sample_param);
    }
    if (record->source[1] != 0) {
        record->evaluated[0].vector.y = x2_cfeTrackSample(record->source[1], sample_param);
    }
    if (record->source[2] != 0) {
        record->evaluated[0].vector.z = x2_cfeTrackSample(record->source[2], sample_param);
    }
    if (record->source[3] != 0) {
        record->evaluated[1].vector.x = x2_cfeTrackSample(record->source[3], sample_param);
    }
    if (record->source[4] != 0) {
        record->evaluated[1].vector.y = x2_cfeTrackSample(record->source[4], sample_param);
    }
    if (record->source[5] != 0) {
        record->evaluated[1].vector.z = x2_cfeTrackSample(record->source[5], sample_param);
    }
    if (record->source[6] != 0) {
        record->evaluated[2].vector.x = x2_cfeTrackSample(record->source[6], sample_param);
    }
    if (record->source[7] != 0) {
        record->evaluated[2].vector.y = x2_cfeTrackSample(record->source[7], sample_param);
    }
    if (record->source[8] != 0) {
        record->evaluated[2].vector.z = x2_cfeTrackSample(record->source[8], sample_param);
    }
    x2_cfeRecordBuildMatrix(record, dest_matrix);
}

/* Evaluates every group at `time`: its position from tracks 0..2, the light value from track 4 and the
 * hidden flag from track 3 (hidden, or shown with its light applied and its collision set made current),
 * then the records of all its parts into their matrices. */
void x2_cfeGroupTableEvaluate(int time) {
    int i;
    int j;

    for (i = 0; i < x2_cfeGroupCount; i++) {
        if (x2_cfeMaps[i].tracks[0] != 0) {
            x2_cfeMaps[i].colorScale.x = x2_cfeTrackSample(x2_cfeMaps[i].tracks[0], time);
        }
        if (x2_cfeMaps[i].tracks[1] != 0) {
            x2_cfeMaps[i].colorScale.y = x2_cfeTrackSample(x2_cfeMaps[i].tracks[1], time);
        }
        if (x2_cfeMaps[i].tracks[2] != 0) {
            x2_cfeMaps[i].colorScale.z = x2_cfeTrackSample(x2_cfeMaps[i].tracks[2], time);
        }
        if (x2_cfeMaps[i].tracks[4] != 0) {
            x2_cfeMaps[i].texMapDrop = x2_cfeTrackSampleStep(x2_cfeMaps[i].tracks[4], time);
        }
        if (x2_cfeMaps[i].tracks[3] != 0) {
            if ((int)x2_cfeTrackSampleStep(x2_cfeMaps[i].tracks[3], time) != 0) {
                x2_cfeMaps[i].object->drawFlags |= CFE_ACTOR_HIDDEN;
            } else {
                if (x2_cfeMaps[i].texMapDrop != 0) {
                    x2_pxySetTexMapDropAll();
                }
                x2_pxySetColorScale(&x2_cfeMaps[i].colorScale);
                x2_cfeMaps[i].object->drawFlags &= ~CFE_ACTOR_HIDDEN;
                x2_tiGlobalCollSetHandle(x2_cfeMaps[i].collision);
            }
        }
        if (x2_cfeMaps[i].parts != 0) {
            for (j = 0; j < x2_cfeMaps[i].parts->geometryCount; j++) {
                x2_cfeRecordEvaluate(&x2_cfeMaps[i].records[j], x2_cfeMaps[i].matrices[j], time);
            }
        }
    }
}


/* -1.0f and 1.0f: the random sign of a shake offset. */
extern f32 x2_cfeShakeSigns[4];

/* The units of the shake amount for the position and the rotation. */
#define CFE_SHAKE_POSITION_UNIT 0.001f
#define CFE_SHAKE_ROTATION_UNIT 0.0001f

/* Evaluates the studio camera at `time`: its position, rotation and field of view from their tracks, and
 * the camera shake: while it is on, the camera moves from one random offset to the next over shakeFrames
 * frames (the counter only runs when `paused` is 0); off, the offsets are cleared. Then moves the studio. */
void x2_cfeCameraEvaluate(int time, int paused) {
    float blend;
    float rest;

    x2_xglStudioGetCamera(&x2_cfeCamera.eval.camera, 0);
    if (x2_cfeCamera.eval.flags & CFE_CAMERA_HELD) {
        return;
    }
    if (x2_cfeCamera.eval.track[CFE_CAMERA_TRACK_POSITION + 0] != 0) {
        x2_cfeCamera.eval.camera->travel.position.x =
            x2_cfeTrackSample(x2_cfeCamera.eval.track[CFE_CAMERA_TRACK_POSITION + 0], time);
    }
    if (x2_cfeCamera.eval.track[CFE_CAMERA_TRACK_POSITION + 1] != 0) {
        x2_cfeCamera.eval.camera->travel.position.y =
            x2_cfeTrackSample(x2_cfeCamera.eval.track[CFE_CAMERA_TRACK_POSITION + 1], time);
    }
    if (x2_cfeCamera.eval.track[CFE_CAMERA_TRACK_POSITION + 2] != 0) {
        x2_cfeCamera.eval.camera->travel.position.z =
            x2_cfeTrackSample(x2_cfeCamera.eval.track[CFE_CAMERA_TRACK_POSITION + 2], time);
    }
    if (x2_cfeCamera.eval.track[CFE_CAMERA_TRACK_ROTATION + 0] != 0) {
        x2_cfeCamera.eval.camera->travel.rotation.x =
            x2_cfeTrackSample(x2_cfeCamera.eval.track[CFE_CAMERA_TRACK_ROTATION + 0], time);
    }
    if (x2_cfeCamera.eval.track[CFE_CAMERA_TRACK_ROTATION + 1] != 0) {
        x2_cfeCamera.eval.camera->travel.rotation.y =
            x2_cfeTrackSample(x2_cfeCamera.eval.track[CFE_CAMERA_TRACK_ROTATION + 1], time);
    }
    if (x2_cfeCamera.eval.track[CFE_CAMERA_TRACK_ROTATION + 2] != 0) {
        x2_cfeCamera.eval.camera->travel.rotation.z =
            x2_cfeTrackSample(x2_cfeCamera.eval.track[CFE_CAMERA_TRACK_ROTATION + 2], time);
    }
    if (x2_cfeCamera.eval.track[CFE_CAMERA_TRACK_FOV] != 0) {
        x2_cfeCamera.eval.camera->travel.fov = x2_cfeTrackSample(x2_cfeCamera.eval.track[CFE_CAMERA_TRACK_FOV], time);
    }
    if (x2_cfeCamera.eval.track[CFE_CAMERA_TRACK_SHAKE_ON] != 0) {
        x2_cfeCamera.eval.shakeOn = x2_cfeTrackSampleStep(x2_cfeCamera.eval.track[CFE_CAMERA_TRACK_SHAKE_ON], time);
    }
    if (x2_cfeCamera.eval.track[CFE_CAMERA_TRACK_SHAKE_FRAMES] != 0) {
        x2_cfeCamera.eval.shakeFrames = x2_cfeTrackSampleStep(x2_cfeCamera.eval.track[CFE_CAMERA_TRACK_SHAKE_FRAMES], time);
    }
    if (x2_cfeCamera.eval.track[CFE_CAMERA_TRACK_SHAKE_AMOUNT] != 0) {
        x2_cfeCamera.eval.shakeAmount = x2_cfeTrackSampleStep(x2_cfeCamera.eval.track[CFE_CAMERA_TRACK_SHAKE_AMOUNT], time);
    }
    if (x2_cfeCamera.eval.shakeOn != 0 && x2_cfeCamera.eval.shakeAmount != 0) {
        if (x2_cfeCamera.eval.shakeCounter < 0 && paused == 0) {
            x2_cfeCamera.eval.shakeCounter = x2_cfeCamera.eval.shakeFrames;
            x2_cfeCamera.eval.from = x2_cfeCamera.eval.to;
            x2_cfeCamera.eval.to.position[0] =
                x2_xglSRand() % (x2_cfeCamera.eval.shakeAmount + 1) * CFE_SHAKE_POSITION_UNIT * x2_cfeShakeSigns[x2_xglSRand() & 1];
            x2_cfeCamera.eval.to.position[1] =
                x2_xglSRand() % (x2_cfeCamera.eval.shakeAmount + 1) * CFE_SHAKE_POSITION_UNIT * x2_cfeShakeSigns[x2_xglSRand() & 1];
            x2_cfeCamera.eval.to.position[2] =
                x2_xglSRand() % (x2_cfeCamera.eval.shakeAmount + 1) * CFE_SHAKE_POSITION_UNIT * x2_cfeShakeSigns[x2_xglSRand() & 1];
            x2_cfeCamera.eval.to.rotation[0] =
                x2_xglSRand() % (x2_cfeCamera.eval.shakeAmount + 1) * CFE_SHAKE_ROTATION_UNIT * x2_cfeShakeSigns[x2_xglSRand() & 1];
            x2_cfeCamera.eval.to.rotation[1] =
                x2_xglSRand() % (x2_cfeCamera.eval.shakeAmount + 1) * CFE_SHAKE_ROTATION_UNIT * x2_cfeShakeSigns[x2_xglSRand() & 1];
            x2_cfeCamera.eval.to.rotation[2] =
                x2_xglSRand() % (x2_cfeCamera.eval.shakeAmount + 1) * CFE_SHAKE_ROTATION_UNIT * x2_cfeShakeSigns[x2_xglSRand() & 1];
        }
        blend = (float)x2_cfeCamera.eval.shakeCounter / (float)(x2_cfeCamera.eval.shakeFrames + 1);
        if (1.0f < blend) {
            blend = 1.0f;
        }
        rest = 1.0f - blend;
        x2_cfeCamera.eval.camera->travel.position.x +=
            x2_cfeCamera.eval.from.position[0] * blend + x2_cfeCamera.eval.to.position[0] * rest;
        x2_cfeCamera.eval.camera->travel.position.y +=
            x2_cfeCamera.eval.from.position[1] * blend + x2_cfeCamera.eval.to.position[1] * rest;
        x2_cfeCamera.eval.camera->travel.position.z +=
            x2_cfeCamera.eval.from.position[2] * blend + x2_cfeCamera.eval.to.position[2] * rest;
        x2_cfeCamera.eval.camera->travel.rotation.x +=
            x2_cfeCamera.eval.from.rotation[0] * blend + x2_cfeCamera.eval.to.rotation[0] * rest;
        x2_cfeCamera.eval.camera->travel.rotation.y +=
            x2_cfeCamera.eval.from.rotation[1] * blend + x2_cfeCamera.eval.to.rotation[1] * rest;
        x2_cfeCamera.eval.camera->travel.rotation.z +=
            x2_cfeCamera.eval.from.rotation[2] * blend + x2_cfeCamera.eval.to.rotation[2] * rest;
        if (paused == 0) {
            x2_cfeCamera.eval.shakeCounter--;
        }
    } else {
        x2_cfeCamera.eval.shakeCounter = 0;
        memset(&x2_cfeCamera.eval.from, 0, sizeof(x2_cfeCamera.eval.from));
        memset(&x2_cfeCamera.eval.to, 0, sizeof(x2_cfeCamera.eval.to));
    }
    x2_xglStudioMove();
}

/* SefEffectRecord.scale (+0x20) is the effect's scale: sef.c builds the effect matrix with it. The original writes
 * it through a union (alias set 0), hence DoublewordVector4; plain stores to the member change the code. */

/* Effect record flag: the record is drawn without the view-volume test (sv_get_image_item.c's culling
 * skips records with it). */
#define CFE_EFFECT_NO_CULL 0x10

/* Spawns the command's effect (clearing its owner flags first), sets its scale, runs its first
 * frames (one step per 15 frames) and, when the command names an owner entry, hands the effect
 * to that entry's object. */
void x2_cfeCommandSpawn(CfeEffect *command) {
    SefEffectRecord *effect;
    CfeActor *entry;

    if (command->flag != 0) {
        x2_sefClearOwnerFlags((command->page_index << CFE_PAGE_SHIFT) | command->page_offset | CFE_BANK_FLAGGED,
                           CFE_OWNER_FLAGS);
        effect = x2_sefCreateEffectCf((command->page_index << CFE_PAGE_SHIFT) | command->page_offset | CFE_BANK_FLAGGED,
                                   &command->position, &command->rotation);
    } else {
        x2_sefClearOwnerFlags((command->page_index << CFE_PAGE_SHIFT) | command->page_offset | CFE_BANK_PLAIN,
                           CFE_OWNER_FLAGS);
        effect = x2_sefCreateEffectCf((command->page_index << CFE_PAGE_SHIFT) | command->page_offset | CFE_BANK_PLAIN,
                                   &command->position, &command->rotation);
    }
    if (effect != 0) {
        ((DoublewordVector4 *)&effect->scale)->vector.x = command->scale[0];
        ((DoublewordVector4 *)&effect->scale)->vector.y = command->scale[1];
        ((DoublewordVector4 *)&effect->scale)->vector.z = command->scale[2];
        x2_sefExecEffectSteps(effect, command->frames, command->frames / 15 + 1);
        effect->flags |= CFE_EFFECT_NO_CULL;
    }
    if (command->owner >= 0 && effect != 0) {
        entry = x2_cfeGetEntry(command->owner);
        if (entry != 0) {
            x2_sefSetRecordOwner(effect, entry->actor);
        }
    }
}

/* Builds the command word from page_index and page_offset; the flag selects bank 0x20000000 or 0x10000000. */
void x2_cfeCommandSetOwnerFlags(CfeEffect *command) {
    if (command->flag != 0) {
        x2_sefSetOwnerFlags((command->page_index << CFE_PAGE_SHIFT) | command->page_offset | CFE_BANK_FLAGGED,
                         CFE_OWNER_FLAGS);
        return;
    }
    x2_sefSetOwnerFlags((command->page_index << CFE_PAGE_SHIFT) | command->page_offset | CFE_BANK_PLAIN, CFE_OWNER_FLAGS);
}

void x2_cfeCommandReleaseRecords(CfeEffect *command) {
    if (command->flag != 0) {
        x2_sefKillEffect((command->page_index << CFE_PAGE_SHIFT) | command->page_offset | CFE_BANK_FLAGGED);
        return;
    }
    x2_sefKillEffect((command->page_index << CFE_PAGE_SHIFT) | command->page_offset | CFE_BANK_PLAIN);
}

/* The actions of a command (CfeEffect.action). */
#define CFE_ACTION_NONE 0
#define CFE_ACTION_SPAWN 1
#define CFE_ACTION_SET_OWNER_FLAGS 2
#define CFE_ACTION_RELEASE 3
#define CFE_ACTION_RESPAWN 4

/* Releases the command's records and spawns its effect again. */
static inline void cfeCommandRespawn(CfeEffect *command) {
    x2_cfeCommandReleaseRecords(command);
    x2_cfeCommandSpawn(command);
}

/* Samples the command's tracks at `time` (position, rotation, scale, frames, owner, action) and runs
 * its action: 1 spawns the effect, 2 sets the owner flags, 3 releases the owned records, 4 releases
 * them and spawns the effect again. */
void x2_cfeCommandEvaluate(CfeEffect *command, int time) {
    if (command->track[CFE_COMMAND_TRACK_POSITION + 0] != 0) {
        command->position.x = x2_cfeTrackSample(command->track[CFE_COMMAND_TRACK_POSITION + 0], time);
    }
    if (command->track[CFE_COMMAND_TRACK_POSITION + 1] != 0) {
        command->position.y = x2_cfeTrackSample(command->track[CFE_COMMAND_TRACK_POSITION + 1], time);
    }
    if (command->track[CFE_COMMAND_TRACK_POSITION + 2] != 0) {
        command->position.z = x2_cfeTrackSample(command->track[CFE_COMMAND_TRACK_POSITION + 2], time);
    }
    if (command->track[CFE_COMMAND_TRACK_ROTATION + 0] != 0) {
        command->rotation.x = x2_cfeTrackSample(command->track[CFE_COMMAND_TRACK_ROTATION + 0], time);
    }
    if (command->track[CFE_COMMAND_TRACK_ROTATION + 1] != 0) {
        command->rotation.y = x2_cfeTrackSample(command->track[CFE_COMMAND_TRACK_ROTATION + 1], time);
    }
    if (command->track[CFE_COMMAND_TRACK_ROTATION + 2] != 0) {
        command->rotation.z = x2_cfeTrackSample(command->track[CFE_COMMAND_TRACK_ROTATION + 2], time);
    }
    if (command->track[CFE_COMMAND_TRACK_SCALE + 0] != 0) {
        command->scale[0] = x2_cfeTrackSample(command->track[CFE_COMMAND_TRACK_SCALE + 0], time);
    }
    if (command->track[CFE_COMMAND_TRACK_SCALE + 1] != 0) {
        command->scale[1] = x2_cfeTrackSample(command->track[CFE_COMMAND_TRACK_SCALE + 1], time);
    }
    if (command->track[CFE_COMMAND_TRACK_SCALE + 2] != 0) {
        command->scale[2] = x2_cfeTrackSample(command->track[CFE_COMMAND_TRACK_SCALE + 2], time);
    }
    if (command->track[CFE_COMMAND_TRACK_FRAMES] != 0) {
        command->frames = (int)x2_cfeTrackSampleStep(command->track[CFE_COMMAND_TRACK_FRAMES], time);
    }
    if (command->track[CFE_COMMAND_TRACK_OWNER] != 0) {
        command->owner = (int)x2_cfeTrackSampleStep(command->track[CFE_COMMAND_TRACK_OWNER], time);
    }
    if (command->track[CFE_COMMAND_TRACK_ACTION] != 0) {
        command->action = (int)x2_cfeTrackSampleStep(command->track[CFE_COMMAND_TRACK_ACTION], time);
        switch (command->action) {
        case CFE_ACTION_NONE: break;
        case CFE_ACTION_SPAWN: x2_cfeCommandSpawn(command); break;
        case CFE_ACTION_SET_OWNER_FLAGS: x2_cfeCommandSetOwnerFlags(command); break;
        case CFE_ACTION_RELEASE: x2_cfeCommandReleaseRecords(command); break;
        case CFE_ACTION_RESPAWN: cfeCommandRespawn(command); break;
        }
    }
}

/* Evaluates every command of cfeEffects at `time`. */
void x2_cfeCommandTableEvaluate(int time) {
    int i;

    if (x2_cfeCommandCount != 0) {
        for (i = 0; i < x2_cfeCommandCount; i++) {
            x2_cfeCommandEvaluate(&x2_cfeEffects[i], time);
        }
    }
}

/* Samples the tracks of the four light rows at `time` and rotates each row's direction. */
void x2_cfeLightTableEvaluate(int time) {
    CfeLight *row;
    int i;

    for (i = 0; i < 4; i++) {
        row = &x2_cfeLights[i];
        if (row->track[CFE_LIGHT_TRACK_EXTRA + 0] != 0) {
            row->extra[0] = x2_cfeTrackSample(row->track[CFE_LIGHT_TRACK_EXTRA + 0], time);
        }
        if (row->track[CFE_LIGHT_TRACK_EXTRA + 1] != 0) {
            row->extra[1] = x2_cfeTrackSample(row->track[CFE_LIGHT_TRACK_EXTRA + 1], time);
        }
        if (row->track[CFE_LIGHT_TRACK_EXTRA + 2] != 0) {
            row->extra[2] = x2_cfeTrackSample(row->track[CFE_LIGHT_TRACK_EXTRA + 2], time);
        }
        if (row->track[CFE_LIGHT_TRACK_COLOR + 0] != 0) {
            row->color[0] = x2_cfeTrackSample(row->track[CFE_LIGHT_TRACK_COLOR + 0], time);
        }
        if (row->track[CFE_LIGHT_TRACK_COLOR + 1] != 0) {
            row->color[1] = x2_cfeTrackSample(row->track[CFE_LIGHT_TRACK_COLOR + 1], time);
        }
        if (row->track[CFE_LIGHT_TRACK_COLOR + 2] != 0) {
            row->color[2] = x2_cfeTrackSample(row->track[CFE_LIGHT_TRACK_COLOR + 2], time);
        }
        if (row->track[CFE_LIGHT_TRACK_ANGLE + 0] != 0) {
            row->angles[0] = x2_cfeTrackSample(row->track[CFE_LIGHT_TRACK_ANGLE + 0], time);
        }
        if (row->track[CFE_LIGHT_TRACK_ANGLE + 1] != 0) {
            row->angles[1] = x2_cfeTrackSample(row->track[CFE_LIGHT_TRACK_ANGLE + 1], time);
        }
        if (row->track[CFE_LIGHT_TRACK_ANGLE + 2] != 0) {
            row->angles[2] = x2_cfeTrackSample(row->track[CFE_LIGHT_TRACK_ANGLE + 2], time);
        }
        if (row->direction != 0) {
            x2_cfeDirectionFromAngles(row->direction, row->angles);
        }
    }
}

/* Samples the eight sources of the global block cfeFog. */
void x2_cfeGlobalEvaluate(int sample_param) {
    if (x2_cfeFog.source[0] != 0) {
        x2_cfeFog.evaluated[0].x = x2_cfeTrackSample(x2_cfeFog.source[0], sample_param);
    }
    if (x2_cfeFog.source[1] != 0) {
        x2_cfeFog.evaluated[0].y = x2_cfeTrackSample(x2_cfeFog.source[1], sample_param);
    }
    if (x2_cfeFog.source[2] != 0) {
        x2_cfeFog.evaluated[0].z = x2_cfeTrackSample(x2_cfeFog.source[2], sample_param);
    }
    if (x2_cfeFog.source[3] != 0) {
        x2_cfeFog.evaluated[1].x = x2_cfeTrackSample(x2_cfeFog.source[3], sample_param);
    }
    if (x2_cfeFog.source[4] != 0) {
        x2_cfeFog.evaluated[1].y = x2_cfeTrackSample(x2_cfeFog.source[4], sample_param);
    }
    if (x2_cfeFog.source[5] != 0) {
        x2_cfeFog.evaluated[1].z = x2_cfeTrackSample(x2_cfeFog.source[5], sample_param);
    }
    if (x2_cfeFog.source[6] != 0) {
        x2_cfeFog.evaluated[1].w = x2_cfeTrackSample(x2_cfeFog.source[6], sample_param);
    }
    if (x2_cfeFog.source[7] != 0) {
        x2_cfeFog.fogEnabled = (int)x2_cfeTrackSampleStep(x2_cfeFog.source[7], sample_param);
    }
}

/* Samples the ten sources of one entry of cfeMonitors. */
void x2_cfeEntryEvaluate(CfeMonitor *entry, int sample_param) {
    if (entry->source[0] != 0) {
        entry->evaluated[0].vector.x = x2_cfeTrackSample(entry->source[0], sample_param);
    }
    if (entry->source[1] != 0) {
        entry->evaluated[0].vector.y = x2_cfeTrackSample(entry->source[1], sample_param);
    }
    if (entry->source[2] != 0) {
        entry->evaluated[0].vector.z = x2_cfeTrackSample(entry->source[2], sample_param);
    }
    if (entry->source[3] != 0) {
        entry->evaluated[1].vector.x = x2_cfeTrackSample(entry->source[3], sample_param);
    }
    if (entry->source[4] != 0) {
        entry->evaluated[1].vector.y = x2_cfeTrackSample(entry->source[4], sample_param);
    }
    if (entry->source[5] != 0) {
        entry->evaluated[1].vector.z = x2_cfeTrackSample(entry->source[5], sample_param);
    }
    if (entry->source[6] != 0) {
        entry->evaluated[2].vector.x = x2_cfeTrackSample(entry->source[6], sample_param);
    }
    if (entry->source[7] != 0) {
        entry->evaluated[2].vector.y = x2_cfeTrackSample(entry->source[7], sample_param);
    }
    if (entry->source[8] != 0) {
        entry->evaluated[2].vector.z = x2_cfeTrackSample(entry->source[8], sample_param);
    }
    if (entry->source[9] != 0) {
        entry->rewind = (int)x2_cfeTrackSample(entry->source[9], sample_param);
    }
}

/* Evaluates the first cfeEvalEntryCount entries of cfeMonitors. */
int x2_cfeEntryTableEvaluate(int sample_param) {
    CfeMonitor *entry;
    CfeMonitor *next;
    int result;
    int i;

    result = x2_cfeEvalEntryCount;
    if (result != 0) {
        i = 0;
        if (result > 0) {
            next = &x2_cfeMonitors[0];
            do {
                i++;
                entry = next;
                next++;
                x2_cfeEntryEvaluate(entry, sample_param);
                result = i < x2_cfeEvalEntryCount;
            } while (result != 0);
        }
    }
    return result;
}

/* Samples the three sources of one slot of cfeScreenEffects. */
void x2_cfeSlotEvaluate(CfeScreenEffect *slot, int sample_param) {
    if (slot->source[CFE_SLOT_SOURCE_RESULT_INT] != 0) {
        slot->effectKind = (int)x2_cfeTrackSampleStep(slot->source[CFE_SLOT_SOURCE_RESULT_INT], sample_param);
    }
    if (slot->source[CFE_SLOT_SOURCE_SAMPLE_FLOAT] != 0) {
        slot->sample_float = x2_cfeTrackSample(slot->source[CFE_SLOT_SOURCE_SAMPLE_FLOAT], sample_param);
    }
    if (slot->source[CFE_SLOT_SOURCE_SAMPLE_INT] != 0) {
        slot->sample_int = (int)x2_cfeTrackSample(slot->source[CFE_SLOT_SOURCE_SAMPLE_INT], sample_param);
    }
}

/* Evaluates the three slots of cfeScreenEffects. */
void x2_cfeSlotTableEvaluate(int sample_param) {
    int i;

    for (i = 0; i < 3; i++) {
        x2_cfeSlotEvaluate(&x2_cfeScreenEffects[i], sample_param);
    }
}

/* Updates one sound record at `time`: samples its duration and value tracks and, when it has a
 * duration, sets the volume to the new value over |old - new| / duration steps (at least 1). */
void x2_cfeSndRecordEvaluate(CfeSndRecord *record, int time) {
    int old;
    int value;
    int steps;

    if (record->track[CFE_SND_TRACK_DURATION] != 0) {
        record->duration = (int)x2_cfeTrackSampleStep(record->track[CFE_SND_TRACK_DURATION], time);
    }
    if (record->track[CFE_SND_TRACK_VALUE] != 0) {
        old = record->value;
        value = (int)x2_cfeTrackSampleStep(record->track[CFE_SND_TRACK_VALUE], time);
        record->value = value;
        if (record->duration != 0) {
            steps = (int)(__builtin_fabsf((float)(old - value)) / (float)record->duration);
            if (steps == 0) {
                steps = 1;
            }
            x2_seVolumeSet(value, steps);
        }
    }
}

/* Evaluates record 0 at `time`. The argument's address is taken: the original
   keeps a frame for the call and does not tail-call cfeSndRecordEvaluate. */
void x2_cfeSndTableEvaluate(int time) {
    int *time_ref;
    time_ref = &time;
    x2_cfeSndRecordEvaluate(x2_cfeSndRecords, *time_ref);
}

extern unsigned short sRenderDepthBase;

/* RGBAQ q of 1.0 and the screen origin of the 12.4 vertex coordinates. */
#define CFE_GS_Q_ONE 0x3F800000
#define CFE_GS_ORIGIN_X 0x7000
#define CFE_GS_ORIGIN_Y 0x71C0

/* GS primitive: line. */
#define CFE_GS_PRIM_LINE 1

/* An RGBA colour word (red in the low byte) as an RGBAQ value with q = 1. */
#define CFE_GS_RGBAQ(color)                                                                                            \
    GS_SET_RGBAQ((color) & 0xFF, ((color) >> 8) & 0xFF, ((color) >> 16) & 0xFF, ((color) >> 24) & 0xFF, CFE_GS_Q_ONE)

/* Queues a Gouraud-shaded line from (x0, y0) in colour0 to (x1, y1) in colour1 at `depth` (pixels,
 * depth test GEQUAL), submitted deferred. */
void x2_cfeDrawLine(int x0, int y0, int x1, int y1, unsigned int color0, unsigned int color1, unsigned int depth) {
    u64 *cursor;
    u64 *start;

    x2_nmlPacketGsInit();
    cursor = (u64 *)&x2_xglDirectQueueBuffer[x2_xglDirectQueueCount];
    start = cursor;
    GS_PUT(cursor, GS_TEST_1, GS_SET_TEST(0, 0, 0, 0, 0, 0, 1, 2));
    GS_PUT(cursor, GS_ZBUF_1, GS_SET_ZBUF(sRenderDepthBase, 1, 0));
    GS_PUT(cursor, GS_PRIM, GS_SET_PRIM(CFE_GS_PRIM_LINE, 1, 0, 0, 0, 0, 0, 0, 0));
    GS_PUT(cursor, GS_RGBAQ, CFE_GS_RGBAQ(color0));
    GS_PUT(cursor, GS_XYZF2, GS_SET_XYZ((x0 << 4) + CFE_GS_ORIGIN_X, (y0 << 4) + CFE_GS_ORIGIN_Y, depth));
    GS_PUT(cursor, GS_RGBAQ, CFE_GS_RGBAQ(color1));
    GS_PUT(cursor, GS_XYZF2, GS_SET_XYZ((x1 << 4) + CFE_GS_ORIGIN_X, (y1 << 4) + CFE_GS_ORIGIN_Y, depth));
    x2_xglDirectQueueCount += ((u32)cursor - (u32)start) >> 4;
    x2_xglDirectQueueDefer(0, 10);
}

/* A 0..1 float channel scaled to the 0..128 GS range. */
#define COLOR_BYTE(f) ((unsigned int)((f) * 128.0f) & 0xFF)
/* Screen position of a camera-space point around (x + 60, y + 40): a
   perspective with the eye 300 units behind the plane and a 450-unit scale. */
#define SCREEN_X(coord, depth) (x + 60 + (coord) * (distance + (depth)) / screen)
#define SCREEN_Y(coord, depth) (y + 40 + (coord) * (distance + (depth)) / screen)
/* One 8-bit channel of a packed RGBA colour. */
#define CHANNEL(c, shift) (((c) >> (shift)) & 0xFF)

/* The grid axes of cfeDrawRotationGrid: up (y) and front (z). */
static const AlignedVector4 cfeRotationGridUp = {0.0f, 1.0f, 0.0f, 1.0f};
static const AlignedVector4 cfeRotationGridFront = {0.0f, 0.0f, 1.0f, 1.0f};

/* Draws the orientation grid of a rotation: like cfeDrawDirectionGrid, with the grid turned by the angles
 * (x, then y) instead of towards a direction vector. The direction of the angles is computed but not used. */
void x2_cfeDrawRotationGrid(int x, int y, Vector4 *angles, float *color0, float *color1) {
    Matrix4 view;
    AlignedVector4 up = cfeRotationGridUp;
    AlignedVector4 front = cfeRotationGridFront;
    AlignedVector4 direction;
    float facing;
    XglCamera *camera;
    unsigned int near_color;
    unsigned int far_color;
    unsigned int mixed_color;
    float near_weight;
    float grid_pos;
    float distance;
    float screen;

    near_weight = 0.0f;
    facing = 0.0f;
    camera = x2_xglStudioSelectGetActiveCamera(0);
    distance = 300.0f;
    screen = 450.0f;
    near_color = 0;
    if (color0 != 0) {
        near_color = COLOR_BYTE(color0[0]) + (COLOR_BYTE(color0[1]) << 8) + (COLOR_BYTE(color0[2]) << 16) + 0x80000000;
    }
    if (color1 != 0) {
        far_color = COLOR_BYTE(color1[0]) + (COLOR_BYTE(color1[1]) << 8) + (COLOR_BYTE(color1[2]) << 16) + 0x80000000;
    } else {
        far_color = near_color;
    }
    {
        AlignedVector4 line[4];
        AlignedVector4 tip;

        x2_xglDirectionFromAngles(&direction, angles);
        x2_xglMatrixStackUnit();
        x2_xglMatrixStackRotX(camera->travel.rotation.x);
        x2_xglMatrixStackRotY(-camera->travel.rotation.y);
        x2_xglMatrixStackRotX(-angles->x);
        x2_xglMatrixStackRotY(angles->y);
        x2_xglMatrixStackSave(view);
        x2_xglVectorMulMat(&up, view, &up);
        x2_xglVectorInner(&facing, &up, &front);
        for (grid_pos = -60.0f; grid_pos <= 60.0f; grid_pos += 20.0f) {
            line[0].x = grid_pos;
            line[0].y = 0.0f;
            line[0].z = 60.0f;
            line[0].w = 1.0f;
            line[1].x = grid_pos;
            line[1].y = 0.0f;
            line[1].z = -60.0f;
            line[1].w = 1.0f;
            line[2].x = 60.0f;
            line[2].y = 0.0f;
            line[2].z = grid_pos;
            line[2].w = 1.0f;
            line[3].x = -60.0f;
            line[3].y = 0.0f;
            line[3].z = grid_pos;
            line[3].w = 1.0f;
            x2_xglVectorMulMat(&line[0], view, &line[0]);
            x2_xglVectorMulMat(&line[1], view, &line[1]);
            x2_xglVectorMulMat(&line[2], view, &line[2]);
            x2_xglVectorMulMat(&line[3], view, &line[3]);
            x2_cfeDrawLine(SCREEN_X(line[0].x, line[0].z), SCREEN_Y(line[0].y, line[0].z), SCREEN_X(line[1].x, line[1].z),
                        SCREEN_Y(line[1].y, line[1].z), near_color, far_color, 0xFFFFFF);
            mixed_color = 0;
            mixed_color +=
                (unsigned char)(near_weight * CHANNEL(near_color, 0) + (1.0f - near_weight) * CHANNEL(far_color, 0));
            mixed_color +=
                (unsigned char)(near_weight * CHANNEL(near_color, 8) + (1.0f - near_weight) * CHANNEL(far_color, 8))
                << 8;
            mixed_color +=
                (unsigned char)(near_weight * CHANNEL(near_color, 16) + (1.0f - near_weight) * CHANNEL(far_color, 16))
                << 16;
            mixed_color +=
                (unsigned char)(near_weight * CHANNEL(near_color, 24) + (1.0f - near_weight) * CHANNEL(far_color, 24))
                << 24;
            x2_cfeDrawLine(SCREEN_X(line[2].x, line[2].z), SCREEN_Y(line[2].y, line[2].z), SCREEN_X(line[3].x, line[3].z),
                        SCREEN_Y(line[3].y, line[3].z), mixed_color, mixed_color, 0xFFFFFF);
            near_weight += 0.1f;
        }
        tip.x = 0.0f;
        tip.y = 0.0f;
        tip.z = 70.0f;
        tip.w = 1.0f;
        x2_xglVectorMulMat(&tip, view, &tip);
        x2_cfeDrawLine(SCREEN_X(0.0f, tip.z), SCREEN_Y(0.0f, tip.z), SCREEN_X(tip.x, tip.z), SCREEN_Y(tip.y, tip.z),
                    0x80FFFFFF, 0x80FFFFFF, 0xFFFFFF);
    }
}

/* The axis cfeDrawDirectionGrid turns towards the direction vector (z); defined after the function. */
static const AlignedVector4 cfeDirectionGridForward;

/* Draws the orientation grid of a direction vector: a 7x7 grid of lines in
   front of the active camera, shaded from color0 to color1, and a 70-unit
   pointer, projected around the screen point (x + 60, y + 40). */
void x2_cfeDrawDirectionGrid(int x, int y, Vector4 *direction, float *color0, float *color1) {
    Matrix4 view;
    AlignedVector4 up = {0.0f, 1.0f, 0.0f, 1.0f};
    AlignedVector4 front = {0.0f, 0.0f, 1.0f, 1.0f};
    Matrix4 rotation;
    AlignedVector4 normal;
    float facing;
    XglCamera *camera;
    unsigned int near_color;
    unsigned int far_color;
    unsigned int mixed_color;
    float near_weight;
    float grid_pos;
    float distance;
    float screen;

    near_weight = 0.0f;
    facing = 0.0f;
    camera = x2_xglStudioSelectGetActiveCamera(0);
    distance = 300.0f;
    screen = 450.0f;
    near_color = 0;
    if (color0 != 0) {
        near_color = COLOR_BYTE(color0[0]) + (COLOR_BYTE(color0[1]) << 8) + (COLOR_BYTE(color0[2]) << 16) + 0x80000000;
    }
    far_color = near_color;
    if (color1 != 0) {
        far_color = COLOR_BYTE(color1[0]) + (COLOR_BYTE(color1[1]) << 8) + (COLOR_BYTE(color1[2]) << 16) + 0x80000000;
    }
    {
        AlignedVector4 axis = cfeDirectionGridForward;
        AlignedVector4 quaternion;
        AlignedVector4 line[4];
        AlignedVector4 tip;

        x2_xglVectorNormal(&normal, direction);
        normal.y = -normal.y;
        x2_XrgQuaternionFromVectors(&quaternion, &axis, &normal);
        x2_XrgQuaternionToMatrix(rotation, &quaternion);
        x2_xglMatrixStackUnit();
        x2_xglMatrixStackRotX(camera->travel.rotation.x);
        x2_xglMatrixStackRotY(-camera->travel.rotation.y);
        x2_xglMatrixStackMul(rotation);
        x2_xglMatrixStackSave(view);
        x2_xglVectorMulMat(&up, view, &up);
        x2_xglVectorInner(&facing, &up, &front);
        for (grid_pos = -60.0f; grid_pos <= 60.0f; grid_pos += 20.0f) {
            line[0].x = grid_pos;
            line[0].y = 0.0f;
            line[0].z = 60.0f;
            line[0].w = 1.0f;
            line[1].x = grid_pos;
            line[1].y = 0.0f;
            line[1].z = -60.0f;
            line[1].w = 1.0f;
            line[2].x = 60.0f;
            line[2].y = 0.0f;
            line[2].z = grid_pos;
            line[2].w = 1.0f;
            line[3].x = -60.0f;
            line[3].y = 0.0f;
            line[3].z = grid_pos;
            line[3].w = 1.0f;
            x2_xglVectorMulMat(&line[0], view, &line[0]);
            x2_xglVectorMulMat(&line[1], view, &line[1]);
            x2_xglVectorMulMat(&line[2], view, &line[2]);
            x2_xglVectorMulMat(&line[3], view, &line[3]);
            x2_cfeDrawLine(SCREEN_X(line[0].x, line[0].z), SCREEN_Y(line[0].y, line[0].z), SCREEN_X(line[1].x, line[1].z),
                        SCREEN_Y(line[1].y, line[1].z), near_color, far_color, 0xFFFFFF);
            mixed_color = 0;
            mixed_color +=
                (unsigned char)(near_weight * CHANNEL(near_color, 0) + (1.0f - near_weight) * CHANNEL(far_color, 0));
            mixed_color +=
                (unsigned char)(near_weight * CHANNEL(near_color, 8) + (1.0f - near_weight) * CHANNEL(far_color, 8))
                << 8;
            mixed_color +=
                (unsigned char)(near_weight * CHANNEL(near_color, 16) + (1.0f - near_weight) * CHANNEL(far_color, 16))
                << 16;
            mixed_color +=
                (unsigned char)(near_weight * CHANNEL(near_color, 24) + (1.0f - near_weight) * CHANNEL(far_color, 24))
                << 24;
            x2_cfeDrawLine(SCREEN_X(line[2].x, line[2].z), SCREEN_Y(line[2].y, line[2].z), SCREEN_X(line[3].x, line[3].z),
                        SCREEN_Y(line[3].y, line[3].z), mixed_color, mixed_color, 0xFFFFFF);
            near_weight += 0.1f;
        }
        tip.x = 0.0f;
        tip.y = 0.0f;
        tip.z = 70.0f;
        tip.w = 1.0f;
        x2_xglVectorMulMat(&tip, view, &tip);
        x2_cfeDrawLine(SCREEN_X(0.0f, tip.z), SCREEN_Y(0.0f, tip.z), SCREEN_X(tip.x, tip.z), SCREEN_Y(tip.y, tip.z),
                    0x80FFFFFF, 0x80FFFFFF, 0xFFFFFF);
    }
}

static const AlignedVector4 cfeDirectionGridForward = {0.0f, 0.0f, 1.0f, 1.0f};

/* One scratchpad quadword: written as a vector, read back as raw GS words. */
typedef union CfeMovieWord {
    Vector4 vector;
    int word[4];
    ScreenVector4 projected; /* what _CurRotTransPersClipScreen stores */
} CfeMovieWord;

/* The scratchpad work area of the movie quad: the screen points (x, y, z words and q), the corners in the world
 * and the texture coordinates (s, t, q). */
typedef struct CfeMovieScratch {
    CfeMovieWord screen[4]; /* +0x00 */
    CfeMovieWord world[4];  /* +0x40 */
    unsigned char unmodeled_80[0x20];
    CfeMovieWord stq[4]; /* +0xA0 */
} CfeMovieScratch;

#define CFE_MOVIE_SCRATCH ((CfeMovieScratch *)0x70000000)

/* The image upload: VIF DIRECT (the quadword count is or-ed in), GIF tag EOP in word 0 and FLG IMAGE in word 1. */
#define CFE_VIF_DIRECT 0x51000000
#define CFE_GIF_TAG_EOP 0x8000
#define CFE_GIF_TAG_IMAGE 0x08000000

/* The texture coordinates stay this far inside the frame edges. */
#define CFE_MOVIE_TOP 0.01f
#define CFE_MOVIE_BOTTOM_INSET 0.005f

/* Draws the movie frame of the entry on its quad: the corners are moved by the entry's translation, rotation
 * and scale and projected (nothing is drawn if a corner is clipped), the frame is uploaded into the texture page
 * and drawn as a textured strip whose alpha is the z of the entry's scale. */
void x2_cfeEntryDrawMovie(CfeMonitor *entry) {
    u32 upload[8];
    XglCamera *camera = x2_xglStudioSelectGetActiveCamera(0);
    void *frame;
    CfeMovieScratch *scratch = CFE_MOVIE_SCRATCH;

    if (entry->movie.bufferIndex) {
        frame = entry->movie.imageAddress[0];
    } else {
        frame = entry->movie.imageAddress[1];
    }
    x2_xglCurSetTranslate(&entry->evaluated[0].vector);
    x2_xglCurMulRotateZ(entry->evaluated[1].vector.z);
    x2_xglCurMulRotateY(entry->evaluated[1].vector.y);
    x2_xglCurMulRotateX(entry->evaluated[1].vector.x);
    x2_xglCurMulScaleXYZ(&entry->evaluated[2].vector.x);
    x2_xglCurApplyVector(&scratch->world[0].vector, &entry->corners[0]);
    x2_xglCurApplyVector(&scratch->world[1].vector, &entry->corners[1]);
    x2_xglCurApplyVector(&scratch->world[2].vector, &entry->corners[2]);
    x2_xglCurApplyVector(&scratch->world[3].vector, &entry->corners[3]);
    scratch->stq[0].vector.x = 0.0f;
    scratch->stq[0].vector.y = CFE_MOVIE_TOP;
    scratch->stq[0].vector.z = 1.0f;
    scratch->stq[1].vector.x = (float)entry->movie.width / x2_xglRoundUpPow2(entry->movie.width);
    scratch->stq[1].vector.y = CFE_MOVIE_TOP;
    scratch->stq[1].vector.z = 1.0f;
    scratch->stq[2].vector.x = 0.0f;
    scratch->stq[2].vector.y =
        (float)entry->movie.height / x2_xglRoundUpPow2(entry->movie.height) - CFE_MOVIE_BOTTOM_INSET;
    scratch->stq[2].vector.z = 1.0f;
    scratch->stq[3].vector.x = (float)entry->movie.width / x2_xglRoundUpPow2(entry->movie.width);
    scratch->stq[3].vector.y =
        (float)entry->movie.height / x2_xglRoundUpPow2(entry->movie.height) - CFE_MOVIE_BOTTOM_INSET;
    scratch->stq[3].vector.z = 1.0f;
    x2__CurMatrixSet(&camera->volume[0].viewMatrix);
    x2__CurSetViewScaleTrans(&camera->screen.screenScale, &camera->screen.screenOffset);
    if (x2__CurRotTransPersClipScreen(&scratch->screen[0].projected, &scratch->world[0].vector) != 0) {
        return;
    }
    if (x2__CurRotTransPersClipScreen(&scratch->screen[1].projected, &scratch->world[1].vector) != 0) {
        return;
    }
    if (x2__CurRotTransPersClipScreen(&scratch->screen[2].projected, &scratch->world[2].vector) != 0) {
        return;
    }
    if (x2__CurRotTransPersClipScreen(&scratch->screen[3].projected, &scratch->world[3].vector) != 0) {
        return;
    }
    x2_xglVectorScaleXYZ(&scratch->stq[0].vector, &scratch->stq[0].vector, scratch->screen[0].vector.w);
    x2_xglVectorScaleXYZ(&scratch->stq[1].vector, &scratch->stq[1].vector, scratch->screen[1].vector.w);
    x2_xglVectorScaleXYZ(&scratch->stq[2].vector, &scratch->stq[2].vector, scratch->screen[2].vector.w);
    x2_xglVectorScaleXYZ(&scratch->stq[3].vector, &scratch->stq[3].vector, scratch->screen[3].vector.w);
    upload[0] = 0;
    upload[1] = 0;
    upload[2] = 0;
    upload[3] = CFE_VIF_DIRECT | 1;
    upload[4] = CFE_GIF_TAG_EOP + entry->movie.width * entry->movie.height / 4;
    upload[5] = CFE_GIF_TAG_IMAGE;
    upload[6] = 0;
    upload[7] = 0;
    x2_nmlPacketGsInit();
    x2_packet_gs_entry64(GS_TEXFLUSH, 0);
    x2_packet_gs_entry64(GS_BITBLTBUF, GS_SET_BITBLTBUF(0, x2_xglPsmBufferWidthEven(entry->movie.width, 0), 0,
                                                     x2_sRender.vram.texture_base << 5,
                                                     x2_xglPsmBufferWidthEven(entry->movie.width, 0), 0));
    x2_packet_gs_entry64(GS_TRXPOS, 0);
    x2_packet_gs_entry64(GS_TRXREG, GS_SET_TRXREG(entry->movie.width, entry->movie.height));
    x2_packet_gs_entry64(GS_TRXDIR, 0);
    x2_xglDirectQueueDefer(0, 4);
    x2_nmlModelDirectSendFlagged(4, upload, 2, 0);
    x2_nmlModelDirectSendFull(5, frame, entry->movie.width * entry->movie.height / 4, 0,
                           CFE_VIF_DIRECT | entry->movie.width * entry->movie.height / 4);
    x2_nmlPacketGsInit();
    x2_packet_gs_entry64(GS_TEXFLUSH, 0);
    x2_packet_gs_entry64(GS_TEST_1, GS_SET_TEST(0, 0, 0, 0, 0, 0, 1, 2));
    x2_packet_gs_entry64(GS_CLAMP_1, 0);
    x2_packet_gs_entry64(GS_ALPHA_1, GS_SET_ALPHA(0, 1, 0, 1, 0));
    x2_packet_gs_entry64(GS_TEX1_1, GS_SET_TEX1(0, 0, 1, 1, 0, 0, 0));
    x2_packet_gs_entry64(GS_TEX0_1,
                      GS_SET_TEX0(x2_sRender.vram.texture_base << 5, x2_xglPsmBufferWidthEven(entry->movie.width, 0), 0,
                                  x2_xglRoundUpLog2(entry->movie.width), x2_xglRoundUpLog2(entry->movie.height), 1, 0, 0, 0,
                                  0, 0, 1));
    x2_packet_gs_entry64(GS_PRIM, GS_SET_PRIM(4, 1, 1, 0, 1, 0, 0, 0, 0));
    x2_packet_gs_entry64(GS_RGBAQ, GS_SET_RGBAQ(0x80, 0x80, 0x80, (int)(entry->evaluated[2].vector.z * 128.0f),
                                             scratch->stq[0].word[2]));
    x2_packet_gs_entry64(GS_ST, scratch->stq[0].word[0] | (u64)scratch->stq[0].word[1] << 32);
    x2_packet_gs_entry64(GS_XYZF2,
                      GS_SET_XYZ(scratch->screen[0].word[0], scratch->screen[0].word[1], scratch->screen[0].word[2]));
    x2_packet_gs_entry64(GS_RGBAQ, GS_SET_RGBAQ(0x80, 0x80, 0x80, (int)(entry->evaluated[2].vector.z * 128.0f),
                                             scratch->stq[1].word[2]));
    x2_packet_gs_entry64(GS_ST, scratch->stq[1].word[0] | (u64)scratch->stq[1].word[1] << 32);
    x2_packet_gs_entry64(GS_XYZF2,
                      GS_SET_XYZ(scratch->screen[1].word[0], scratch->screen[1].word[1], scratch->screen[1].word[2]));
    x2_packet_gs_entry64(GS_RGBAQ, GS_SET_RGBAQ(0x80, 0x80, 0x80, (int)(entry->evaluated[2].vector.z * 128.0f),
                                             scratch->stq[2].word[2]));
    x2_packet_gs_entry64(GS_ST, scratch->stq[2].word[0] | (u64)scratch->stq[2].word[1] << 32);
    x2_packet_gs_entry64(GS_XYZF2,
                      GS_SET_XYZ(scratch->screen[2].word[0], scratch->screen[2].word[1], scratch->screen[2].word[2]));
    x2_packet_gs_entry64(GS_RGBAQ, GS_SET_RGBAQ(0x80, 0x80, 0x80, (int)(entry->evaluated[2].vector.z * 128.0f),
                                             scratch->stq[3].word[2]));
    x2_packet_gs_entry64(GS_ST, scratch->stq[3].word[0] | (u64)scratch->stq[3].word[1] << 32);
    x2_packet_gs_entry64(GS_XYZF2,
                      GS_SET_XYZ(scratch->screen[3].word[0], scratch->screen[3].word[1], scratch->screen[3].word[2]));
    x2_xglDirectQueueDefer(0, 4);
}

/* Below this size an entry's scale counts as zero and the entry is skipped. */
#define CFE_ENTRY_MIN_SCALE 0.05f

/* Updates the entries: rewinds the movie of each entry with a result, then plays (unless
 * `noPlay`) and draws every entry whose scale is not zero. */
void x2_cfeEntryTableUpdate(int noPlay) {
    int i;

    if (x2_cfeEvalEntryCount != 0) {
        for (i = 0; i < x2_cfeEvalEntryCount; i++) {
            if (x2_cfeMonitors[i].rewind != 0) {
                x2_xglMovieRewind(&x2_cfeMonitors[i].movie);
            }
            if (__builtin_fabsf(x2_cfeMonitors[i].evaluated[2].vector.x) < CFE_ENTRY_MIN_SCALE ||
                __builtin_fabsf(x2_cfeMonitors[i].evaluated[2].vector.y) < CFE_ENTRY_MIN_SCALE ||
                __builtin_fabsf(x2_cfeMonitors[i].evaluated[2].vector.z) < CFE_ENTRY_MIN_SCALE) {
                continue;
            }
            if (noPlay == 0) {
                x2_xglMoviePlay(&x2_cfeMonitors[i].movie);
            }
            x2_cfeEntryDrawMovie(&x2_cfeMonitors[i]);
        }
    }
}

/* Data of the original .data section, in address order. */
f32 x2_cfeShakeSigns[4] = {-1.0f, 1.0f, 0.0f, 0.0f}; /* 0x6318B0, 16 bytes; cfeActors follows at 0x6318C0 */
CfeActor x2_cfeActors[64] = {0};                     /* 0x6318C0, 0x6C00 = 64 * 0x1B0; inner: 0x6319xx, 0x631A64 */
CfeStudioView x2_cfeCamera = {0};                    /* 0x6384C0, 0x70 */
CfeEffect x2_cfeEffects[64] = {0};                   /* 0x638530, 0x2000 = 64 * 0x80; inner: 0x63857C, 0x638xxx */
CfeLight x2_cfeLights[4] = {0};                      /* 0x63A530, 0x100; inner: 0x63A54C */
XglLightSet x2_cfeLightSet = {0};                    /* 0x63A630, 0x180 */
CfeMap x2_cfeMaps[4] = {0};                          /* 0x63A7B0, 0x300 = 4 * 0xC0; inner: 0x63A7BC, 0x63A814, 0x63A868 */
CfeMonitor x2_cfeMonitors[16] = {0};                 /* 0x63AAB0, 0x2300 = 16 * 0x230; inner: 0x63ACB4 */
CfeFog x2_cfeFog = {0};                              /* 0x63CDB0, 0x50; inner: 0x63CDE0 (source[0]) */
CfeScreenEffect x2_cfeScreenEffects[3] = {0};        /* 0x63CE00, 0x48 = 3 * 0x18; inner: 0x63CE0C */
CfeSndRecord x2_cfeSndRecords[1] = {0}; /* 0x63CE48, 0x50; inner: 0x63CE90. Only one element: cfe.ldSnd does not check the
                                        count, so later records overrun it */
