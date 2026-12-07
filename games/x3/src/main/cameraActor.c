#include "common.h"
#include "shared.h"
#include "main/cameraActor.h"
#include "main/equipSkill.h"
#include "main/xgl_2.h"

extern f32 x3_gSkillBoardPageY[];
extern f32 x3_gSkillBoardRowOffset[];

/* 3D position of a cell of the skill board: x = row * 4, y from the page table gSkillBoardPageY (page & 3) minus or
 * plus gSkillBoardRowOffset[row] for pages 2 and 3, and 2 lower in row 0; z = 0, w = 1. */
void x3_skillBoardCellPosition(Vector4 *position, int page, int row) {
    position->x = (f32)row * 4.0f;
    position->y = x3_gSkillBoardPageY[page & 3];
    position->z = 0.0f;
    position->w = 1.0f;
    if (page == 2) {
        position->y = position->y - x3_gSkillBoardRowOffset[row];
    } else if (page == 3) {
        position->y = position->y + x3_gSkillBoardRowOffset[row];
    }
    if (row == 0) {
        position->y -= 2.0f;
    }
}

/* Clears the first stepped value of the actor (CameraActor.steppedValues[0], at offset 0x54), the fade of the skill
 * board, to 0. */
void x3_skillBoardFadeClear(CameraActor *actor) {
    x3_setSteppedValue(&actor->steppedValues[0], 0, 0);
}

/* Attaches the skill board camera to a cell (page and row): resets its stepped values, stores character, page and row
 * (page and row go to 0 when skillBoardRowVisible rejects them), then sets studio camera 1 to the position of the cell
 * and copies the camera pose into the actor. */
void x3_skillBoardCameraAttach(CameraActor *actor, s32 character, s32 page, s32 row) {
    Vector4 target;
    XglCamera *camera;

    x3_setSteppedValue(&actor->steppedValues[0], 0, 0);
    x3_setSteppedValue(&actor->steppedValues[1], 0x1000, 0x1000);
    actor->character = character;
    actor->page = page;
    actor->row = row;
    actor->nodeListHidden = 0;
    actor->cursorLit = 1;
    if (x3_skillBoardRowVisible(character, page, row) == 0) {
        actor->page = 0;
        actor->row = 0;
    }
    /* Port: the studio camera is reached through its own members (state, travel position, rotation and field of view)
     * in place of the original's view of fixed offsets. */
    camera = x3_xglStudioGetCamera2(1);
    camera->cameraState = 4;
    x3_skillBoardCellPosition(&target, page, row);
    camera->travel.position.x = target.x;
    camera->travel.position.y = target.y - 1.0f;
    camera->travel.position.z = 16.0f;
    camera->travel.rotation.z = 0.0f;
    camera->travel.rotation.y = 0.0f;
    camera->travel.rotation.x = 0.0f;
    camera->travel.fov = 0.69813174f;
    actor->position.vector = camera->travel.position;
    actor->previousPosition = actor->position;
    actor->rotation.vector = camera->travel.rotation;
    actor->previousRotation = actor->rotation;
    camera->active = 1;
}

f32 x3_gSkillBoardPageY[4] = {2.0f, -2.0f, 6.0f, -6.0f};
f32 x3_gSkillBoardRowOffset[8] = {0.0f, 1.5f, 0.5f, 0.0f, 0.0f, 0.5f, 1.5f, 0.0f};
signed char x3_gCaptionIconCells[8] = {0, 13, 12, 14, 15, 0, 0, 0};
CellColourRow x3_gCellColourRows[3] = {
    {{0x5D317Fu, 0x7F285Du, 0x7B504Au, 0x7B504Au}, 0x717F2Fu},
    {{0x6E587Fu, 0x7F4E6Cu, 0x7B504Au, 0x7B504Au}, 0x717F2Fu},
    {{0x65437Fu, 0x7F3562u, 0x7B504Au, 0x7B504Au}, 0x767F4Cu},
};
