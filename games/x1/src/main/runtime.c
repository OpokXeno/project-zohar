#include "common.h"
#include "shared.h"
#include "main/runtime.h"
#include "main/find_native_method.h"
#include "main/init_vm.h"
#include "main/party.h"
#include "main/Undulate.h"
#include "main/act_2.h"
#include "act_1.h"
#include "main/data.h"
#include "main/disp_on.h"
#include "main/exm_2.h"
#include "main/face_point.h"
#include "main/fx_screen_mask.h"
#include "main/game.h"
#include "main/game_defocus.h"
#include "x1_original_defect.h"
#include "zohar/zlog.h"
#include "main/game_movie.h"
#include "main/jthread.h"
#include "main/look_at_player.h"
#include "main/map_1.h"
#include "main/menu_shop.h"
#include "main/near_dir.h"
#include "main/nml_model_set.h"
#include "main/res_get_path.h"
#include "main/tya.h"
#include "main/vibration.h"
#include "main/xgl_flags.h"
#include "main/xgl_light.h"
#include "main/xgl_pad.h"
#include "main/xgl_sound.h"
#include "main/xgl_thread.h"
#include "x1_script_mem.h"
#include "main/game_loop_state.h"

#define RUNTIME_UMN_BOX_OFFSET 0x1025C

#define RUNTIME_UMN_BOX_SLOTS 128


/* GameLoopState.shoot_control (Runtime.setShoot*) */
#define RUNTIME_SHOOT_ENABLED 0x01
#define RUNTIME_SHOOT_HEIGHT_CHECK 0x02
#define RUNTIME_SHOOT_ID_CHECK 0x04
#define RUNTIME_SHOOT_UWA_CHECK 0x08

/* The thread blocks until the native call ends its script (see JThread.flags). */
#define RUNTIME_THREAD_BLOCK_FLAGS (JTHREAD_FLAG_DONE | JTHREAD_FLAG_WAITING)

/* Runtime.jump destination: bit 16 keeps the playing sound sequences; bits 16..19 are flags masked off the event id. */
#define RUNTIME_JUMP_KEEP_SEQUENCES 0x10000
#define RUNTIME_JUMP_FLAGS_MASK 0xF0000
#define RUNTIME_JUMP_EVENT_BASE 0x10000000
#define RUNTIME_SEQUENCE_COUNT 8
#define RUNTIME_SEQUENCE_FADE_OUT 1000

/* Runtime.getPartyData/setPartyData selector: bits 24..31 pick the access width. */
#define RUNTIME_PARTY_WIDTH_BYTE 0
#define RUNTIME_PARTY_WIDTH_HALFWORD 1
#define RUNTIME_PARTY_WIDTH_WORD 2
#define RUNTIME_PARTY_WIDTH_DOUBLEWORD 3
#define RUNTIME_PARTY_SELECTOR_IN_USE_ID 0x0100002C /* halfword at +0x2C: the player's in-use id */

/* Runtime.mailFlag: mail[0] bits. */
#define RUNTIME_MAIL_RECEIVED 0x01
#define RUNTIME_MAIL_READ 0x02
#define RUNTIME_MAIL_RECEIVED_SE 36 /* sound effect when a mail arrives */
#define RUNTIME_MAIL_RECEIVED_VIBRATION 30

#define RUNTIME_MENU_LOCK_FRAMES 62
#define RUNTIME_DEFOCUS_PARAM_STRIDE 17
#define RUNTIME_ID_LIGHT_COUNT 16 /* x1_GameIdLight slots */
#define RUNTIME_DEFOCUS_LAYER_COUNT 16
#define RUNTIME_NAME_SIZE 64        /* longest method or capture name a native takes */
#define RUNTIME_MOVIE_NAME_SIZE 40 /* longest movie file name of Runtime.mpeg2 */


/* The deferred script jump scriptReset_jump below executes once scheduled. */
typedef struct {
    int destination;
    int argument;
} DeferredJumpCall;

extern StudioLight x1_GameIdLight[];

/* Original storage of this TU without a C reader; typed from its original bytes. */
extern void *x1_tiSymbol[12];

extern const char *x1_tiAlgName[6];
extern const char x1_JTHREADAlgDefaultName[24];
extern const char x1_JTHREADAlgChrName[16];
extern const char x1_JTHREADAlgSceneName[24];
extern const char x1_JTHREADAlgSystemName[24];
extern const char x1_JTHREADAlgUnitName[24];
extern const char x1_JTHREADAlgStageName[24];

extern void x1_Java_xeno_vm_System_arraycopy__Ljava_lang_Object_ILjava_lang_Object_II();
extern void x1_Java_xeno_vm_System_sleep__I();
extern void x1_Java_xeno_vm_System_println__Ljava_lang_String_();
extern void x1_Java_xeno_vm_System_waitFor__Ljava_lang_Object_();
extern void x1_Java_xeno_vm_System_methodSignal__I();
extern void x1_Java_xeno_vm_Thread_create__();
extern void x1_Java_xeno_vm_Thread_setTarget__Ljava_lang_Object_Ljava_lang_String_();
extern void x1_Java_xeno_vm_Thread_start__();
extern void x1_Java_xeno_vm_Thread_stop__();
extern void x1_Java_xeno_vm_Math_random__();
extern void x1_Java_xeno_vm_Math_atan2__FF();
extern void x1_Java_xeno_vm_Math_cos__F();
extern void x1_Java_xeno_vm_Math_sin__F();
extern void x1_Java_xeno_util_Spline_create__();
extern void x1_Java_xeno_util_Spline_setCtrlVertex__aFIII();
extern void x1_Java_xeno_util_Spline_getValue__I();
extern void x1_Java_xeno_util_Format_floatToIntBits__F();
extern void x1_Java_xeno_util_Format_intBitsToFloat__I();
extern void x1_Java_xeno_util_Format_toInt__Ljava_lang_String_();
extern void x1_Java_xeno_util_Format_toString__C();
extern void x1_Java_xeno_util_Format_toString__F();
extern void x1_Java_xeno_util_Format_toString__I();
extern void x1_Java_xeno_util_Format_toString__Z();
extern void x1_Java_xeno_util_Input_create__I();
extern void x1_Java_xeno_util_Input_getButton__();
extern void x1_Java_xeno_util_Input_getEdge__();
extern void x1_Java_xeno_util_Input_getRepeat__();
extern void x1_Java_xeno_util_Layout_set__Ljava_lang_Object_I();
extern void x1_Java_xeno_util_Layout_getManager__I();
extern void x1_Java_xeno_util_Runtime_execBattle__II();
extern void x1_Java_xeno_util_Runtime_getFlags__II();
extern void x1_Java_xeno_util_Runtime_setFlags__III();
extern void x1_Java_xeno_util_Runtime_setLocation__III();
extern void x1_Java_xeno_util_Runtime_getLocation__();
extern void x1_Java_xeno_util_Runtime_setRegister__II();
extern void x1_Java_xeno_util_Runtime_getRegister__I();
extern void x1_Java_xeno_util_Runtime_getEntrance__();
extern void x1_Java_xeno_util_Runtime_setPlayerControl__Z();
extern void x1_Java_xeno_util_Runtime_setPlayerMoveParam__FFF();
extern void x1_Java_xeno_util_Runtime_disable__I();
extern void x1_Java_xeno_util_Runtime_enable__I();
extern void x1_Java_xeno_util_Runtime_getGameState__();
extern void x1_Java_xeno_util_Runtime_CaptureEnd__();
extern void x1_Java_xeno_util_Runtime_CaptureStart__Ljava_lang_String_I();
extern void x1_Java_xeno_util_Runtime_jumpEvent__I();
extern void x1_Java_xeno_util_Runtime_setDefocusQuick__IIII();
extern void x1_Java_xeno_util_Runtime_setDefocus__IIaI();
extern void x1_Java_xeno_util_Runtime_setDefocusParam__III();
extern void x1_Java_xeno_util_Runtime_setEventTimer__Ljava_lang_String_I();
extern void x1_Java_xeno_util_Runtime_setMap__II();
extern void x1_Java_xeno_util_Runtime_setShootFlag__Z();
extern void x1_Java_xeno_util_Runtime_setShootHeightCheck__Z();
extern void x1_Java_xeno_util_Runtime_setShootIDCheck__Z();
extern void x1_Java_xeno_util_Runtime_setShootUwaCheck__Z();
extern void x1_Java_xeno_util_Runtime_setShootRange__F();
extern void x1_Java_xeno_util_Runtime_addItem__II();
extern void x1_Java_xeno_util_Runtime_addItemWin__II();
extern void x1_Java_xeno_util_Runtime_removeItem__II();
extern void x1_Java_xeno_util_Runtime_checkItem__II();
extern void x1_Java_xeno_util_Runtime_getItemName__II();
extern void x1_Java_xeno_util_Runtime_addGold__I();
extern void x1_Java_xeno_util_Runtime_removeGold__I();
extern void x1_Java_xeno_util_Runtime_checkGold__();
extern void x1_Java_xeno_util_Runtime_progressEffect__I();
extern void x1_Java_xeno_util_Runtime_enterShop__I();
extern void x1_Java_xeno_util_Runtime_getLeader__();
extern void x1_Java_xeno_util_Runtime_getPartyData__I();
extern void x1_Java_xeno_util_Runtime_setPartyData__II();
extern void x1_Java_xeno_util_Runtime_setFriend__I();
extern void x1_Java_xeno_util_Runtime_resetFriend__I();
extern void x1_Java_xeno_util_Runtime_checkFriend__I();
extern void x1_Java_xeno_util_Runtime_setLockParty__I();
extern void x1_Java_xeno_util_Runtime_resetLockParty__I();
extern void x1_Java_xeno_util_Runtime_checkLockParty__I();
extern void x1_Java_xeno_util_Runtime_setOutFriend__I();
extern void x1_Java_xeno_util_Runtime_resetOutFriend__I();
extern void x1_Java_xeno_util_Runtime_checkOutFriend__I();
extern void x1_Java_xeno_util_Runtime_setTakeAgws__I();
extern void x1_Java_xeno_util_Runtime_resetTakeAgws__I();
extern void x1_Java_xeno_util_Runtime_checkTakeAgws__I();
extern void x1_Java_xeno_util_Runtime_battleChangeParty__I();
extern void x1_Java_xeno_util_Runtime_setIdLightCol__IIFFF();
extern void x1_Java_xeno_util_Runtime_setIdLightDir__IIFFF();
extern void x1_Java_xeno_util_Runtime_setIdLightVec__IIFFF();
extern void x1_Java_xeno_util_Runtime_setWindParam__IFFFF();
extern void x1_Java_xeno_util_Runtime_mpeg2__Ljava_lang_String_();
extern void x1_Java_xeno_util_Runtime_mpeg2AfterCrossFade__I();
extern void x1_Java_xeno_util_Runtime_mailFlag__I();
extern void x1_Java_xeno_util_Runtime_mailExec__I();
extern void x1_Java_xeno_util_Runtime_minigameExec__I();
extern void x1_Java_xeno_util_Runtime_setMenuLock__();
extern void x1_Java_xeno_util_Runtime_evsSetRetPoint__();
extern void x1_Java_xeno_util_Runtime_evsExit__();
extern void x1_Java_xeno_util_Runtime_etherTecSet__I();
extern void x1_Java_xeno_util_Runtime_charAllRecovery__();
extern void x1_Java_xeno_util_Runtime_AGWSAllRecovery__();
extern void x1_Java_xeno_util_Window_getSignal__();
extern void x1_Java_xeno_util_Window_signal__I();
extern void x1_Java_xeno_util_Window_clear__();
extern void x1_Java_xeno_util_Window_close__();
extern void x1_Java_xeno_util_Window_waitkey__I();
extern void x1_Java_xeno_util_Window_wait__I();
extern void x1_Java_xeno_util_Window_create__I();
extern void x1_Java_xeno_util_Window_setSize__II();
extern void x1_Java_xeno_util_Window_setLocation__II();
extern void x1_Java_xeno_util_Window_print__Ljava_lang_String_();
extern void x1_Java_xeno_util_Window_print__aLjava_lang_String_I();
extern void x1_Java_xeno_util_Window_setName__Ljava_lang_String_();
extern void x1_Java_xeno_util_Window_closeWaitKey__();
extern void x1_Java_xeno_util_Menu_addQuery__Ljava_lang_String_();
extern void x1_Java_xeno_util_Menu_addQuery__aLjava_lang_String_I();
extern void x1_Java_xeno_util_Menu_addItem__Ljava_lang_String_();
extern void x1_Java_xeno_util_Menu_create__();
extern void x1_Java_xeno_util_Menu_getSelected__();
extern void x1_Java_xeno_util_Menu_setLocation__II();
extern void x1_Java_xeno_util_Menu_setVisible__Z();
extern void x1_Java_xeno_util_Menu_setCursor__I();
extern void x1_Java_xeno_util_Toolkit_getPeer__Ljava_lang_Object_();
extern void x1_Java_xeno_util_Toolkit_call__Ljava_lang_Object_Ljava_lang_String_();
extern void x1_Java_xeno_util_Toolkit_loadResource__Ljava_lang_Object_I();
extern void x1_Java_xeno_util_Toolkit_loadResource__Ljava_lang_String_();
extern void x1_Java_xeno_util_Toolkit_loadResource__Ljava_lang_Object_Ljava_lang_Object_I();
extern void x1_Java_xeno_util_Toolkit_loadResource__Ljava_lang_Object_II();
extern void x1_Java_xeno_util_Toolkit_peerSetGroup__II();
extern void x1_Java_xeno_Sound_sequencePlay__I();
extern void x1_Java_xeno_Sound_sequencePlay__II();
extern void x1_Java_xeno_Sound_sequenceStop__I();
extern void x1_Java_xeno_Sound_sequenceStop__II();
extern void x1_Java_xeno_Sound_effectPlay__III();
extern void x1_Java_xeno_Sound_effectStop__I();
extern void x1_Java_xeno_Sound_streamPlay__IIII();
extern void x1_Java_xeno_Movie_init__I();
extern void x1_Java_xeno_Movie_start__I();
extern void x1_Java_xeno_Movie_stop__();
extern void x1_Java_xeno_Movie_update__();
extern void x1_Java_xeno_PlayControl_create__();
extern void x1_Java_xeno_PlayControl_getSignal__();
extern void x1_Java_xeno_PlayControl_signal__I();
extern void x1_Java_xeno_PlayControl_init__II();
extern void x1_Java_xeno_PlayControl_init__IIIIF();
extern void x1_Java_xeno_PlayControl_loadCamera__Ljava_lang_Object_();
extern void x1_Java_xeno_PlayControl_loadTimeChart__Ljava_lang_Object_();
extern void x1_Java_xeno_PlayControl_start__();
extern void x1_Java_xeno_PlayControl_stop__();
extern void x1_Java_xeno_PlayControl_setObserver__IILjava_lang_Object_Ljava_lang_String_();
extern void x1_Java_xeno_PlayControl_setObserver__ILjava_lang_String_Ljava_lang_Object_Ljava_lang_String_();
extern void x1_Java_xeno_PlayControl_getParams__();
extern void x1_Java_xeno_Effect_call__I();
extern void x1_Java_xeno_Effect_disp__Z();
extern void x1_Java_xeno_Effect_setScale__FFF();
extern void x1_Java_xeno_Effect_getScale__();
extern void x1_Java_xeno_Effect_getTranslate__();
extern void x1_Java_xeno_Effect_setTranslate__();
extern void x1_Java_xeno_Effect_getRotate__();
extern void x1_Java_xeno_Effect_setRotate__();
extern void x1_Java_xeno_Effect_setCaster__Lxeno_Chr_();
extern void x1_Java_xeno_Effect_setTarget__Lxeno_Chr_();
extern void x1_Java_xeno_Effect_setCaster__Lxeno_Unit_();
extern void x1_Java_xeno_Effect_setTarget__Lxeno_Unit_();
extern void x1_Java_xeno_Effect_setTransOffset__FFF();
extern void x1_Java_xeno_Effect_getForceLoop__();
extern void x1_Java_xeno_Effect_setForceLoop__Z();
extern void x1_Java_xeno_Effect_getClip__();
extern void x1_Java_xeno_Effect_setClip__Z();
extern void x1_Java_xeno_Effect_clearEffect__();
extern void x1_Java_xeno_Effect_setMotion__Z();
extern void x1_Java_xeno_Effect_noAttach__Z();
extern void x1_Java_xeno_Camera_getRotateX__();
extern void x1_Java_xeno_Camera_getRotateY__();
extern void x1_Java_xeno_Camera_getRotateZ__();
extern void x1_Java_xeno_Camera_getTranslateX__();
extern void x1_Java_xeno_Camera_getTranslateY__();
extern void x1_Java_xeno_Camera_getTranslateZ__();
extern void x1_Java_xeno_Camera_fovSPL__aFI();
extern void x1_Java_xeno_Camera_change__();
extern void x1_Java_xeno_Camera_rotateSPL__aFI();
extern void x1_Java_xeno_Camera_rotateSPL__aFIII();
extern void x1_Java_xeno_Camera_setActive__Z();
extern void x1_Java_xeno_Camera_create__I();
extern void x1_Java_xeno_Camera_transCNS__Ljava_lang_Object_FFF();
extern void x1_Java_xeno_Camera_transSPL__aFI();
extern void x1_Java_xeno_Camera_transSPL__aFIII();
extern void x1_Java_xeno_Camera_viewCNS__Ljava_lang_Object_FFF();
extern void x1_Java_xeno_Camera_viewSPL__aFI();
extern void x1_Java_xeno_Camera_viewSPL__aFIII();
extern void x1_Java_xeno_Camera_rollSPL__aFI();
extern void x1_Java_xeno_Camera_setRotate__FFF();
extern void x1_Java_xeno_Camera_setRoll__F();
extern void x1_Java_xeno_Camera_setTranslate__FFF();
extern void x1_Java_xeno_Camera_setFov__F();
extern void x1_Java_xeno_Camera_getFov__();
extern void x1_Java_xeno_Camera_setView__FFF();
extern void x1_Java_xeno_Camera_start__ILjava_lang_Object_();
extern void x1_Java_xeno_Camera_setCFAngle__IFFFF();
extern void x1_Java_xeno_Camera_setCFAnglePers__IFFFFF();
extern void x1_Java_xeno_Camera_setCFHokan__IFF();
extern void x1_Java_xeno_Camera_setCFLock__IIFFF();
extern void x1_Java_xeno_Camera_setCFOffset__IFFFIFIF();
extern void x1_Java_xeno_Camera_setMode__I();
extern void x1_Java_xeno_Camera_getMode__();
extern void x1_Java_xeno_Camera_setCFPedestal__IFFFFFFFF();
extern void x1_Java_xeno_Camera_setCFPedestalHokan__II();
extern void x1_Java_xeno_Camera_changeID__III();
extern void x1_Java_xeno_Camera_setFog__IFFFFIIII();
extern void x1_Java_xeno_Camera_resetFog__I();
extern void x1_Java_xeno_Camera_setClipRange__FF();
extern void x1_Java_xeno_Light_setColor__FFF();
extern void x1_Java_xeno_Light_setDirection__FFF();
extern void x1_Java_xeno_Light_setDirection2__FFF();
extern void x1_Java_xeno_Light_setGlobalPointLightCol__IFFF();
extern void x1_Java_xeno_Light_setGlobalPointLightPos__IFFF();
extern void x1_Java_xeno_Light_setGlobalPointLightReset__();
extern void x1_Java_xeno_Chr_getPlayer__();
extern void x1_Java_xeno_Chr_setPlayer__();
extern void x1_Java_xeno_Chr_move__IFFZ();
extern void x1_Java_xeno_Chr_move__FFFZ();
extern void x1_Java_xeno_Chr_move__ILjava_lang_Object_Z();
extern void x1_Java_xeno_Chr_move__Ljava_lang_Object_FZ();
extern void x1_Java_xeno_Chr_move__Lxeno_util_Spline_IZ();
extern void x1_Java_xeno_Chr_rotate__Lxeno_util_Spline_IZ();
extern void x1_Java_xeno_Chr_rotX__FFZ();
extern void x1_Java_xeno_Chr_rotX__IFZ();
extern void x1_Java_xeno_Chr_rotX__ILjava_lang_Object_Z();
extern void x1_Java_xeno_Chr_rotX__Ljava_lang_Object_FZ();
extern void x1_Java_xeno_Chr_rotY__FFZ();
extern void x1_Java_xeno_Chr_rotY__IFZ();
extern void x1_Java_xeno_Chr_rotY__ILjava_lang_Object_Z();
extern void x1_Java_xeno_Chr_rotY__Ljava_lang_Object_FZ();
extern void x1_Java_xeno_Chr_rotZ__FFZ();
extern void x1_Java_xeno_Chr_rotZ__IFZ();
extern void x1_Java_xeno_Chr_rotZ__ILjava_lang_Object_Z();
extern void x1_Java_xeno_Chr_rotZ__Ljava_lang_Object_FZ();
extern void x1_Java_xeno_Chr_start__ILjava_lang_Object_();
extern void x1_Java_xeno_Chr_stop__();
extern void x1_Java_xeno_Chr_mtn__IIIIIFZ();
extern void x1_Java_xeno_Chr_mtn__IIFZ();
extern void x1_Java_xeno_Chr_signal__I();
extern void x1_Java_xeno_Chr_getSignal__();
extern void x1_Java_xeno_Chr_setRotate__();
extern void x1_Java_xeno_Chr_setTranslate__();
extern void x1_Java_xeno_Chr_getRotate__();
extern void x1_Java_xeno_Chr_getTranslate__();
extern void x1_Java_xeno_Chr_setVisible__Z();
extern void x1_Java_xeno_Chr_setVisible__IZ();
extern void x1_Java_xeno_Chr_setCollision__Z();
extern void x1_Java_xeno_Chr_setHand__I();
extern void x1_Java_xeno_Chr_setArgs__III();
extern void x1_Java_xeno_Chr_getArgs__II();
extern void x1_Java_xeno_Chr_setArgs__ILjava_lang_Object_I();
extern void x1_Java_xeno_Chr_getSerial__();
extern void x1_Java_xeno_Chr_getState__();
extern void x1_Java_xeno_Chr_mtnGetRoot__ILxeno_util_Vector4f_();
extern void x1_Java_xeno_Chr_setScale__FFF();
extern void x1_Java_xeno_Chr_getScale__();
extern void x1_Java_xeno_Chr_scale__Lxeno_util_Spline_IZ();
extern void x1_Java_xeno_Chr_sclX__FFZ();
extern void x1_Java_xeno_Chr_sclX__IFZ();
extern void x1_Java_xeno_Chr_sclY__FFZ();
extern void x1_Java_xeno_Chr_sclY__IFZ();
extern void x1_Java_xeno_Chr_sclZ__FFZ();
extern void x1_Java_xeno_Chr_sclZ__IFZ();
extern void x1_Java_xeno_Chr_rotCNS__ILjava_lang_Object_();
extern void x1_Java_xeno_Chr_rotCNS__IFFF();
extern void x1_Java_xeno_Chr_setRotCNSParam__IFFFFF();
extern void x1_Java_xeno_Chr_relax__II();
extern void x1_Java_xeno_Chr_getFlags__();
extern void x1_Java_xeno_Chr_setFlags__I();
extern void x1_Java_xeno_Chr_setEdgeFall__I();
extern void x1_Java_xeno_Chr_setShadow__II();
extern void x1_Java_xeno_Chr_setShadow__aB();
extern void x1_Java_xeno_Chr_setID__I();
extern void x1_Java_xeno_Chr_setElevatorMode__I();
extern void x1_Java_xeno_Chr_setParent__Lxeno_Chr_III();
extern void x1_Java_xeno_Chr_setMotionFlags__IZ();
extern void x1_Java_xeno_Chr_setFilter__I();
extern void x1_Java_xeno_Chr_setFilterParam__aF();
extern void x1_Java_xeno_Chr_setClip__I();
extern void x1_Java_xeno_Chr_setSymmetryY__I();
extern void x1_Java_xeno_Chr_setSortOffset__F();
extern void x1_Java_xeno_Chr_setPointLightCol__IFFF();
extern void x1_Java_xeno_Chr_setPointLightPos__IFFF();
extern void x1_Java_xeno_Chr_setPointLightReset__();
extern void x1_Java_xeno_Chr_talkto__Ljava_lang_String_();
extern void x1_Java_xeno_Chr_touchto__Ljava_lang_String_();
extern void x1_Java_xeno_Chr_childGetPeer__II();
extern void x1_Java_xeno_Chr_setPeer__Ljava_lang_Object_();
extern void x1_Java_xeno_Chr_dispRadar__Z();
extern void x1_Java_xeno_Chr_look_camera__();
extern void x1_Java_xeno_Chr_look_char__Ljava_lang_Object_();
extern void x1_Java_xeno_Chr_look_unit__Ljava_lang_Object_();
extern void x1_Java_xeno_Chr_look_default__();
extern void x1_Java_xeno_Chr_look_point__FFF();
extern void x1_Java_xeno_Chr_look_eye_set__FF();
extern void x1_Java_xeno_Chr_look_eye_control__I();
extern void x1_Java_xeno_Chr_look_speed__F();
extern void x1_Java_xeno_Chr_look_eye_speed__F();
extern void x1_Java_xeno_Chr_renderCommand__I();
extern void x1_Java_xeno_Chr_shadow_clip_scale__F();
extern void x1_Java_xeno_Chr_shadow_map_id__I();
extern void x1_Java_xeno_Chr_shadow_map_reset__();
extern void x1_Java_xeno_Chr_hairStop__II();
extern void x1_Java_xeno_Chr_pixelAlpha__I();
extern void x1_Java_xeno_Chr_pixelAlphaParts__II();
extern void x1_Java_xeno_Chr_pixelAlphaPartsReset__();
extern void x1_Java_xeno_Chr_setMotNoUpdate__I();
extern void x1_Java_xeno_Chr_setWeaponR__Lxeno_Chr_();
extern void x1_Java_xeno_Chr_resetWeaponR__Lxeno_Chr_();
extern void x1_Java_xeno_Chr_resetHand__();
extern void x1_Java_xeno_Chr_resetEnv__();
extern void x1_Java_xeno_Chr_ignoreShape__I();
extern void x1_Java_xeno_Unit_rotYCNS__Ljava_lang_Object_IFFF();
extern void x1_Java_xeno_Unit_transCNS__Ljava_lang_Object_IFFF();
extern void x1_Java_xeno_Unit_getRotate__();
extern void x1_Java_xeno_Unit_getSignal__();
extern void x1_Java_xeno_Unit_getTranslate__();
extern void x1_Java_xeno_Unit_invalidate__();
extern void x1_Java_xeno_Unit_move__FFFZ();
extern void x1_Java_xeno_Unit_move__IFFZ();
extern void x1_Java_xeno_Unit_move__Lxeno_util_Spline_IZ();
extern void x1_Java_xeno_Unit_rotate__Lxeno_util_Spline_IZ();
extern void x1_Java_xeno_Unit_move__ILjava_lang_Object_Z();
extern void x1_Java_xeno_Unit_move__Ljava_lang_Object_FZ();
extern void x1_Java_xeno_Unit_mtn__IIFZ();
extern void x1_Java_xeno_Unit_mtn__IIIIIFZ();
extern void x1_Java_xeno_Unit_rotX__FFZ();
extern void x1_Java_xeno_Unit_rotX__IFZ();
extern void x1_Java_xeno_Unit_rotX__ILjava_lang_Object_Z();
extern void x1_Java_xeno_Unit_rotX__Ljava_lang_Object_FZ();
extern void x1_Java_xeno_Unit_rotY__FFZ();
extern void x1_Java_xeno_Unit_rotY__IFZ();
extern void x1_Java_xeno_Unit_rotY__ILjava_lang_Object_Z();
extern void x1_Java_xeno_Unit_rotY__Ljava_lang_Object_FZ();
extern void x1_Java_xeno_Unit_rotZ__FFZ();
extern void x1_Java_xeno_Unit_rotZ__IFZ();
extern void x1_Java_xeno_Unit_rotZ__ILjava_lang_Object_Z();
extern void x1_Java_xeno_Unit_rotZ__Ljava_lang_Object_FZ();
extern void x1_Java_xeno_Unit_scale__Lxeno_util_Spline_IZ();
extern void x1_Java_xeno_Unit_sclX__FFZ();
extern void x1_Java_xeno_Unit_sclX__IFZ();
extern void x1_Java_xeno_Unit_sclY__FFZ();
extern void x1_Java_xeno_Unit_sclY__IFZ();
extern void x1_Java_xeno_Unit_sclZ__FFZ();
extern void x1_Java_xeno_Unit_sclZ__IFZ();
extern void x1_Java_xeno_Unit_setCollision__Z();
extern void x1_Java_xeno_Unit_setRotate__();
extern void x1_Java_xeno_Unit_setTranslate__();
extern void x1_Java_xeno_Unit_setVisible__IZ();
extern void x1_Java_xeno_Unit_setVisible__Z();
extern void x1_Java_xeno_Unit_signal__I();
extern void x1_Java_xeno_Unit_start__ILjava_lang_Object_();
extern void x1_Java_xeno_Unit_stop__();
extern void x1_Java_xeno_Unit_validate__();
extern void x1_Java_xeno_Unit_setParent__Ljava_lang_Object_I();
extern void x1_Java_xeno_Unit_setArgs__III();
extern void x1_Java_xeno_Unit_getArgs__II();
extern void x1_Java_xeno_Unit_setArgs__ILjava_lang_Object_I();
extern void x1_Java_xeno_Unit_setArgs__IIIII();
extern void x1_Java_xeno_Unit_getScale__();
extern void x1_Java_xeno_Unit_setScale__FFF();
extern void x1_Java_xeno_Unit_getSerial__();
extern void x1_Java_xeno_Unit_mtnSetMask__I();
extern void x1_Java_xeno_Unit_mtnGetRoot__ILxeno_util_Vector4f_();
extern void x1_Java_xeno_Unit_getState__();
extern void x1_Java_xeno_Unit_getPivot__Lxeno_util_Vector4f_();
extern void x1_Java_xeno_Unit_setPivot__FFF();
extern void x1_Java_xeno_Unit_getAxis__Lxeno_util_Vector4f_();
extern void x1_Java_xeno_Unit_setAxis__FFFF();
extern void x1_Java_xeno_Unit_suspend__I();
extern void x1_Java_xeno_Unit_resume__I();
extern void x1_Java_xeno_Unit_initElevatorFunc__();
extern void x1_Java_xeno_Unit_map_shadow__I();
extern void x1_Java_xeno_Unit_renderCommand__I();
extern void x1_Java_xeno_Unit_setFilter__I();
extern void x1_Java_xeno_Unit_setFilterParam__aF();
extern void x1_Java_xeno_Unit_setShadow__II();
extern void x1_Java_xeno_Unit_shadow_clip_scale__F();
extern void x1_Java_xeno_Unit_shadow_map_id__I();
extern void x1_Java_xeno_Unit_shadow_map_reset__();
extern void x1_Java_xeno_Unit_setSortOffset__F();
extern void x1_Java_xeno_Unit_setClip__I();
extern void x1_Java_xeno_Unit_setMonitorPrio__I();
extern void x1_Java_xeno_Scene_start__ILjava_lang_Object_();
extern void x1_Java_xeno_Scene_stop__();
extern void x1_Java_xeno_Stage_start__ILjava_lang_Object_();
extern void x1_Java_xeno_Stage_stop__();
extern void x1_Java_xeno_Stage_play__Ljava_lang_String_();
extern void x1_Java_xeno_Stage_setPartsLast__I();
extern void x1_Java_xeno_Stage_setPartsLastReset__();
extern void x1_Java_xeno_Stage_setColor__FFF();
extern void x1_Java_xeno_Stage_setFade__IIFFF();
extern void x1_Java_xeno_Stage_setEventFade__IFFFIFFF();
extern void x1_Java_xeno_Stage_setFrameRender__II();
extern void x1_Java_xeno_Stage_setFadeCancel__I();
extern void x1_Java_xeno_Stage_setVisible__IZ();
extern void x1_Java_xeno_Stage_setCFBG__II_F();
extern void x1_Java_xeno_Stage_setEffectRender__I();
extern void x1_Java_xeno_Stage_renderCommand__I();
extern void x1_Java_xeno_Stage_setBgColor__FFF();
extern void x1_Java_xeno_Stage_setBgClip__I();
extern void x1_Java_xeno_Stage_clrBackBuffer__();
extern void x1_SCRIPT_sceneChangeTimeSet(int value);
extern void x1_CharactorAllRecovery(void);
extern void x1_AgwsAllRecovery(void);
extern int x1_xglFlagsGet(int group, int bit);
extern void x1_LoadMapOnly(int map_id);
extern void x1_GameCfPlayerMoveParamSet(float walk_threshold, float run_threshold, float vector_rate);

extern void x1_SCRIPT_talkIgnoreSet(void);
extern void x1_MapChangeResource(int map_id, int resource_id);
extern int x1_CreateEvtItemGetTask(int item, int count);
extern void x1_sefProgressEffect(int frame_count);
extern void x1_GameStateRestoreCameraLight(void);
extern void x1_nmlModelSetMpeg2CrossFadeTime(int time);
extern void x1_UmnMailMain(int mail);
extern void x1_xglCullingIgnoreOff(void);
static void scriptReset_evsExit(void);
extern void x1_dataEtherTecSet(int value);

extern unsigned char x1_xglFontLoad(int font, int option);

extern void x1_mapNoSet(int map);
extern void x1_monsSetNoSet(int monster_set);
extern void x1_battleProc(void);
extern const char *x1_GetItemName(int category, int id);


extern void x1_EXM_StopWind(void);
extern int x1_SCRIPT_fadeGet(void);
extern void x1_SCRIPT_reset(void);
extern void x1_Game_Data_Push(void);
extern void x1_Game_Data_Pop(void);
extern void x1_ACT_init(void);
extern void x1_xglCdLoadOverlay(int overlay);
extern void x1_RobotGameMain(void);
extern void x1_CardGameRoot(void);
extern void x1_TanakaTest(void);
extern void x1_xglRenderClearDepth(void);
extern void x1_xglLightIntensityAmbient(void *light, const void *intensity);

extern void x1_xglLightIntensityParallel(void *light, unsigned int index, const void *intensity);

extern void x1_xglLightDirection(void *light, unsigned int index, const Vector4 *direction);

const char x1_javaSystemArraycopyName[80] = "Java_xeno_vm_System_arraycopy__Ljava_lang_Object_ILjava_lang_Object_II";

const char x1_javaSystemSleepName[32] = "Java_xeno_vm_System_sleep__I";

const char x1_javaSystemPrintlnName[48] = "Java_xeno_vm_System_println__Ljava_lang_String_";

const char x1_javaSystemWaitForName[48] = "Java_xeno_vm_System_waitFor__Ljava_lang_Object_";

const char x1_javaSystemMethodSignalName[40] = "Java_xeno_vm_System_methodSignal__I";

const char x1_javaThreadCreateName[32] = "Java_xeno_vm_Thread_create__";

const char x1_javaThreadSetTargetName[72] = "Java_xeno_vm_Thread_setTarget__Ljava_lang_Object_Ljava_lang_String_";

const char x1_javaThreadStartName[32] = "Java_xeno_vm_Thread_start__";

const char x1_javaThreadStopName[32] = "Java_xeno_vm_Thread_stop__";

const char x1_javaMathRandomName[32] = "Java_xeno_vm_Math_random__";

const char x1_javaMathAtan2Name[32] = "Java_xeno_vm_Math_atan2__FF";

const char x1_vmMathCosName[32] = "Java_xeno_vm_Math_cos__F";

const char x1_vmMathSinName[32] = "Java_xeno_vm_Math_sin__F";

const char x1_splineCreateName[32] = "Java_xeno_util_Spline_create__";

const char x1_splineSetCtrlVertexName[48] = "Java_xeno_util_Spline_setCtrlVertex__aFIII";

const char x1_splineGetValueName[40] = "Java_xeno_util_Spline_getValue__I";

const char x1_formatFloatToIntBitsName[40] = "Java_xeno_util_Format_floatToIntBits__F";

const char x1_formatIntBitsToFloatName[40] = "Java_xeno_util_Format_intBitsToFloat__I";

const char x1_formatToIntName[48] = "Java_xeno_util_Format_toInt__Ljava_lang_String_";

const char x1_formatToStringCharName[40] = "Java_xeno_util_Format_toString__C";

const char x1_formatToStringFloatName[40] = "Java_xeno_util_Format_toString__F";

const char x1_formatToStringIntName[40] = "Java_xeno_util_Format_toString__I";

const char x1_formatToStringBoolName[40] = "Java_xeno_util_Format_toString__Z";

const char x1_inputCreateName[32] = "Java_xeno_util_Input_create__I";

const char x1_inputGetButtonName[40] = "Java_xeno_util_Input_getButton__";

const char x1_inputGetEdgeName[32] = "Java_xeno_util_Input_getEdge__";

const char x1_inputGetRepeatName[40] = "Java_xeno_util_Input_getRepeat__";

const char x1_layoutSetName[48] = "Java_xeno_util_Layout_set__Ljava_lang_Object_I";

const char x1_layoutGetManagerName[40] = "Java_xeno_util_Layout_getManager__I";

const char x1_runtimeExecBattleName[40] = "Java_xeno_util_Runtime_execBattle__II";

const char x1_runtimeGetFlagsName[40] = "Java_xeno_util_Runtime_getFlags__II";

const char x1_runtimeSetFlagsName[40] = "Java_xeno_util_Runtime_setFlags__III";

const char x1_runtimeSetLocationName[40] = "Java_xeno_util_Runtime_setLocation__III";

const char x1_runtimeGetLocationName[40] = "Java_xeno_util_Runtime_getLocation__";

const char x1_runtimeSetRegisterName[40] = "Java_xeno_util_Runtime_setRegister__II";

const char x1_runtimeGetRegisterName[40] = "Java_xeno_util_Runtime_getRegister__I";

const char x1_runtimeGetEntranceName[40] = "Java_xeno_util_Runtime_getEntrance__";

const char x1_runtimeSetPlayerControlName[48] = "Java_xeno_util_Runtime_setPlayerControl__Z";

const char x1_runtimeSetPlayerMoveParamName[48] = "Java_xeno_util_Runtime_setPlayerMoveParam__FFF";

const char x1_runtimeDisableName[40] = "Java_xeno_util_Runtime_disable__I";

const char x1_runtimeEnableName[40] = "Java_xeno_util_Runtime_enable__I";

const char x1_runtimeGetGameStateName[40] = "Java_xeno_util_Runtime_getGameState__";

const char x1_runtimeCaptureEndName[40] = "Java_xeno_util_Runtime_CaptureEnd__";

const char x1_runtimeCaptureStartName[64] = "Java_xeno_util_Runtime_CaptureStart__Ljava_lang_String_I";

const char x1_runtimeJumpCFName[40] = "Java_xeno_util_Runtime_jumpCF__II";

const char x1_runtimeJumpEventName[40] = "Java_xeno_util_Runtime_jumpEvent__I";

const char x1_runtimeSetDefocusQuickName[48] = "Java_xeno_util_Runtime_setDefocusQuick__IIII";

const char x1_runtimeSetDefocusName[40] = "Java_xeno_util_Runtime_setDefocus__IIaI";

const char x1_runtimeSetDefocusParamName[48] = "Java_xeno_util_Runtime_setDefocusParam__III";

const char x1_runtimeSetEventTimerName[64] = "Java_xeno_util_Runtime_setEventTimer__Ljava_lang_String_I";

const char x1_runtimeSetMapName[40] = "Java_xeno_util_Runtime_setMap__II";

const char x1_runtimeSetShootFlagName[40] = "Java_xeno_util_Runtime_setShootFlag__Z";

const char x1_runtimeSetShootHeightCheckName[48] = "Java_xeno_util_Runtime_setShootHeightCheck__Z";

const char x1_runtimeSetShootIDCheckName[48] = "Java_xeno_util_Runtime_setShootIDCheck__Z";

const char x1_runtimeSetShootUwaCheckName[48] = "Java_xeno_util_Runtime_setShootUwaCheck__Z";

const char x1_runtimeSetShootRangeName[40] = "Java_xeno_util_Runtime_setShootRange__F";

const char x1_runtimeAddItemName[40] = "Java_xeno_util_Runtime_addItem__II";

const char x1_runtimeAddItemWinName[40] = "Java_xeno_util_Runtime_addItemWin__II";

const char x1_runtimeRemoveItemName[40] = "Java_xeno_util_Runtime_removeItem__II";

const char x1_runtimeCheckItemName[40] = "Java_xeno_util_Runtime_checkItem__II";

const char x1_runtimeGetItemNameName[40] = "Java_xeno_util_Runtime_getItemName__II";

const char x1_runtimeAddGoldName[40] = "Java_xeno_util_Runtime_addGold__I";

const char x1_runtimeRemoveGoldName[40] = "Java_xeno_util_Runtime_removeGold__I";

const char x1_runtimeCheckGoldName[40] = "Java_xeno_util_Runtime_checkGold__";

const char x1_runtimeProgressEffectName[48] = "Java_xeno_util_Runtime_progressEffect__I";

const char x1_runtimeEnterShopName[40] = "Java_xeno_util_Runtime_enterShop__I";

const char x1_runtimeGetLeaderName[40] = "Java_xeno_util_Runtime_getLeader__";

const char x1_runtimeGetPartyDataName[40] = "Java_xeno_util_Runtime_getPartyData__I";

const char x1_runtimeSetPartyDataName[40] = "Java_xeno_util_Runtime_setPartyData__II";

const char x1_runtimeSetFriendName[40] = "Java_xeno_util_Runtime_setFriend__I";

const char x1_runtimeResetFriendName[40] = "Java_xeno_util_Runtime_resetFriend__I";

const char x1_runtimeCheckFriendName[40] = "Java_xeno_util_Runtime_checkFriend__I";

const char x1_runtimeSetLockPartyName[40] = "Java_xeno_util_Runtime_setLockParty__I";

const char x1_runtimeResetLockPartyName[48] = "Java_xeno_util_Runtime_resetLockParty__I";

const char x1_runtimeCheckLockPartyName[48] = "Java_xeno_util_Runtime_checkLockParty__I";

const char x1_runtimeSetOutFriendName[40] = "Java_xeno_util_Runtime_setOutFriend__I";

const char x1_runtimeResetOutFriendName[48] = "Java_xeno_util_Runtime_resetOutFriend__I";

const char x1_runtimeCheckOutFriendName[48] = "Java_xeno_util_Runtime_checkOutFriend__I";

const char x1_runtimeSetTakeAgwsName[40] = "Java_xeno_util_Runtime_setTakeAgws__I";

const char x1_runtimeResetTakeAgwsName[40] = "Java_xeno_util_Runtime_resetTakeAgws__I";

const char x1_runtimeCheckTakeAgwsName[40] = "Java_xeno_util_Runtime_checkTakeAgws__I";

const char x1_runtimeBattleChangePartyName[48] = "Java_xeno_util_Runtime_battleChangeParty__I";

const char x1_runtimeSetIdLightColName[48] = "Java_xeno_util_Runtime_setIdLightCol__IIFFF";

const char x1_runtimeSetIdLightDirName[48] = "Java_xeno_util_Runtime_setIdLightDir__IIFFF";

const char x1_runtimeSetIdLightVecName[48] = "Java_xeno_util_Runtime_setIdLightVec__IIFFF";

const char x1_runtimeSetWindParamName[48] = "Java_xeno_util_Runtime_setWindParam__IFFFF";

const char x1_runtimeMpeg2Name[56] = "Java_xeno_util_Runtime_mpeg2__Ljava_lang_String_";

const char x1_runtimeMpeg2AfterCrossFadeName[48] = "Java_xeno_util_Runtime_mpeg2AfterCrossFade__I";

const char x1_runtimeMailFlagName[40] = "Java_xeno_util_Runtime_mailFlag__I";

const char x1_runtimeMailExecName[40] = "Java_xeno_util_Runtime_mailExec__I";

const char x1_runtimeMinigameExecName[40] = "Java_xeno_util_Runtime_minigameExec__I";

const char x1_runtimeSetMenuLockName[40] = "Java_xeno_util_Runtime_setMenuLock__";

const char x1_runtimeEvsSetRetPointName[40] = "Java_xeno_util_Runtime_evsSetRetPoint__";

const char x1_runtimeEvsExitName[40] = "Java_xeno_util_Runtime_evsExit__";

const char x1_runtimeEtherTecSetName[40] = "Java_xeno_util_Runtime_etherTecSet__I";

const char x1_runtimeCharAllRecoveryName[48] = "Java_xeno_util_Runtime_charAllRecovery__";

const char x1_runtimeAGWSAllRecoveryName[48] = "Java_xeno_util_Runtime_AGWSAllRecovery__";

const char x1_windowGetSignalName[40] = "Java_xeno_util_Window_getSignal__";

const char x1_windowSignalName[32] = "Java_xeno_util_Window_signal__I";

const char x1_windowClearName[32] = "Java_xeno_util_Window_clear__";

const char x1_windowCloseName[32] = "Java_xeno_util_Window_close__";

const char x1_windowWaitkeyName[40] = "Java_xeno_util_Window_waitkey__I";

const char x1_windowWaitName[32] = "Java_xeno_util_Window_wait__I";

const char x1_windowCreateName[32] = "Java_xeno_util_Window_create__I";

const char x1_windowSetSizeName[40] = "Java_xeno_util_Window_setSize__II";

const char x1_windowSetLocationName[40] = "Java_xeno_util_Window_setLocation__II";

const char x1_windowPrintStringName[48] = "Java_xeno_util_Window_print__Ljava_lang_String_";

const char x1_windowPrintStringArrayIntName[56] = "Java_xeno_util_Window_print__aLjava_lang_String_I";

const char x1_windowSetNameName[56] = "Java_xeno_util_Window_setName__Ljava_lang_String_";

const char x1_windowCloseWaitKeyName[40] = "Java_xeno_util_Window_closeWaitKey__";

const char x1_menuAddQueryStringName[56] = "Java_xeno_util_Menu_addQuery__Ljava_lang_String_";

const char x1_menuAddQueryStringArrayIntName[56] = "Java_xeno_util_Menu_addQuery__aLjava_lang_String_I";

const char x1_menuAddItemName[48] = "Java_xeno_util_Menu_addItem__Ljava_lang_String_";

const char x1_menuCreateName[32] = "Java_xeno_util_Menu_create__";

const char x1_menuGetSelectedName[40] = "Java_xeno_util_Menu_getSelected__";

const char x1_menuSetLocationName[40] = "Java_xeno_util_Menu_setLocation__II";

const char x1_menuSetVisibleName[40] = "Java_xeno_util_Menu_setVisible__Z";

const char x1_menuSetCursorName[40] = "Java_xeno_util_Menu_setCursor__I";

const char x1_toolkitGetPeerName[56] = "Java_xeno_util_Toolkit_getPeer__Ljava_lang_Object_";

const char x1_toolkitCallName[72] = "Java_xeno_util_Toolkit_call__Ljava_lang_Object_Ljava_lang_String_";

const char x1_toolkitLoadResourceObjectIntName[64] = "Java_xeno_util_Toolkit_loadResource__Ljava_lang_Object_I";

const char x1_toolkitLoadResourceStringName[56] = "Java_xeno_util_Toolkit_loadResource__Ljava_lang_String_";

const char x1_toolkitLoadResourceObjectObjectIntName[80] =
    "Java_xeno_util_Toolkit_loadResource__Ljava_lang_Object_Ljava_lang_Object_I";

const char x1_toolkitLoadResourceObjectIntIntName[64] = "Java_xeno_util_Toolkit_loadResource__Ljava_lang_Object_II";

const char x1_toolkitPeerSetGroupName[40] = "Java_xeno_util_Toolkit_peerSetGroup__II";

const char x1_soundSequencePlayIntName[32] = "Java_xeno_Sound_sequencePlay__I";

const char x1_soundSequencePlayIntIntName[40] = "Java_xeno_Sound_sequencePlay__II";

const char x1_soundSequenceStopIntName[32] = "Java_xeno_Sound_sequenceStop__I";

const char x1_soundSequenceStopIntIntName[40] = "Java_xeno_Sound_sequenceStop__II";

const char x1_soundEffectPlayName[32] = "Java_xeno_Sound_effectPlay__III";

const char x1_soundEffectStopName[32] = "Java_xeno_Sound_effectStop__I";

const char x1_soundStreamPlayName[40] = "Java_xeno_Sound_streamPlay__IIII";

const char x1_movieInitName[24] = "Java_xeno_Movie_init__I";

const char x1_movieStartName[32] = "Java_xeno_Movie_start__I";

const char x1_movieStopName[24] = "Java_xeno_Movie_stop__";

const char x1_movieUpdateName[32] = "Java_xeno_Movie_update__";

const char x1_playControlCreateName[32] = "Java_xeno_PlayControl_create__";

const char x1_playControlGetSignalName[40] = "Java_xeno_PlayControl_getSignal__";

const char x1_playControlSignalName[32] = "Java_xeno_PlayControl_signal__I";

const char x1_playControlInitIntIntName[32] = "Java_xeno_PlayControl_init__II";

const char x1_playControlInitIntIntIntIntFloatName[40] = "Java_xeno_PlayControl_init__IIIIF";

const char x1_playControlLoadCameraObjName[56] = "Java_xeno_PlayControl_loadCamera__Ljava_lang_Object_";

const char x1_playControlLoadTimeChartObjName[56] = "Java_xeno_PlayControl_loadTimeChart__Ljava_lang_Object_";

const char x1_playControlStartName[32] = "Java_xeno_PlayControl_start__";

const char x1_playControlStopName[32] = "Java_xeno_PlayControl_stop__";

const char x1_playControlSetObserverIIObjStrName[80] =
    "Java_xeno_PlayControl_setObserver__IILjava_lang_Object_Ljava_lang_String_";

const char x1_playControlSetObserverIStrObjStrName[96] =
    "Java_xeno_PlayControl_setObserver__ILjava_lang_String_Ljava_lang_Object_Ljava_lang_String_";

const char x1_playControlGetParamsName[40] = "Java_xeno_PlayControl_getParams__";

const char x1_effectCallIName[32] = "Java_xeno_Effect_call__I";

const char x1_effectDispZName[32] = "Java_xeno_Effect_disp__Z";

const char x1_effectSetScaleFFFName[32] = "Java_xeno_Effect_setScale__FFF";

const char x1_effectGetScaleName[32] = "Java_xeno_Effect_getScale__";

const char x1_effectGetTranslateName[32] = "Java_xeno_Effect_getTranslate__";

const char x1_effectSetTranslateName[32] = "Java_xeno_Effect_setTranslate__";

const char x1_effectGetRotateName[32] = "Java_xeno_Effect_getRotate__";

const char x1_effectSetRotateName[32] = "Java_xeno_Effect_setRotate__";

const char x1_effectSetCasterChrName[40] = "Java_xeno_Effect_setCaster__Lxeno_Chr_";

const char x1_effectSetTargetChrName[40] = "Java_xeno_Effect_setTarget__Lxeno_Chr_";

const char x1_effectSetCasterUnitName[40] = "Java_xeno_Effect_setCaster__Lxeno_Unit_";

const char x1_effectSetTargetUnitName[40] = "Java_xeno_Effect_setTarget__Lxeno_Unit_";

const char x1_effectSetTransOffsetFFFName[40] = "Java_xeno_Effect_setTransOffset__FFF";

const char x1_effectGetForceLoopName[32] = "Java_xeno_Effect_getForceLoop__";

const char x1_effectSetForceLoopZName[40] = "Java_xeno_Effect_setForceLoop__Z";

const char x1_effectGetClipName[32] = "Java_xeno_Effect_getClip__";

const char x1_effectSetClipZName[32] = "Java_xeno_Effect_setClip__Z";

const char x1_effectClearEffectName[32] = "Java_xeno_Effect_clearEffect__";

const char x1_effectSetMotionZName[32] = "Java_xeno_Effect_setMotion__Z";

const char x1_effectNoAttachZName[32] = "Java_xeno_Effect_noAttach__Z";

const char x1_cameraGetRotateXName[32] = "Java_xeno_Camera_getRotateX__";

const char x1_cameraGetRotateYName[32] = "Java_xeno_Camera_getRotateY__";

const char x1_cameraGetRotateZName[32] = "Java_xeno_Camera_getRotateZ__";

const char x1_cameraGetTranslateXName[40] = "Java_xeno_Camera_getTranslateX__";

const char x1_cameraGetTranslateYName[40] = "Java_xeno_Camera_getTranslateY__";

const char x1_cameraGetTranslateZName[40] = "Java_xeno_Camera_getTranslateZ__";

const char x1_cameraFovSPLArrFIName[32] = "Java_xeno_Camera_fovSPL__aFI";

const char x1_cameraChangeName[32] = "Java_xeno_Camera_change__";

const char x1_cameraRotateSPLArrFIName[32] = "Java_xeno_Camera_rotateSPL__aFI";

const char x1_cameraRotateSPLArrFIIIName[40] = "Java_xeno_Camera_rotateSPL__aFIII";

const char x1_cameraSetActiveZName[32] = "Java_xeno_Camera_setActive__Z";

const char x1_cameraCreateIName[32] = "Java_xeno_Camera_create__I";

const char x1_cameraTransCNSObjFFFName[56] = "Java_xeno_Camera_transCNS__Ljava_lang_Object_FFF";

const char x1_cameraTransSPLArrFIName[32] = "Java_xeno_Camera_transSPL__aFI";

const char x1_cameraTransSPLArrFIIIName[40] = "Java_xeno_Camera_transSPL__aFIII";

const char x1_cameraViewCNSObjFFFName[48] = "Java_xeno_Camera_viewCNS__Ljava_lang_Object_FFF";

const char x1_cameraViewSPLArrFIName[32] = "Java_xeno_Camera_viewSPL__aFI";

const char x1_cameraViewSPLArrFIIIName[32] = "Java_xeno_Camera_viewSPL__aFIII";

const char x1_cameraRollSPLArrFIName[32] = "Java_xeno_Camera_rollSPL__aFI";

const char x1_cameraSetRotateFFFName[32] = "Java_xeno_Camera_setRotate__FFF";

const char x1_cameraSetRollFName[32] = "Java_xeno_Camera_setRoll__F";

const char x1_cameraSetTranslateFFFName[40] = "Java_xeno_Camera_setTranslate__FFF";

const char x1_cameraSetFovFName[32] = "Java_xeno_Camera_setFov__F";

const char x1_cameraGetFovName[32] = "Java_xeno_Camera_getFov__";

const char x1_cameraSetViewFFFName[32] = "Java_xeno_Camera_setView__FFF";

const char x1_cameraStartIObjName[48] = "Java_xeno_Camera_start__ILjava_lang_Object_";

const char x1_cameraSetCFAngleIFFFFName[40] = "Java_xeno_Camera_setCFAngle__IFFFF";

const char x1_cameraSetCFAnglePersIFFFFFName[40] = "Java_xeno_Camera_setCFAnglePers__IFFFFF";

const char x1_cameraSetCFHokanIFFName[40] = "Java_xeno_Camera_setCFHokan__IFF";

const char x1_cameraSetCFLockIIFFFName[40] = "Java_xeno_Camera_setCFLock__IIFFF";

const char x1_cameraSetCFOffsetIFFFIFIFName[40] = "Java_xeno_Camera_setCFOffset__IFFFIFIF";

const char x1_cameraSetModeIName[32] = "Java_xeno_Camera_setMode__I";

const char x1_cameraGetModeName[32] = "Java_xeno_Camera_getMode__";

const char x1_cameraSetCFPedestalIFFFFFFFFName[48] = "Java_xeno_Camera_setCFPedestal__IFFFFFFFF";

const char x1_cameraSetCFPedestalHokanIIName[40] = "Java_xeno_Camera_setCFPedestalHokan__II";

const char x1_cameraChangeIDIIIName[32] = "Java_xeno_Camera_changeID__III";

const char x1_cameraSetFogIFFFFIIIIName[40] = "Java_xeno_Camera_setFog__IFFFFIIII";

const char x1_cameraResetFogIName[32] = "Java_xeno_Camera_resetFog__I";

const char x1_cameraSetClipRangeFFName[40] = "Java_xeno_Camera_setClipRange__FF";

const char x1_lightSetColorFFFName[32] = "Java_xeno_Light_setColor__FFF";

const char x1_lightSetDirectionFFFName[40] = "Java_xeno_Light_setDirection__FFF";

const char x1_lightSetDirection2FFFName[40] = "Java_xeno_Light_setDirection2__FFF";

const char x1_lightSetGlobalPointLightColIFFFName[48] = "Java_xeno_Light_setGlobalPointLightCol__IFFF";

const char x1_lightSetGlobalPointLightPosIFFFName[48] = "Java_xeno_Light_setGlobalPointLightPos__IFFF";

const char x1_lightSetGlobalPointLightResetName[48] = "Java_xeno_Light_setGlobalPointLightReset__";

const char x1_chrGetPlayerName[32] = "Java_xeno_Chr_getPlayer__";

const char x1_chrSetPlayerName[32] = "Java_xeno_Chr_setPlayer__";

const char x1_chrMoveIFFZName[32] = "Java_xeno_Chr_move__IFFZ";

const char x1_chrMoveFFFZName[32] = "Java_xeno_Chr_move__FFFZ";

const char x1_chrMoveIObjZName[48] = "Java_xeno_Chr_move__ILjava_lang_Object_Z";

const char x1_chrMoveObjFZName[48] = "Java_xeno_Chr_move__Ljava_lang_Object_FZ";

const char x1_chrMoveSplineIZName[48] = "Java_xeno_Chr_move__Lxeno_util_Spline_IZ";

const char x1_chrRotateSplineIZName[48] = "Java_xeno_Chr_rotate__Lxeno_util_Spline_IZ";

const char x1_chrRotXFFZName[24] = "Java_xeno_Chr_rotX__FFZ";

const char x1_chrRotXIFZName[24] = "Java_xeno_Chr_rotX__IFZ";

const char x1_chrRotXIObjZName[48] = "Java_xeno_Chr_rotX__ILjava_lang_Object_Z";

const char x1_chrRotXObjFZName[48] = "Java_xeno_Chr_rotX__Ljava_lang_Object_FZ";

const char x1_chrRotYFFZName[24] = "Java_xeno_Chr_rotY__FFZ";

const char x1_chrRotYIFZName[24] = "Java_xeno_Chr_rotY__IFZ";

const char x1_chrRotYIObjZName[48] = "Java_xeno_Chr_rotY__ILjava_lang_Object_Z";

const char x1_chrRotYObjFZName[48] = "Java_xeno_Chr_rotY__Ljava_lang_Object_FZ";

const char x1_chrRotZFFZName[24] = "Java_xeno_Chr_rotZ__FFZ";

const char x1_chrRotZIFZName[24] = "Java_xeno_Chr_rotZ__IFZ";

const char x1_chrRotZIObjZName[48] = "Java_xeno_Chr_rotZ__ILjava_lang_Object_Z";

const char x1_chrRotZObjFZName[48] = "Java_xeno_Chr_rotZ__Ljava_lang_Object_FZ";

const char x1_chrStartIObjName[48] = "Java_xeno_Chr_start__ILjava_lang_Object_";

const char x1_chrStopName[24] = "Java_xeno_Chr_stop__";

const char x1_chrMtnIIIIIFZName[32] = "Java_xeno_Chr_mtn__IIIIIFZ";

const char x1_chrMtnIIFZName[24] = "Java_xeno_Chr_mtn__IIFZ";

const char x1_chrSignalIName[24] = "Java_xeno_Chr_signal__I";

const char x1_chrGetSignalName[32] = "Java_xeno_Chr_getSignal__";

const char x1_chrSetRotateName[32] = "Java_xeno_Chr_setRotate__";

const char x1_chrSetTranslateName[32] = "Java_xeno_Chr_setTranslate__";

const char x1_chrGetRotateName[32] = "Java_xeno_Chr_getRotate__";

const char x1_chrGetTranslateName[32] = "Java_xeno_Chr_getTranslate__";

const char x1_chrSetVisibleZName[32] = "Java_xeno_Chr_setVisible__Z";

const char x1_chrSetVisibleIZName[32] = "Java_xeno_Chr_setVisible__IZ";

const char x1_chrSetCollisionZName[32] = "Java_xeno_Chr_setCollision__Z";

const char x1_chrSetHandIName[32] = "Java_xeno_Chr_setHand__I";

const char x1_chrSetArgsIIIName[32] = "Java_xeno_Chr_setArgs__III";

const char x1_chrGetArgsIIName[32] = "Java_xeno_Chr_getArgs__II";

const char x1_chrSetArgsIObjIName[48] = "Java_xeno_Chr_setArgs__ILjava_lang_Object_I";

const char x1_chrGetSerialName[32] = "Java_xeno_Chr_getSerial__";

const char x1_chrGetStateName[32] = "Java_xeno_Chr_getState__";

const char x1_chrMtnGetRootIVec4fName[48] = "Java_xeno_Chr_mtnGetRoot__ILxeno_util_Vector4f_";

const char x1_chrSetScaleFFFName[32] = "Java_xeno_Chr_setScale__FFF";

const char x1_chrGetScaleName[32] = "Java_xeno_Chr_getScale__";

const char x1_chrScaleSplineIZName[48] = "Java_xeno_Chr_scale__Lxeno_util_Spline_IZ";

const char x1_chrSclXFFZName[24] = "Java_xeno_Chr_sclX__FFZ";

const char x1_chrSclXIFZName[24] = "Java_xeno_Chr_sclX__IFZ";

const char x1_chrSclYFFZName[24] = "Java_xeno_Chr_sclY__FFZ";

const char x1_chrSclYIFZName[24] = "Java_xeno_Chr_sclY__IFZ";

const char x1_chrSclZFFZName[24] = "Java_xeno_Chr_sclZ__FFZ";

const char x1_chrSclZIFZName[24] = "Java_xeno_Chr_sclZ__IFZ";

const char x1_chrRotCNSIObjName[48] = "Java_xeno_Chr_rotCNS__ILjava_lang_Object_";

const char x1_chrRotCNSIFFFName[32] = "Java_xeno_Chr_rotCNS__IFFF";

const char x1_chrSetRotCNSParamIFFFFFName[40] = "Java_xeno_Chr_setRotCNSParam__IFFFFF";

const char x1_chrRelaxIIName[24] = "Java_xeno_Chr_relax__II";

const char x1_chrGetFlagsName[32] = "Java_xeno_Chr_getFlags__";

const char x1_chrSetFlagsIName[32] = "Java_xeno_Chr_setFlags__I";

const char x1_chrSetEdgeFallIName[32] = "Java_xeno_Chr_setEdgeFall__I";

const char x1_chrSetShadowIIName[32] = "Java_xeno_Chr_setShadow__II";

const char x1_chrSetShadowArrBName[32] = "Java_xeno_Chr_setShadow__aB";

const char x1_chrSetIDName[24] = "Java_xeno_Chr_setID__I";

const char x1_chrSetElevatorModeName[40] = "Java_xeno_Chr_setElevatorMode__I";

const char x1_chrSetParentName[40] = "Java_xeno_Chr_setParent__Lxeno_Chr_III";

const char x1_chrSetMotionFlagsName[40] = "Java_xeno_Chr_setMotionFlags__IZ";

const char x1_chrSetFilterName[32] = "Java_xeno_Chr_setFilter__I";

const char x1_chrSetFilterParamName[40] = "Java_xeno_Chr_setFilterParam__aF";

const char x1_chrSetClipName[32] = "Java_xeno_Chr_setClip__I";

const char x1_chrSetSymmetryYName[32] = "Java_xeno_Chr_setSymmetryY__I";

const char x1_chrSetSortOffsetName[32] = "Java_xeno_Chr_setSortOffset__F";

const char x1_chrSetPointLightColName[40] = "Java_xeno_Chr_setPointLightCol__IFFF";

const char x1_chrSetPointLightPosName[40] = "Java_xeno_Chr_setPointLightPos__IFFF";

const char x1_chrSetPointLightResetName[40] = "Java_xeno_Chr_setPointLightReset__";

const char x1_chrTalktoName[48] = "Java_xeno_Chr_talkto__Ljava_lang_String_";

const char x1_chrTouchtoName[48] = "Java_xeno_Chr_touchto__Ljava_lang_String_";

const char x1_chrChildGetPeerName[32] = "Java_xeno_Chr_childGetPeer__II";

const char x1_chrSetPeerName[48] = "Java_xeno_Chr_setPeer__Ljava_lang_Object_";

const char x1_chrDispRadarName[32] = "Java_xeno_Chr_dispRadar__Z";

const char x1_chrLookCameraName[32] = "Java_xeno_Chr_look_camera__";

const char x1_chrLookCharName[48] = "Java_xeno_Chr_look_char__Ljava_lang_Object_";

const char x1_chrLookUnitName[48] = "Java_xeno_Chr_look_unit__Ljava_lang_Object_";

const char x1_chrLookDefaultName[32] = "Java_xeno_Chr_look_default__";

const char x1_chrLookPointName[32] = "Java_xeno_Chr_look_point__FFF";

const char x1_chrLookEyeSetName[32] = "Java_xeno_Chr_look_eye_set__FF";

const char x1_chrLookEyeControlName[40] = "Java_xeno_Chr_look_eye_control__I";

const char x1_chrLookSpeedName[32] = "Java_xeno_Chr_look_speed__F";

const char x1_chrLookEyeSpeedName[32] = "Java_xeno_Chr_look_eye_speed__F";

const char x1_chrRenderCommandName[32] = "Java_xeno_Chr_renderCommand__I";

const char x1_chrShadowClipScaleName[40] = "Java_xeno_Chr_shadow_clip_scale__F";

const char x1_chrShadowMapIdName[32] = "Java_xeno_Chr_shadow_map_id__I";

const char x1_chrShadowMapResetName[40] = "Java_xeno_Chr_shadow_map_reset__";

const char x1_chrHairStopName[32] = "Java_xeno_Chr_hairStop__II";

const char x1_chrPixelAlphaName[32] = "Java_xeno_Chr_pixelAlpha__I";

const char x1_chrPixelAlphaPartsName[40] = "Java_xeno_Chr_pixelAlphaParts__II";

const char x1_chrPixelAlphaPartsResetName[40] = "Java_xeno_Chr_pixelAlphaPartsReset__";

const char x1_chrSetMotNoUpdateName[32] = "Java_xeno_Chr_setMotNoUpdate__I";

const char x1_chrSetWeaponRName[40] = "Java_xeno_Chr_setWeaponR__Lxeno_Chr_";

const char x1_chrResetWeaponRName[40] = "Java_xeno_Chr_resetWeaponR__Lxeno_Chr_";

const char x1_chrResetHandName[32] = "Java_xeno_Chr_resetHand__";

const char x1_chrResetEnvName[32] = "Java_xeno_Chr_resetEnv__";

const char x1_chrIgnoreShapeName[32] = "Java_xeno_Chr_ignoreShape__I";

const char x1_unitRotYCNSObjIntFloatFloatFloatName[48] = "Java_xeno_Unit_rotYCNS__Ljava_lang_Object_IFFF";

const char x1_unitTransCNSObjIntFloatFloatFloatName[48] = "Java_xeno_Unit_transCNS__Ljava_lang_Object_IFFF";

const char x1_unitGetRotateName[32] = "Java_xeno_Unit_getRotate__";

const char x1_unitGetSignalName[32] = "Java_xeno_Unit_getSignal__";

const char x1_unitGetTranslateName[32] = "Java_xeno_Unit_getTranslate__";

const char x1_unitInvalidateName[32] = "Java_xeno_Unit_invalidate__";

const char x1_unitMoveFloatFloatFloatBoolName[32] = "Java_xeno_Unit_move__FFFZ";

const char x1_unitMoveIntFloatFloatBoolName[32] = "Java_xeno_Unit_move__IFFZ";

const char x1_unitMoveSplineIntBoolName[48] = "Java_xeno_Unit_move__Lxeno_util_Spline_IZ";

const char x1_unitRotateSplineIntBoolName[48] = "Java_xeno_Unit_rotate__Lxeno_util_Spline_IZ";

const char x1_unitMoveIntObjBoolName[48] = "Java_xeno_Unit_move__ILjava_lang_Object_Z";

const char x1_unitMoveObjFloatBoolName[48] = "Java_xeno_Unit_move__Ljava_lang_Object_FZ";

const char x1_unitMtnIntIntFloatBoolName[32] = "Java_xeno_Unit_mtn__IIFZ";

const char x1_unitMtnIntIntIntIntIntFloatBoolName[32] = "Java_xeno_Unit_mtn__IIIIIFZ";

const char x1_unitRotXFloatFloatBoolName[32] = "Java_xeno_Unit_rotX__FFZ";

const char x1_unitRotXIntFloatBoolName[32] = "Java_xeno_Unit_rotX__IFZ";

const char x1_unitRotXIntObjBoolName[48] = "Java_xeno_Unit_rotX__ILjava_lang_Object_Z";

const char x1_unitRotXObjFloatBoolName[48] = "Java_xeno_Unit_rotX__Ljava_lang_Object_FZ";

const char x1_unitRotYFloatFloatBoolName[32] = "Java_xeno_Unit_rotY__FFZ";

const char x1_unitRotYIntFloatBoolName[32] = "Java_xeno_Unit_rotY__IFZ";

const char x1_unitRotYIntObjBoolName[48] = "Java_xeno_Unit_rotY__ILjava_lang_Object_Z";

const char x1_unitRotYObjFloatBoolName[48] = "Java_xeno_Unit_rotY__Ljava_lang_Object_FZ";

const char x1_unitRotZFloatFloatBoolName[32] = "Java_xeno_Unit_rotZ__FFZ";

const char x1_unitRotZIntFloatBoolName[32] = "Java_xeno_Unit_rotZ__IFZ";

const char x1_unitRotZIntObjBoolName[48] = "Java_xeno_Unit_rotZ__ILjava_lang_Object_Z";

const char x1_unitRotZObjFloatBoolName[48] = "Java_xeno_Unit_rotZ__Ljava_lang_Object_FZ";

const char x1_unitScaleSplineIntBoolName[48] = "Java_xeno_Unit_scale__Lxeno_util_Spline_IZ";

const char x1_unitSclXFloatFloatBoolName[32] = "Java_xeno_Unit_sclX__FFZ";

const char x1_unitSclXIntFloatBoolName[32] = "Java_xeno_Unit_sclX__IFZ";

const char x1_unitSclYFloatFloatBoolName[32] = "Java_xeno_Unit_sclY__FFZ";

const char x1_unitSclYIntFloatBoolName[32] = "Java_xeno_Unit_sclY__IFZ";

const char x1_unitSclZFloatFloatBoolName[32] = "Java_xeno_Unit_sclZ__FFZ";

const char x1_unitSclZIntFloatBoolName[32] = "Java_xeno_Unit_sclZ__IFZ";

const char x1_unitSetCollisionName[32] = "Java_xeno_Unit_setCollision__Z";

const char x1_unitSetRotateName[32] = "Java_xeno_Unit_setRotate__";

const char x1_unitSetTranslateName[32] = "Java_xeno_Unit_setTranslate__";

const char x1_unitSetVisibleIntBoolName[32] = "Java_xeno_Unit_setVisible__IZ";

const char x1_unitSetVisibleBoolName[32] = "Java_xeno_Unit_setVisible__Z";

const char x1_unitSignalName[32] = "Java_xeno_Unit_signal__I";

const char x1_unitStartName[48] = "Java_xeno_Unit_start__ILjava_lang_Object_";

const char x1_unitStopName[24] = "Java_xeno_Unit_stop__";

const char x1_unitValidateName[32] = "Java_xeno_Unit_validate__";

const char x1_unitSetParentName[48] = "Java_xeno_Unit_setParent__Ljava_lang_Object_I";

const char x1_unitSetArgsIntIntIntName[32] = "Java_xeno_Unit_setArgs__III";

const char x1_unitGetArgsName[32] = "Java_xeno_Unit_getArgs__II";

const char x1_unitSetArgsIntObjIntName[48] = "Java_xeno_Unit_setArgs__ILjava_lang_Object_I";

const char x1_unitSetArgsIntIntIntIntIntName[32] = "Java_xeno_Unit_setArgs__IIIII";

const char x1_unitGetScaleName[32] = "Java_xeno_Unit_getScale__";

const char x1_unitSetScaleName[32] = "Java_xeno_Unit_setScale__FFF";

const char x1_unitGetSerialName[32] = "Java_xeno_Unit_getSerial__";

const char x1_unitMtnSetMaskName[32] = "Java_xeno_Unit_mtnSetMask__I";

const char x1_unitMtnGetRootName[56] = "Java_xeno_Unit_mtnGetRoot__ILxeno_util_Vector4f_";

const char x1_unitGetStateName[32] = "Java_xeno_Unit_getState__";

const char x1_unitGetPivotName[48] = "Java_xeno_Unit_getPivot__Lxeno_util_Vector4f_";

const char x1_unitSetPivotName[32] = "Java_xeno_Unit_setPivot__FFF";

const char x1_unitGetAxisName[48] = "Java_xeno_Unit_getAxis__Lxeno_util_Vector4f_";

const char x1_unitSetAxisName[32] = "Java_xeno_Unit_setAxis__FFFF";

const char x1_unitSuspendName[32] = "Java_xeno_Unit_suspend__I";

const char x1_unitResumeName[32] = "Java_xeno_Unit_resume__I";

const char x1_unitInitElevatorFuncName[40] = "Java_xeno_Unit_initElevatorFunc__";

const char x1_unitMapShadowName[32] = "Java_xeno_Unit_map_shadow__I";

const char x1_unitRenderCommandName[32] = "Java_xeno_Unit_renderCommand__I";

const char x1_unitSetFilterName[32] = "Java_xeno_Unit_setFilter__I";

const char x1_unitSetFilterParamName[40] = "Java_xeno_Unit_setFilterParam__aF";

const char x1_unitSetShadowName[32] = "Java_xeno_Unit_setShadow__II";

const char x1_unitShadowClipScaleName[40] = "Java_xeno_Unit_shadow_clip_scale__F";

const char x1_unitShadowMapIdName[32] = "Java_xeno_Unit_shadow_map_id__I";

const char x1_unitShadowMapResetName[40] = "Java_xeno_Unit_shadow_map_reset__";

const char x1_unitSetSortOffsetName[32] = "Java_xeno_Unit_setSortOffset__F";

const char x1_unitSetClipName[32] = "Java_xeno_Unit_setClip__I";

const char x1_unitSetMonitorPrioName[40] = "Java_xeno_Unit_setMonitorPrio__I";

const char x1_sceneStartName[48] = "Java_xeno_Scene_start__ILjava_lang_Object_";

const char x1_sceneStopName[24] = "Java_xeno_Scene_stop__";

const char x1_stageStartName[48] = "Java_xeno_Stage_start__ILjava_lang_Object_";

const char x1_stageStopName[24] = "Java_xeno_Stage_stop__";

const char x1_stagePlayName[48] = "Java_xeno_Stage_play__Ljava_lang_String_";

const char x1_stageSetPartsLastName[32] = "Java_xeno_Stage_setPartsLast__I";

const char x1_stageSetPartsLastResetName[40] = "Java_xeno_Stage_setPartsLastReset__";

const char x1_stageSetColorName[32] = "Java_xeno_Stage_setColor__FFF";

const char x1_stageSetFadeName[32] = "Java_xeno_Stage_setFade__IIFFF";

const char x1_stageSetEventFadeName[40] = "Java_xeno_Stage_setEventFade__IFFFIFFF";

const char x1_stageSetFrameRenderName[40] = "Java_xeno_Stage_setFrameRender__II";

const char x1_stageSetFadeCancelName[40] = "Java_xeno_Stage_setFadeCancel__I";

const char x1_stageSetVisibleName[32] = "Java_xeno_Stage_setVisible__IZ";

const char x1_stageSetCfbgName[32] = "Java_xeno_Stage_setCFBG__II_F";

const char x1_stageSetEffectRenderName[40] = "Java_xeno_Stage_setEffectRender__I";

const char x1_stageRenderCommandName[40] = "Java_xeno_Stage_renderCommand__I";

const char x1_stageSetBgColorName[32] = "Java_xeno_Stage_setBgColor__FFF";

const char x1_stageSetBgClipName[32] = "Java_xeno_Stage_setBgClip__I";

const char x1_stageClrBackBufferName[32] = "Java_xeno_Stage_clrBackBuffer__";

/* Native bindings: each entry pairs a method signature with its entry point. */
VMNativeBinding x1_default_native[] = {
    {x1_javaSystemArraycopyName, (void (*)())x1_Java_xeno_vm_System_arraycopy__Ljava_lang_Object_ILjava_lang_Object_II},
    {x1_javaSystemSleepName, (void (*)())x1_Java_xeno_vm_System_sleep__I},
    {x1_javaSystemPrintlnName, (void (*)())x1_Java_xeno_vm_System_println__Ljava_lang_String_},
    {x1_javaSystemWaitForName, (void (*)())x1_Java_xeno_vm_System_waitFor__Ljava_lang_Object_},
    {x1_javaSystemMethodSignalName, (void (*)())x1_Java_xeno_vm_System_methodSignal__I},
    {x1_javaThreadCreateName, (void (*)())x1_Java_xeno_vm_Thread_create__},
    {x1_javaThreadSetTargetName, (void (*)())x1_Java_xeno_vm_Thread_setTarget__Ljava_lang_Object_Ljava_lang_String_},
    {x1_javaThreadStartName, (void (*)())x1_Java_xeno_vm_Thread_start__},
    {x1_javaThreadStopName, (void (*)())x1_Java_xeno_vm_Thread_stop__},
    {x1_javaMathRandomName, (void (*)())x1_Java_xeno_vm_Math_random__},
    {x1_javaMathAtan2Name, (void (*)())x1_Java_xeno_vm_Math_atan2__FF},
    {x1_vmMathCosName, (void (*)())x1_Java_xeno_vm_Math_cos__F},
    {x1_vmMathSinName, (void (*)())x1_Java_xeno_vm_Math_sin__F},
    {x1_splineCreateName, (void (*)())x1_Java_xeno_util_Spline_create__},
    {x1_splineSetCtrlVertexName, (void (*)())x1_Java_xeno_util_Spline_setCtrlVertex__aFIII},
    {x1_splineGetValueName, (void (*)())x1_Java_xeno_util_Spline_getValue__I},
    {x1_formatFloatToIntBitsName, (void (*)())x1_Java_xeno_util_Format_floatToIntBits__F},
    {x1_formatIntBitsToFloatName, (void (*)())x1_Java_xeno_util_Format_intBitsToFloat__I},
    {x1_formatToIntName, (void (*)())x1_Java_xeno_util_Format_toInt__Ljava_lang_String_},
    {x1_formatToStringCharName, (void (*)())x1_Java_xeno_util_Format_toString__C},
    {x1_formatToStringFloatName, (void (*)())x1_Java_xeno_util_Format_toString__F},
    {x1_formatToStringIntName, (void (*)())x1_Java_xeno_util_Format_toString__I},
    {x1_formatToStringBoolName, (void (*)())x1_Java_xeno_util_Format_toString__Z},
    {x1_inputCreateName, (void (*)())x1_Java_xeno_util_Input_create__I},
    {x1_inputGetButtonName, (void (*)())x1_Java_xeno_util_Input_getButton__},
    {x1_inputGetEdgeName, (void (*)())x1_Java_xeno_util_Input_getEdge__},
    {x1_inputGetRepeatName, (void (*)())x1_Java_xeno_util_Input_getRepeat__},
    {x1_layoutSetName, (void (*)())x1_Java_xeno_util_Layout_set__Ljava_lang_Object_I},
    {x1_layoutGetManagerName, (void (*)())x1_Java_xeno_util_Layout_getManager__I},
    {x1_runtimeExecBattleName, (void (*)())x1_Java_xeno_util_Runtime_execBattle__II},
    {x1_runtimeGetFlagsName, (void (*)())x1_Java_xeno_util_Runtime_getFlags__II},
    {x1_runtimeSetFlagsName, (void (*)())x1_Java_xeno_util_Runtime_setFlags__III},
    {x1_runtimeSetLocationName, (void (*)())x1_Java_xeno_util_Runtime_setLocation__III},
    {x1_runtimeGetLocationName, (void (*)())x1_Java_xeno_util_Runtime_getLocation__},
    {x1_runtimeSetRegisterName, (void (*)())x1_Java_xeno_util_Runtime_setRegister__II},
    {x1_runtimeGetRegisterName, (void (*)())x1_Java_xeno_util_Runtime_getRegister__I},
    {x1_runtimeGetEntranceName, (void (*)())x1_Java_xeno_util_Runtime_getEntrance__},
    {x1_runtimeSetPlayerControlName, (void (*)())x1_Java_xeno_util_Runtime_setPlayerControl__Z},
    {x1_runtimeSetPlayerMoveParamName, (void (*)())x1_Java_xeno_util_Runtime_setPlayerMoveParam__FFF},
    {x1_runtimeDisableName, (void (*)())x1_Java_xeno_util_Runtime_disable__I},
    {x1_runtimeEnableName, (void (*)())x1_Java_xeno_util_Runtime_enable__I},
    {x1_runtimeGetGameStateName, (void (*)())x1_Java_xeno_util_Runtime_getGameState__},
    {x1_runtimeCaptureEndName, (void (*)())x1_Java_xeno_util_Runtime_CaptureEnd__},
    {x1_runtimeCaptureStartName, (void (*)())x1_Java_xeno_util_Runtime_CaptureStart__Ljava_lang_String_I},
    {x1_runtimeJumpCFName, (void (*)())x1_Java_xeno_util_Runtime_jumpCF__II},
    {x1_runtimeJumpEventName, (void (*)())x1_Java_xeno_util_Runtime_jumpEvent__I},
    {x1_runtimeSetDefocusQuickName, (void (*)())x1_Java_xeno_util_Runtime_setDefocusQuick__IIII},
    {x1_runtimeSetDefocusName, (void (*)())x1_Java_xeno_util_Runtime_setDefocus__IIaI},
    {x1_runtimeSetDefocusParamName, (void (*)())x1_Java_xeno_util_Runtime_setDefocusParam__III},
    {x1_runtimeSetEventTimerName, (void (*)())x1_Java_xeno_util_Runtime_setEventTimer__Ljava_lang_String_I},
    {x1_runtimeSetMapName, (void (*)())x1_Java_xeno_util_Runtime_setMap__II},
    {x1_runtimeSetShootFlagName, (void (*)())x1_Java_xeno_util_Runtime_setShootFlag__Z},
    {x1_runtimeSetShootHeightCheckName, (void (*)())x1_Java_xeno_util_Runtime_setShootHeightCheck__Z},
    {x1_runtimeSetShootIDCheckName, (void (*)())x1_Java_xeno_util_Runtime_setShootIDCheck__Z},
    {x1_runtimeSetShootUwaCheckName, (void (*)())x1_Java_xeno_util_Runtime_setShootUwaCheck__Z},
    {x1_runtimeSetShootRangeName, (void (*)())x1_Java_xeno_util_Runtime_setShootRange__F},
    {x1_runtimeAddItemName, (void (*)())x1_Java_xeno_util_Runtime_addItem__II},
    {x1_runtimeAddItemWinName, (void (*)())x1_Java_xeno_util_Runtime_addItemWin__II},
    {x1_runtimeRemoveItemName, (void (*)())x1_Java_xeno_util_Runtime_removeItem__II},
    {x1_runtimeCheckItemName, (void (*)())x1_Java_xeno_util_Runtime_checkItem__II},
    {x1_runtimeGetItemNameName, (void (*)())x1_Java_xeno_util_Runtime_getItemName__II},
    {x1_runtimeAddGoldName, (void (*)())x1_Java_xeno_util_Runtime_addGold__I},
    {x1_runtimeRemoveGoldName, (void (*)())x1_Java_xeno_util_Runtime_removeGold__I},
    {x1_runtimeCheckGoldName, (void (*)())x1_Java_xeno_util_Runtime_checkGold__},
    {x1_runtimeProgressEffectName, (void (*)())x1_Java_xeno_util_Runtime_progressEffect__I},
    {x1_runtimeEnterShopName, (void (*)())x1_Java_xeno_util_Runtime_enterShop__I},
    {x1_runtimeGetLeaderName, (void (*)())x1_Java_xeno_util_Runtime_getLeader__},
    {x1_runtimeGetPartyDataName, (void (*)())x1_Java_xeno_util_Runtime_getPartyData__I},
    {x1_runtimeSetPartyDataName, (void (*)())x1_Java_xeno_util_Runtime_setPartyData__II},
    {x1_runtimeSetFriendName, (void (*)())x1_Java_xeno_util_Runtime_setFriend__I},
    {x1_runtimeResetFriendName, (void (*)())x1_Java_xeno_util_Runtime_resetFriend__I},
    {x1_runtimeCheckFriendName, (void (*)())x1_Java_xeno_util_Runtime_checkFriend__I},
    {x1_runtimeSetLockPartyName, (void (*)())x1_Java_xeno_util_Runtime_setLockParty__I},
    {x1_runtimeResetLockPartyName, (void (*)())x1_Java_xeno_util_Runtime_resetLockParty__I},
    {x1_runtimeCheckLockPartyName, (void (*)())x1_Java_xeno_util_Runtime_checkLockParty__I},
    {x1_runtimeSetOutFriendName, (void (*)())x1_Java_xeno_util_Runtime_setOutFriend__I},
    {x1_runtimeResetOutFriendName, (void (*)())x1_Java_xeno_util_Runtime_resetOutFriend__I},
    {x1_runtimeCheckOutFriendName, (void (*)())x1_Java_xeno_util_Runtime_checkOutFriend__I},
    {x1_runtimeSetTakeAgwsName, (void (*)())x1_Java_xeno_util_Runtime_setTakeAgws__I},
    {x1_runtimeResetTakeAgwsName, (void (*)())x1_Java_xeno_util_Runtime_resetTakeAgws__I},
    {x1_runtimeCheckTakeAgwsName, (void (*)())x1_Java_xeno_util_Runtime_checkTakeAgws__I},
    {x1_runtimeBattleChangePartyName, (void (*)())x1_Java_xeno_util_Runtime_battleChangeParty__I},
    {x1_runtimeSetIdLightColName, (void (*)())x1_Java_xeno_util_Runtime_setIdLightCol__IIFFF},
    {x1_runtimeSetIdLightDirName, (void (*)())x1_Java_xeno_util_Runtime_setIdLightDir__IIFFF},
    {x1_runtimeSetIdLightVecName, (void (*)())x1_Java_xeno_util_Runtime_setIdLightVec__IIFFF},
    {x1_runtimeSetWindParamName, (void (*)())x1_Java_xeno_util_Runtime_setWindParam__IFFFF},
    {x1_runtimeMpeg2Name, (void (*)())x1_Java_xeno_util_Runtime_mpeg2__Ljava_lang_String_},
    {x1_runtimeMpeg2AfterCrossFadeName, (void (*)())x1_Java_xeno_util_Runtime_mpeg2AfterCrossFade__I},
    {x1_runtimeMailFlagName, (void (*)())x1_Java_xeno_util_Runtime_mailFlag__I},
    {x1_runtimeMailExecName, (void (*)())x1_Java_xeno_util_Runtime_mailExec__I},
    {x1_runtimeMinigameExecName, (void (*)())x1_Java_xeno_util_Runtime_minigameExec__I},
    {x1_runtimeSetMenuLockName, (void (*)())x1_Java_xeno_util_Runtime_setMenuLock__},
    {x1_runtimeEvsSetRetPointName, (void (*)())x1_Java_xeno_util_Runtime_evsSetRetPoint__},
    {x1_runtimeEvsExitName, (void (*)())x1_Java_xeno_util_Runtime_evsExit__},
    {x1_runtimeEtherTecSetName, (void (*)())x1_Java_xeno_util_Runtime_etherTecSet__I},
    {x1_runtimeCharAllRecoveryName, (void (*)())x1_Java_xeno_util_Runtime_charAllRecovery__},
    {x1_runtimeAGWSAllRecoveryName, (void (*)())x1_Java_xeno_util_Runtime_AGWSAllRecovery__},
    {x1_windowGetSignalName, (void (*)())x1_Java_xeno_util_Window_getSignal__},
    {x1_windowSignalName, (void (*)())x1_Java_xeno_util_Window_signal__I},
    {x1_windowClearName, (void (*)())x1_Java_xeno_util_Window_clear__},
    {x1_windowCloseName, (void (*)())x1_Java_xeno_util_Window_close__},
    {x1_windowWaitkeyName, (void (*)())x1_Java_xeno_util_Window_waitkey__I},
    {x1_windowWaitName, (void (*)())x1_Java_xeno_util_Window_wait__I},
    {x1_windowCreateName, (void (*)())x1_Java_xeno_util_Window_create__I},
    {x1_windowSetSizeName, (void (*)())x1_Java_xeno_util_Window_setSize__II},
    {x1_windowSetLocationName, (void (*)())x1_Java_xeno_util_Window_setLocation__II},
    {x1_windowPrintStringName, (void (*)())x1_Java_xeno_util_Window_print__Ljava_lang_String_},
    {x1_windowPrintStringArrayIntName, (void (*)())x1_Java_xeno_util_Window_print__aLjava_lang_String_I},
    {x1_windowSetNameName, (void (*)())x1_Java_xeno_util_Window_setName__Ljava_lang_String_},
    {x1_windowCloseWaitKeyName, (void (*)())x1_Java_xeno_util_Window_closeWaitKey__},
    {x1_menuAddQueryStringName, (void (*)())x1_Java_xeno_util_Menu_addQuery__Ljava_lang_String_},
    {x1_menuAddQueryStringArrayIntName, (void (*)())x1_Java_xeno_util_Menu_addQuery__aLjava_lang_String_I},
    {x1_menuAddItemName, (void (*)())x1_Java_xeno_util_Menu_addItem__Ljava_lang_String_},
    {x1_menuCreateName, (void (*)())x1_Java_xeno_util_Menu_create__},
    {x1_menuGetSelectedName, (void (*)())x1_Java_xeno_util_Menu_getSelected__},
    {x1_menuSetLocationName, (void (*)())x1_Java_xeno_util_Menu_setLocation__II},
    {x1_menuSetVisibleName, (void (*)())x1_Java_xeno_util_Menu_setVisible__Z},
    {x1_menuSetCursorName, (void (*)())x1_Java_xeno_util_Menu_setCursor__I},
    {x1_toolkitGetPeerName, (void (*)())x1_Java_xeno_util_Toolkit_getPeer__Ljava_lang_Object_},
    {x1_toolkitCallName, (void (*)())x1_Java_xeno_util_Toolkit_call__Ljava_lang_Object_Ljava_lang_String_},
    {x1_toolkitLoadResourceObjectIntName, (void (*)())x1_Java_xeno_util_Toolkit_loadResource__Ljava_lang_Object_I},
    {x1_toolkitLoadResourceStringName, (void (*)())x1_Java_xeno_util_Toolkit_loadResource__Ljava_lang_String_},
    {x1_toolkitLoadResourceObjectObjectIntName,
     (void (*)())x1_Java_xeno_util_Toolkit_loadResource__Ljava_lang_Object_Ljava_lang_Object_I},
    {x1_toolkitLoadResourceObjectIntIntName, (void (*)())x1_Java_xeno_util_Toolkit_loadResource__Ljava_lang_Object_II},
    {x1_toolkitPeerSetGroupName, (void (*)())x1_Java_xeno_util_Toolkit_peerSetGroup__II},
    {x1_soundSequencePlayIntName, (void (*)())x1_Java_xeno_Sound_sequencePlay__I},
    {x1_soundSequencePlayIntIntName, (void (*)())x1_Java_xeno_Sound_sequencePlay__II},
    {x1_soundSequenceStopIntName, (void (*)())x1_Java_xeno_Sound_sequenceStop__I},
    {x1_soundSequenceStopIntIntName, (void (*)())x1_Java_xeno_Sound_sequenceStop__II},
    {x1_soundEffectPlayName, (void (*)())x1_Java_xeno_Sound_effectPlay__III},
    {x1_soundEffectStopName, (void (*)())x1_Java_xeno_Sound_effectStop__I},
    {x1_soundStreamPlayName, (void (*)())x1_Java_xeno_Sound_streamPlay__IIII},
    {x1_movieInitName, (void (*)())x1_Java_xeno_Movie_init__I},
    {x1_movieStartName, (void (*)())x1_Java_xeno_Movie_start__I},
    {x1_movieStopName, (void (*)())x1_Java_xeno_Movie_stop__},
    {x1_movieUpdateName, (void (*)())x1_Java_xeno_Movie_update__},
    {x1_playControlCreateName, (void (*)())x1_Java_xeno_PlayControl_create__},
    {x1_playControlGetSignalName, (void (*)())x1_Java_xeno_PlayControl_getSignal__},
    {x1_playControlSignalName, (void (*)())x1_Java_xeno_PlayControl_signal__I},
    {x1_playControlInitIntIntName, (void (*)())x1_Java_xeno_PlayControl_init__II},
    {x1_playControlInitIntIntIntIntFloatName, (void (*)())x1_Java_xeno_PlayControl_init__IIIIF},
    {x1_playControlLoadCameraObjName, (void (*)())x1_Java_xeno_PlayControl_loadCamera__Ljava_lang_Object_},
    {x1_playControlLoadTimeChartObjName, (void (*)())x1_Java_xeno_PlayControl_loadTimeChart__Ljava_lang_Object_},
    {x1_playControlStartName, (void (*)())x1_Java_xeno_PlayControl_start__},
    {x1_playControlStopName, (void (*)())x1_Java_xeno_PlayControl_stop__},
    {x1_playControlSetObserverIIObjStrName,
     (void (*)())x1_Java_xeno_PlayControl_setObserver__IILjava_lang_Object_Ljava_lang_String_},
    {x1_playControlSetObserverIStrObjStrName,
     (void (*)())x1_Java_xeno_PlayControl_setObserver__ILjava_lang_String_Ljava_lang_Object_Ljava_lang_String_},
    {x1_playControlGetParamsName, (void (*)())x1_Java_xeno_PlayControl_getParams__},
    {x1_effectCallIName, (void (*)())x1_Java_xeno_Effect_call__I},
    {x1_effectDispZName, (void (*)())x1_Java_xeno_Effect_disp__Z},
    {x1_effectSetScaleFFFName, (void (*)())x1_Java_xeno_Effect_setScale__FFF},
    {x1_effectGetScaleName, (void (*)())x1_Java_xeno_Effect_getScale__},
    {x1_effectGetTranslateName, (void (*)())x1_Java_xeno_Effect_getTranslate__},
    {x1_effectSetTranslateName, (void (*)())x1_Java_xeno_Effect_setTranslate__},
    {x1_effectGetRotateName, (void (*)())x1_Java_xeno_Effect_getRotate__},
    {x1_effectSetRotateName, (void (*)())x1_Java_xeno_Effect_setRotate__},
    {x1_effectSetCasterChrName, (void (*)())x1_Java_xeno_Effect_setCaster__Lxeno_Chr_},
    {x1_effectSetTargetChrName, (void (*)())x1_Java_xeno_Effect_setTarget__Lxeno_Chr_},
    {x1_effectSetCasterUnitName, (void (*)())x1_Java_xeno_Effect_setCaster__Lxeno_Unit_},
    {x1_effectSetTargetUnitName, (void (*)())x1_Java_xeno_Effect_setTarget__Lxeno_Unit_},
    {x1_effectSetTransOffsetFFFName, (void (*)())x1_Java_xeno_Effect_setTransOffset__FFF},
    {x1_effectGetForceLoopName, (void (*)())x1_Java_xeno_Effect_getForceLoop__},
    {x1_effectSetForceLoopZName, (void (*)())x1_Java_xeno_Effect_setForceLoop__Z},
    {x1_effectGetClipName, (void (*)())x1_Java_xeno_Effect_getClip__},
    {x1_effectSetClipZName, (void (*)())x1_Java_xeno_Effect_setClip__Z},
    {x1_effectClearEffectName, (void (*)())x1_Java_xeno_Effect_clearEffect__},
    {x1_effectSetMotionZName, (void (*)())x1_Java_xeno_Effect_setMotion__Z},
    {x1_effectNoAttachZName, (void (*)())x1_Java_xeno_Effect_noAttach__Z},
    {x1_cameraGetRotateXName, (void (*)())x1_Java_xeno_Camera_getRotateX__},
    {x1_cameraGetRotateYName, (void (*)())x1_Java_xeno_Camera_getRotateY__},
    {x1_cameraGetRotateZName, (void (*)())x1_Java_xeno_Camera_getRotateZ__},
    {x1_cameraGetTranslateXName, (void (*)())x1_Java_xeno_Camera_getTranslateX__},
    {x1_cameraGetTranslateYName, (void (*)())x1_Java_xeno_Camera_getTranslateY__},
    {x1_cameraGetTranslateZName, (void (*)())x1_Java_xeno_Camera_getTranslateZ__},
    {x1_cameraFovSPLArrFIName, (void (*)())x1_Java_xeno_Camera_fovSPL__aFI},
    {x1_cameraChangeName, (void (*)())x1_Java_xeno_Camera_change__},
    {x1_cameraRotateSPLArrFIName, (void (*)())x1_Java_xeno_Camera_rotateSPL__aFI},
    {x1_cameraRotateSPLArrFIIIName, (void (*)())x1_Java_xeno_Camera_rotateSPL__aFIII},
    {x1_cameraSetActiveZName, (void (*)())x1_Java_xeno_Camera_setActive__Z},
    {x1_cameraCreateIName, (void (*)())x1_Java_xeno_Camera_create__I},
    {x1_cameraTransCNSObjFFFName, (void (*)())x1_Java_xeno_Camera_transCNS__Ljava_lang_Object_FFF},
    {x1_cameraTransSPLArrFIName, (void (*)())x1_Java_xeno_Camera_transSPL__aFI},
    {x1_cameraTransSPLArrFIIIName, (void (*)())x1_Java_xeno_Camera_transSPL__aFIII},
    {x1_cameraViewCNSObjFFFName, (void (*)())x1_Java_xeno_Camera_viewCNS__Ljava_lang_Object_FFF},
    {x1_cameraViewSPLArrFIName, (void (*)())x1_Java_xeno_Camera_viewSPL__aFI},
    {x1_cameraViewSPLArrFIIIName, (void (*)())x1_Java_xeno_Camera_viewSPL__aFIII},
    {x1_cameraRollSPLArrFIName, (void (*)())x1_Java_xeno_Camera_rollSPL__aFI},
    {x1_cameraSetRotateFFFName, (void (*)())x1_Java_xeno_Camera_setRotate__FFF},
    {x1_cameraSetRollFName, (void (*)())x1_Java_xeno_Camera_setRoll__F},
    {x1_cameraSetTranslateFFFName, (void (*)())x1_Java_xeno_Camera_setTranslate__FFF},
    {x1_cameraSetFovFName, (void (*)())x1_Java_xeno_Camera_setFov__F},
    {x1_cameraGetFovName, (void (*)())x1_Java_xeno_Camera_getFov__},
    {x1_cameraSetViewFFFName, (void (*)())x1_Java_xeno_Camera_setView__FFF},
    {x1_cameraStartIObjName, (void (*)())x1_Java_xeno_Camera_start__ILjava_lang_Object_},
    {x1_cameraSetCFAngleIFFFFName, (void (*)())x1_Java_xeno_Camera_setCFAngle__IFFFF},
    {x1_cameraSetCFAnglePersIFFFFFName, (void (*)())x1_Java_xeno_Camera_setCFAnglePers__IFFFFF},
    {x1_cameraSetCFHokanIFFName, (void (*)())x1_Java_xeno_Camera_setCFHokan__IFF},
    {x1_cameraSetCFLockIIFFFName, (void (*)())x1_Java_xeno_Camera_setCFLock__IIFFF},
    {x1_cameraSetCFOffsetIFFFIFIFName, (void (*)())x1_Java_xeno_Camera_setCFOffset__IFFFIFIF},
    {x1_cameraSetModeIName, (void (*)())x1_Java_xeno_Camera_setMode__I},
    {x1_cameraGetModeName, (void (*)())x1_Java_xeno_Camera_getMode__},
    {x1_cameraSetCFPedestalIFFFFFFFFName, (void (*)())x1_Java_xeno_Camera_setCFPedestal__IFFFFFFFF},
    {x1_cameraSetCFPedestalHokanIIName, (void (*)())x1_Java_xeno_Camera_setCFPedestalHokan__II},
    {x1_cameraChangeIDIIIName, (void (*)())x1_Java_xeno_Camera_changeID__III},
    {x1_cameraSetFogIFFFFIIIIName, (void (*)())x1_Java_xeno_Camera_setFog__IFFFFIIII},
    {x1_cameraResetFogIName, (void (*)())x1_Java_xeno_Camera_resetFog__I},
    {x1_cameraSetClipRangeFFName, (void (*)())x1_Java_xeno_Camera_setClipRange__FF},
    {x1_lightSetColorFFFName, (void (*)())x1_Java_xeno_Light_setColor__FFF},
    {x1_lightSetDirectionFFFName, (void (*)())x1_Java_xeno_Light_setDirection__FFF},
    {x1_lightSetDirection2FFFName, (void (*)())x1_Java_xeno_Light_setDirection2__FFF},
    {x1_lightSetGlobalPointLightColIFFFName, (void (*)())x1_Java_xeno_Light_setGlobalPointLightCol__IFFF},
    {x1_lightSetGlobalPointLightPosIFFFName, (void (*)())x1_Java_xeno_Light_setGlobalPointLightPos__IFFF},
    {x1_lightSetGlobalPointLightResetName, (void (*)())x1_Java_xeno_Light_setGlobalPointLightReset__},
    {x1_chrGetPlayerName, (void (*)())x1_Java_xeno_Chr_getPlayer__},
    {x1_chrSetPlayerName, (void (*)())x1_Java_xeno_Chr_setPlayer__},
    {x1_chrMoveIFFZName, (void (*)())x1_Java_xeno_Chr_move__IFFZ},
    {x1_chrMoveFFFZName, (void (*)())x1_Java_xeno_Chr_move__FFFZ},
    {x1_chrMoveIObjZName, (void (*)())x1_Java_xeno_Chr_move__ILjava_lang_Object_Z},
    {x1_chrMoveObjFZName, (void (*)())x1_Java_xeno_Chr_move__Ljava_lang_Object_FZ},
    {x1_chrMoveSplineIZName, (void (*)())x1_Java_xeno_Chr_move__Lxeno_util_Spline_IZ},
    {x1_chrRotateSplineIZName, (void (*)())x1_Java_xeno_Chr_rotate__Lxeno_util_Spline_IZ},
    {x1_chrRotXFFZName, (void (*)())x1_Java_xeno_Chr_rotX__FFZ},
    {x1_chrRotXIFZName, (void (*)())x1_Java_xeno_Chr_rotX__IFZ},
    {x1_chrRotXIObjZName, (void (*)())x1_Java_xeno_Chr_rotX__ILjava_lang_Object_Z},
    {x1_chrRotXObjFZName, (void (*)())x1_Java_xeno_Chr_rotX__Ljava_lang_Object_FZ},
    {x1_chrRotYFFZName, (void (*)())x1_Java_xeno_Chr_rotY__FFZ},
    {x1_chrRotYIFZName, (void (*)())x1_Java_xeno_Chr_rotY__IFZ},
    {x1_chrRotYIObjZName, (void (*)())x1_Java_xeno_Chr_rotY__ILjava_lang_Object_Z},
    {x1_chrRotYObjFZName, (void (*)())x1_Java_xeno_Chr_rotY__Ljava_lang_Object_FZ},
    {x1_chrRotZFFZName, (void (*)())x1_Java_xeno_Chr_rotZ__FFZ},
    {x1_chrRotZIFZName, (void (*)())x1_Java_xeno_Chr_rotZ__IFZ},
    {x1_chrRotZIObjZName, (void (*)())x1_Java_xeno_Chr_rotZ__ILjava_lang_Object_Z},
    {x1_chrRotZObjFZName, (void (*)())x1_Java_xeno_Chr_rotZ__Ljava_lang_Object_FZ},
    {x1_chrStartIObjName, (void (*)())x1_Java_xeno_Chr_start__ILjava_lang_Object_},
    {x1_chrStopName, (void (*)())x1_Java_xeno_Chr_stop__},
    {x1_chrMtnIIIIIFZName, (void (*)())x1_Java_xeno_Chr_mtn__IIIIIFZ},
    {x1_chrMtnIIFZName, (void (*)())x1_Java_xeno_Chr_mtn__IIFZ},
    {x1_chrSignalIName, (void (*)())x1_Java_xeno_Chr_signal__I},
    {x1_chrGetSignalName, (void (*)())x1_Java_xeno_Chr_getSignal__},
    {x1_chrSetRotateName, (void (*)())x1_Java_xeno_Chr_setRotate__},
    {x1_chrSetTranslateName, (void (*)())x1_Java_xeno_Chr_setTranslate__},
    {x1_chrGetRotateName, (void (*)())x1_Java_xeno_Chr_getRotate__},
    {x1_chrGetTranslateName, (void (*)())x1_Java_xeno_Chr_getTranslate__},
    {x1_chrSetVisibleZName, (void (*)())x1_Java_xeno_Chr_setVisible__Z},
    {x1_chrSetVisibleIZName, (void (*)())x1_Java_xeno_Chr_setVisible__IZ},
    {x1_chrSetCollisionZName, (void (*)())x1_Java_xeno_Chr_setCollision__Z},
    {x1_chrSetHandIName, (void (*)())x1_Java_xeno_Chr_setHand__I},
    {x1_chrSetArgsIIIName, (void (*)())x1_Java_xeno_Chr_setArgs__III},
    {x1_chrGetArgsIIName, (void (*)())x1_Java_xeno_Chr_getArgs__II},
    {x1_chrSetArgsIObjIName, (void (*)())x1_Java_xeno_Chr_setArgs__ILjava_lang_Object_I},
    {x1_chrGetSerialName, (void (*)())x1_Java_xeno_Chr_getSerial__},
    {x1_chrGetStateName, (void (*)())x1_Java_xeno_Chr_getState__},
    {x1_chrMtnGetRootIVec4fName, (void (*)())x1_Java_xeno_Chr_mtnGetRoot__ILxeno_util_Vector4f_},
    {x1_chrSetScaleFFFName, (void (*)())x1_Java_xeno_Chr_setScale__FFF},
    {x1_chrGetScaleName, (void (*)())x1_Java_xeno_Chr_getScale__},
    {x1_chrScaleSplineIZName, (void (*)())x1_Java_xeno_Chr_scale__Lxeno_util_Spline_IZ},
    {x1_chrSclXFFZName, (void (*)())x1_Java_xeno_Chr_sclX__FFZ},
    {x1_chrSclXIFZName, (void (*)())x1_Java_xeno_Chr_sclX__IFZ},
    {x1_chrSclYFFZName, (void (*)())x1_Java_xeno_Chr_sclY__FFZ},
    {x1_chrSclYIFZName, (void (*)())x1_Java_xeno_Chr_sclY__IFZ},
    {x1_chrSclZFFZName, (void (*)())x1_Java_xeno_Chr_sclZ__FFZ},
    {x1_chrSclZIFZName, (void (*)())x1_Java_xeno_Chr_sclZ__IFZ},
    {x1_chrRotCNSIObjName, (void (*)())x1_Java_xeno_Chr_rotCNS__ILjava_lang_Object_},
    {x1_chrRotCNSIFFFName, (void (*)())x1_Java_xeno_Chr_rotCNS__IFFF},
    {x1_chrSetRotCNSParamIFFFFFName, (void (*)())x1_Java_xeno_Chr_setRotCNSParam__IFFFFF},
    {x1_chrRelaxIIName, (void (*)())x1_Java_xeno_Chr_relax__II},
    {x1_chrGetFlagsName, (void (*)())x1_Java_xeno_Chr_getFlags__},
    {x1_chrSetFlagsIName, (void (*)())x1_Java_xeno_Chr_setFlags__I},
    {x1_chrSetEdgeFallIName, (void (*)())x1_Java_xeno_Chr_setEdgeFall__I},
    {x1_chrSetShadowIIName, (void (*)())x1_Java_xeno_Chr_setShadow__II},
    {x1_chrSetShadowArrBName, (void (*)())x1_Java_xeno_Chr_setShadow__aB},
    {x1_chrSetIDName, (void (*)())x1_Java_xeno_Chr_setID__I},
    {x1_chrSetElevatorModeName, (void (*)())x1_Java_xeno_Chr_setElevatorMode__I},
    {x1_chrSetParentName, (void (*)())x1_Java_xeno_Chr_setParent__Lxeno_Chr_III},
    {x1_chrSetMotionFlagsName, (void (*)())x1_Java_xeno_Chr_setMotionFlags__IZ},
    {x1_chrSetFilterName, (void (*)())x1_Java_xeno_Chr_setFilter__I},
    {x1_chrSetFilterParamName, (void (*)())x1_Java_xeno_Chr_setFilterParam__aF},
    {x1_chrSetClipName, (void (*)())x1_Java_xeno_Chr_setClip__I},
    {x1_chrSetSymmetryYName, (void (*)())x1_Java_xeno_Chr_setSymmetryY__I},
    {x1_chrSetSortOffsetName, (void (*)())x1_Java_xeno_Chr_setSortOffset__F},
    {x1_chrSetPointLightColName, (void (*)())x1_Java_xeno_Chr_setPointLightCol__IFFF},
    {x1_chrSetPointLightPosName, (void (*)())x1_Java_xeno_Chr_setPointLightPos__IFFF},
    {x1_chrSetPointLightResetName, (void (*)())x1_Java_xeno_Chr_setPointLightReset__},
    {x1_chrTalktoName, (void (*)())x1_Java_xeno_Chr_talkto__Ljava_lang_String_},
    {x1_chrTouchtoName, (void (*)())x1_Java_xeno_Chr_touchto__Ljava_lang_String_},
    {x1_chrChildGetPeerName, (void (*)())x1_Java_xeno_Chr_childGetPeer__II},
    {x1_chrSetPeerName, (void (*)())x1_Java_xeno_Chr_setPeer__Ljava_lang_Object_},
    {x1_chrDispRadarName, (void (*)())x1_Java_xeno_Chr_dispRadar__Z},
    {x1_chrLookCameraName, (void (*)())x1_Java_xeno_Chr_look_camera__},
    {x1_chrLookCharName, (void (*)())x1_Java_xeno_Chr_look_char__Ljava_lang_Object_},
    {x1_chrLookUnitName, (void (*)())x1_Java_xeno_Chr_look_unit__Ljava_lang_Object_},
    {x1_chrLookDefaultName, (void (*)())x1_Java_xeno_Chr_look_default__},
    {x1_chrLookPointName, (void (*)())x1_Java_xeno_Chr_look_point__FFF},
    {x1_chrLookEyeSetName, (void (*)())x1_Java_xeno_Chr_look_eye_set__FF},
    {x1_chrLookEyeControlName, (void (*)())x1_Java_xeno_Chr_look_eye_control__I},
    {x1_chrLookSpeedName, (void (*)())x1_Java_xeno_Chr_look_speed__F},
    {x1_chrLookEyeSpeedName, (void (*)())x1_Java_xeno_Chr_look_eye_speed__F},
    {x1_chrRenderCommandName, (void (*)())x1_Java_xeno_Chr_renderCommand__I},
    {x1_chrShadowClipScaleName, (void (*)())x1_Java_xeno_Chr_shadow_clip_scale__F},
    {x1_chrShadowMapIdName, (void (*)())x1_Java_xeno_Chr_shadow_map_id__I},
    {x1_chrShadowMapResetName, (void (*)())x1_Java_xeno_Chr_shadow_map_reset__},
    {x1_chrHairStopName, (void (*)())x1_Java_xeno_Chr_hairStop__II},
    {x1_chrPixelAlphaName, (void (*)())x1_Java_xeno_Chr_pixelAlpha__I},
    {x1_chrPixelAlphaPartsName, (void (*)())x1_Java_xeno_Chr_pixelAlphaParts__II},
    {x1_chrPixelAlphaPartsResetName, (void (*)())x1_Java_xeno_Chr_pixelAlphaPartsReset__},
    {x1_chrSetMotNoUpdateName, (void (*)())x1_Java_xeno_Chr_setMotNoUpdate__I},
    {x1_chrSetWeaponRName, (void (*)())x1_Java_xeno_Chr_setWeaponR__Lxeno_Chr_},
    {x1_chrResetWeaponRName, (void (*)())x1_Java_xeno_Chr_resetWeaponR__Lxeno_Chr_},
    {x1_chrResetHandName, (void (*)())x1_Java_xeno_Chr_resetHand__},
    {x1_chrResetEnvName, (void (*)())x1_Java_xeno_Chr_resetEnv__},
    {x1_chrIgnoreShapeName, (void (*)())x1_Java_xeno_Chr_ignoreShape__I},
    {x1_unitRotYCNSObjIntFloatFloatFloatName, (void (*)())x1_Java_xeno_Unit_rotYCNS__Ljava_lang_Object_IFFF},
    {x1_unitTransCNSObjIntFloatFloatFloatName, (void (*)())x1_Java_xeno_Unit_transCNS__Ljava_lang_Object_IFFF},
    {x1_unitGetRotateName, (void (*)())x1_Java_xeno_Unit_getRotate__},
    {x1_unitGetSignalName, (void (*)())x1_Java_xeno_Unit_getSignal__},
    {x1_unitGetTranslateName, (void (*)())x1_Java_xeno_Unit_getTranslate__},
    {x1_unitInvalidateName, (void (*)())x1_Java_xeno_Unit_invalidate__},
    {x1_unitMoveFloatFloatFloatBoolName, (void (*)())x1_Java_xeno_Unit_move__FFFZ},
    {x1_unitMoveIntFloatFloatBoolName, (void (*)())x1_Java_xeno_Unit_move__IFFZ},
    {x1_unitMoveSplineIntBoolName, (void (*)())x1_Java_xeno_Unit_move__Lxeno_util_Spline_IZ},
    {x1_unitRotateSplineIntBoolName, (void (*)())x1_Java_xeno_Unit_rotate__Lxeno_util_Spline_IZ},
    {x1_unitMoveIntObjBoolName, (void (*)())x1_Java_xeno_Unit_move__ILjava_lang_Object_Z},
    {x1_unitMoveObjFloatBoolName, (void (*)())x1_Java_xeno_Unit_move__Ljava_lang_Object_FZ},
    {x1_unitMtnIntIntFloatBoolName, (void (*)())x1_Java_xeno_Unit_mtn__IIFZ},
    {x1_unitMtnIntIntIntIntIntFloatBoolName, (void (*)())x1_Java_xeno_Unit_mtn__IIIIIFZ},
    {x1_unitRotXFloatFloatBoolName, (void (*)())x1_Java_xeno_Unit_rotX__FFZ},
    {x1_unitRotXIntFloatBoolName, (void (*)())x1_Java_xeno_Unit_rotX__IFZ},
    {x1_unitRotXIntObjBoolName, (void (*)())x1_Java_xeno_Unit_rotX__ILjava_lang_Object_Z},
    {x1_unitRotXObjFloatBoolName, (void (*)())x1_Java_xeno_Unit_rotX__Ljava_lang_Object_FZ},
    {x1_unitRotYFloatFloatBoolName, (void (*)())x1_Java_xeno_Unit_rotY__FFZ},
    {x1_unitRotYIntFloatBoolName, (void (*)())x1_Java_xeno_Unit_rotY__IFZ},
    {x1_unitRotYIntObjBoolName, (void (*)())x1_Java_xeno_Unit_rotY__ILjava_lang_Object_Z},
    {x1_unitRotYObjFloatBoolName, (void (*)())x1_Java_xeno_Unit_rotY__Ljava_lang_Object_FZ},
    {x1_unitRotZFloatFloatBoolName, (void (*)())x1_Java_xeno_Unit_rotZ__FFZ},
    {x1_unitRotZIntFloatBoolName, (void (*)())x1_Java_xeno_Unit_rotZ__IFZ},
    {x1_unitRotZIntObjBoolName, (void (*)())x1_Java_xeno_Unit_rotZ__ILjava_lang_Object_Z},
    {x1_unitRotZObjFloatBoolName, (void (*)())x1_Java_xeno_Unit_rotZ__Ljava_lang_Object_FZ},
    {x1_unitScaleSplineIntBoolName, (void (*)())x1_Java_xeno_Unit_scale__Lxeno_util_Spline_IZ},
    {x1_unitSclXFloatFloatBoolName, (void (*)())x1_Java_xeno_Unit_sclX__FFZ},
    {x1_unitSclXIntFloatBoolName, (void (*)())x1_Java_xeno_Unit_sclX__IFZ},
    {x1_unitSclYFloatFloatBoolName, (void (*)())x1_Java_xeno_Unit_sclY__FFZ},
    {x1_unitSclYIntFloatBoolName, (void (*)())x1_Java_xeno_Unit_sclY__IFZ},
    {x1_unitSclZFloatFloatBoolName, (void (*)())x1_Java_xeno_Unit_sclZ__FFZ},
    {x1_unitSclZIntFloatBoolName, (void (*)())x1_Java_xeno_Unit_sclZ__IFZ},
    {x1_unitSetCollisionName, (void (*)())x1_Java_xeno_Unit_setCollision__Z},
    {x1_unitSetRotateName, (void (*)())x1_Java_xeno_Unit_setRotate__},
    {x1_unitSetTranslateName, (void (*)())x1_Java_xeno_Unit_setTranslate__},
    {x1_unitSetVisibleIntBoolName, (void (*)())x1_Java_xeno_Unit_setVisible__IZ},
    {x1_unitSetVisibleBoolName, (void (*)())x1_Java_xeno_Unit_setVisible__Z},
    {x1_unitSignalName, (void (*)())x1_Java_xeno_Unit_signal__I},
    {x1_unitStartName, (void (*)())x1_Java_xeno_Unit_start__ILjava_lang_Object_},
    {x1_unitStopName, (void (*)())x1_Java_xeno_Unit_stop__},
    {x1_unitValidateName, (void (*)())x1_Java_xeno_Unit_validate__},
    {x1_unitSetParentName, (void (*)())x1_Java_xeno_Unit_setParent__Ljava_lang_Object_I},
    {x1_unitSetArgsIntIntIntName, (void (*)())x1_Java_xeno_Unit_setArgs__III},
    {x1_unitGetArgsName, (void (*)())x1_Java_xeno_Unit_getArgs__II},
    {x1_unitSetArgsIntObjIntName, (void (*)())x1_Java_xeno_Unit_setArgs__ILjava_lang_Object_I},
    {x1_unitSetArgsIntIntIntIntIntName, (void (*)())x1_Java_xeno_Unit_setArgs__IIIII},
    {x1_unitGetScaleName, (void (*)())x1_Java_xeno_Unit_getScale__},
    {x1_unitSetScaleName, (void (*)())x1_Java_xeno_Unit_setScale__FFF},
    {x1_unitGetSerialName, (void (*)())x1_Java_xeno_Unit_getSerial__},
    {x1_unitMtnSetMaskName, (void (*)())x1_Java_xeno_Unit_mtnSetMask__I},
    {x1_unitMtnGetRootName, (void (*)())x1_Java_xeno_Unit_mtnGetRoot__ILxeno_util_Vector4f_},
    {x1_unitGetStateName, (void (*)())x1_Java_xeno_Unit_getState__},
    {x1_unitGetPivotName, (void (*)())x1_Java_xeno_Unit_getPivot__Lxeno_util_Vector4f_},
    {x1_unitSetPivotName, (void (*)())x1_Java_xeno_Unit_setPivot__FFF},
    {x1_unitGetAxisName, (void (*)())x1_Java_xeno_Unit_getAxis__Lxeno_util_Vector4f_},
    {x1_unitSetAxisName, (void (*)())x1_Java_xeno_Unit_setAxis__FFFF},
    {x1_unitSuspendName, (void (*)())x1_Java_xeno_Unit_suspend__I},
    {x1_unitResumeName, (void (*)())x1_Java_xeno_Unit_resume__I},
    {x1_unitInitElevatorFuncName, (void (*)())x1_Java_xeno_Unit_initElevatorFunc__},
    {x1_unitMapShadowName, (void (*)())x1_Java_xeno_Unit_map_shadow__I},
    {x1_unitRenderCommandName, (void (*)())x1_Java_xeno_Unit_renderCommand__I},
    {x1_unitSetFilterName, (void (*)())x1_Java_xeno_Unit_setFilter__I},
    {x1_unitSetFilterParamName, (void (*)())x1_Java_xeno_Unit_setFilterParam__aF},
    {x1_unitSetShadowName, (void (*)())x1_Java_xeno_Unit_setShadow__II},
    {x1_unitShadowClipScaleName, (void (*)())x1_Java_xeno_Unit_shadow_clip_scale__F},
    {x1_unitShadowMapIdName, (void (*)())x1_Java_xeno_Unit_shadow_map_id__I},
    {x1_unitShadowMapResetName, (void (*)())x1_Java_xeno_Unit_shadow_map_reset__},
    {x1_unitSetSortOffsetName, (void (*)())x1_Java_xeno_Unit_setSortOffset__F},
    {x1_unitSetClipName, (void (*)())x1_Java_xeno_Unit_setClip__I},
    {x1_unitSetMonitorPrioName, (void (*)())x1_Java_xeno_Unit_setMonitorPrio__I},
    {x1_sceneStartName, (void (*)())x1_Java_xeno_Scene_start__ILjava_lang_Object_},
    {x1_sceneStopName, (void (*)())x1_Java_xeno_Scene_stop__},
    {x1_stageStartName, (void (*)())x1_Java_xeno_Stage_start__ILjava_lang_Object_},
    {x1_stageStopName, (void (*)())x1_Java_xeno_Stage_stop__},
    {x1_stagePlayName, (void (*)())x1_Java_xeno_Stage_play__Ljava_lang_String_},
    {x1_stageSetPartsLastName, (void (*)())x1_Java_xeno_Stage_setPartsLast__I},
    {x1_stageSetPartsLastResetName, (void (*)())x1_Java_xeno_Stage_setPartsLastReset__},
    {x1_stageSetColorName, (void (*)())x1_Java_xeno_Stage_setColor__FFF},
    {x1_stageSetFadeName, (void (*)())x1_Java_xeno_Stage_setFade__IIFFF},
    {x1_stageSetEventFadeName, (void (*)())x1_Java_xeno_Stage_setEventFade__IFFFIFFF},
    {x1_stageSetFrameRenderName, (void (*)())x1_Java_xeno_Stage_setFrameRender__II},
    {x1_stageSetFadeCancelName, (void (*)())x1_Java_xeno_Stage_setFadeCancel__I},
    {x1_stageSetVisibleName, (void (*)())x1_Java_xeno_Stage_setVisible__IZ},
    {x1_stageSetCfbgName, (void (*)())x1_Java_xeno_Stage_setCFBG__II_F},
    {x1_stageSetEffectRenderName, (void (*)())x1_Java_xeno_Stage_setEffectRender__I},
    {x1_stageRenderCommandName, (void (*)())x1_Java_xeno_Stage_renderCommand__I},
    {x1_stageSetBgColorName, (void (*)())x1_Java_xeno_Stage_setBgColor__FFF},
    {x1_stageSetBgClipName, (void (*)())x1_Java_xeno_Stage_setBgClip__I},
    {x1_stageClrBackBufferName, (void (*)())x1_Java_xeno_Stage_clrBackBuffer__},
    {0x00000000, (void (*)())0x00000000},
};

static int s_nMpeg2ReserveCrossFade = 0;

static char base_1[18] = "data\\movie\\mpeg2\\";

static char ext_2_004DC078[5] = ".pss";

/* The script VM's 32-entry general register file, indexed with the low 5
   bits of the requested register number (VMRegister[index & 0x1F]). */
int x1_VMRegister[32];

static DeferredJumpCall args_jump;

static __inline__ unsigned short *runtime_party_id_table(void) {
    static unsigned short tbl[] = {0x0003, 0x0002, 0x0001, 0x0007, 0x0006, 0x0004, 0x0005, 0x0127, 0x0128,
                                   0x010C, 0x0120, 0x0121, 0xF013, 0xF014, 0xF015, 0xF016, 0x2001, 0x2002,
                                   0x2003, 0x2004, 0x2005, 0x2006, 0x2101, 0x2102, 0x2103, 0x2104, 0x2105,
                                   0x210A, 0x2201, 0xF014, 0xF015, 0xF016, 0};
    return tbl;
}

/*
 * Native for Runtime.execBattle(int, int): saves the game state, passes the first
 * argument to func_00A0B728 and the second to func_00A0B708, re-initializes the
 * scene and actors, applies the fade mask, then restores the game state.
 */
void x1_Java_xeno_util_Runtime_execBattle__II(JThread *thread, VMSlot *arguments, VMSlot *result) {
    x1_xglFontLoad(1, 0);
    x1_GameStateSave();
    X1_OVERLAY_CALL(1, x1_mapNoSet)(arguments[0].i);
    X1_OVERLAY_CALL(1, x1_monsSetNoSet)(arguments[1].i);
    X1_OVERLAY_CALL(1, x1_battleProc)();
    x1_ACT_resourceInit();
    x1_ACT_initScene();
    x1_ACT_initMTNResource();
    x1_nmlModelSetFadeIn((int)x1_GameLoopState.fade_in.frames, 0);
    x1_FX_ScreenMask(0,
                  0x7F000000 + ((int)(x1_GameLoopState.fade_in.color[0] * 127.0f) << 16) +
                      ((int)(x1_GameLoopState.fade_in.color[1] * 127.0f) << 8) + (int)(x1_GameLoopState.fade_in.color[2] * 127.0f),
                  (int)x1_GameLoopState.fade_in.frames, 3);
    x1_GameStateRestore();
}

/*
 * Whether a field of `bit_count` bits at `bit_offset` lies inside the story flag area
 * (RUNTIME_FLAG_BITS bits). The original passed the script's numbers to xglFlags unchecked,
 * so a script with a bad offset read or wrote outside the save block. Here the call is
 * reported and does nothing. A count of 0 to 32 is accepted: a count of 32 gives the field
 * mask 0 in the game's flag functions, as it did on the original console.
 */
static int runtimeFlagFieldOk(const char *native, int bit_offset, int bit_count) {
    if (bit_offset < 0 || bit_count < 0 || bit_count > RUNTIME_FLAG_MAX_WIDTH ||
        bit_offset > RUNTIME_FLAG_BITS - bit_count) {
        x1_script_fault("Runtime.%s of the flag field at bit %d, %d bits wide, outside the flag area", native,
                        bit_offset, bit_count);
        return 0;
    }
    return 1;
}

/* Native for Runtime.getFlags(int bit offset, int bit count): the field of the story flags. */
void x1_Java_xeno_util_Runtime_getFlags__II(JThread *thread, VMSlot *arguments, VMSlot *result) {
    if (!runtimeFlagFieldOk("getFlags", arguments[0].i, arguments[1].i)) {
        result->i = 0;
        return;
    }
    result->i = x1_xglFlagsGet(arguments[0].i, arguments[1].i);
}

/* Native for Runtime.setFlags(int bit offset, int bit count, int value): stores the field. */
void x1_Java_xeno_util_Runtime_setFlags__III(JThread *thread, VMSlot *arguments, VMSlot *result) {
    if (!runtimeFlagFieldOk("setFlags", arguments[0].i, arguments[1].i)) {
        return;
    }
    x1_xglFlagsSet(arguments[0].i, arguments[1].i, arguments[2].i);
}

/*
 * Native for Runtime.setLocation(int, int, int). With a non-zero third argument
 * and a task scheduler present, loads the map and blocks the thread: resume_frames
 * takes frame_depth and RUNTIME_THREAD_BLOCK_FLAGS are set. Otherwise changes the map at once.
 */
void x1_Java_xeno_util_Runtime_setLocation__III(JThread *thread, VMSlot *arguments, VMSlot *result) {
    int destination = arguments[0].i;

    if (arguments[2].i == 0 || x1_GameLoopState.scheduler == 0) {
        x1_MapChange2(destination);
        return;
    }
    x1_LoadMapOnly(destination);
    thread->resume_frames = thread->frame_depth;
    thread->flags |= RUNTIME_THREAD_BLOCK_FLAGS;
}

void x1_Java_xeno_util_Runtime_getLocation__(JThread *thread, VMSlot *arguments, VMSlot *result) {
    result->i = x1_MapGetNo();
}

void x1_Java_xeno_util_Runtime_setRegister__II(JThread *thread, VMSlot *arguments, VMSlot *result) {
    x1_VMRegister[arguments[0].i & VM_REGISTER_MASK] = arguments[1].i;
}

void x1_Java_xeno_util_Runtime_getRegister__I(JThread *thread, VMSlot *arguments, VMSlot *result) {
    result->i = x1_VMRegister[arguments[0].i & VM_REGISTER_MASK];
}

void x1_Java_xeno_util_Runtime_getEntrance__(JThread *thread, VMSlot *arguments, VMSlot *result) {
    result->i = x1_GameLoopState.entrance;
}

/*
 * Native for Runtime.setPlayerControl(boolean). True clears the control-off game
 * flag and sets the controllable player flag; false sets the control-off game flag.
 */
void x1_Java_xeno_util_Runtime_setPlayerControl__Z(JThread *thread, VMSlot *arguments, VMSlot *result) {
    if (arguments[0].b != 0) {
        x1_GameLoopState.flags &= ~RUNTIME_GAME_FLAG_PLAYER_CONTROL_OFF;
        x1_GameLoopState.camera_flags |= RUNTIME_PLAYER_FLAG_CONTROLLABLE;
    } else {
        x1_GameLoopState.flags |= RUNTIME_GAME_FLAG_PLAYER_CONTROL_OFF;
    }
}

void x1_Java_xeno_util_Runtime_setPlayerMoveParam__FFF(JThread *thread, VMSlot *arguments, VMSlot *result) {
    x1_GameCfPlayerMoveParamSet(arguments[0].f, arguments[1].f, arguments[2].f);
}

void x1_Java_xeno_util_Runtime_disable__I(JThread *thread, VMSlot *arguments, VMSlot *result) {
    x1_GameLoopState.flags &= ~(unsigned int)arguments[0].i;
}

void x1_Java_xeno_util_Runtime_enable__I(JThread *thread, VMSlot *arguments, VMSlot *result) {
    x1_GameLoopState.flags |= (unsigned int)arguments[0].i;
}

void x1_Java_xeno_util_Runtime_getGameState__(JThread *thread, VMSlot *arguments, VMSlot *result) {
    result->i = (int)x1_GameLoopState.flags;
}

void x1_Java_xeno_util_Runtime_CaptureEnd__(JThread *thread, VMSlot *arguments, VMSlot *result) {
    x1_tyaCaptureEnd();
}

/*
 * Copies the text of a String argument into a C string of `size` bytes. A name that does not fit
 * is reported and refused: the original had no limit and wrote past its buffer, and a cut name would
 * name another file or method.
 */
static int runtimeStringArg(const VMSlot *slot, char *text, int size, const char *native) {
    int length = 0;

    if (x1_JNI_getStringBytes(x1_slotRef(slot), &length) == 0 || length >= size ||
        x1_JNI_getStringUTF(x1_slotRef(slot), text, size) < 0) {
        x1_script_fault("Runtime.%s without a usable text argument of at most %d bytes", native, size - 1);
        return 0;
    }
    return 1;
}

/* Native for Runtime.CaptureStart(String, int): starts a capture under the given name. */
void x1_Java_xeno_util_Runtime_CaptureStart__Ljava_lang_String_I(JThread *thread, VMSlot *arguments,
                                                                 VMSlot *result) {
    char name[RUNTIME_NAME_SIZE];

    if (!runtimeStringArg(&arguments[0], name, sizeof(name), "CaptureStart")) {
        return;
    }
    x1_tyaCaptureStart(name, arguments[1].i);
}

/*
 * Common part of the script jumps: stops the stream, sound and movie, fades out
 * the sound sequences unless RUNTIME_JUMP_KEEP_SEQUENCES is set, stores the
 * entrance when it is non-negative, then loads the event named by destination.
 */
void x1_Java_xeno_util_Runtime_jump_sub(int destination, int entrance) {
    int sequence;
    x1_tyaCaptureEnd();
    x1_xglSoundStreamStop(0);
    x1_GameMovieStop();
    x1_GameDefocusSet(-1, 0, 0);
    if (!(destination & RUNTIME_JUMP_KEEP_SEQUENCES)) {
        for (sequence = 0; sequence < RUNTIME_SEQUENCE_COUNT; sequence++) {
            x1_xglSoundSequenceFadeOut2(sequence, RUNTIME_SEQUENCE_FADE_OUT);
        }
    }
    if (entrance >= 0) {
        x1_GameLoopState.entrance = entrance;
    }
    x1_GameLoopState.current_event_id = destination & ~RUNTIME_JUMP_FLAGS_MASK;
    x1_InitCfSystem();
    x1_GameLoopState.map = 0;
    x1_UnduInit(0);
    x1_SCRIPT_reset();
    if ((unsigned int)(x1_GameLoopState.current_event_id - 9998) < 2) {
        x1_GameLoopState.flags |= 0x88000000;
    }
    x1_GameResourceLoad(x1_GameLoopState.current_event_id);
    if (x1_GameLoopState.controlled_actor && x1_GameLoopState.kind == 2) {
        x1_ACT_setModelWrapper(x1_GameLoopState.controlled_actor, 0);
        x1_ACT_setHumanHand(x1_GameLoopState.controlled_actor, 0);
    }
}

static void scriptReset_jump(void) {
    x1_GameLoopState.kindDetail = 0;
    x1_Java_xeno_util_Runtime_jump_sub(args_jump.destination, args_jump.argument);
}

/* Reset hook for the event exit: performs the saved jump, then places the player at the saved position. */
static void scriptReset_evsExit(void) {
    x1_GameLoopState.kindDetail = 0;
    x1_Java_xeno_util_Runtime_jump_sub(args_jump.destination, args_jump.argument);
    x1_GameLoopState.controlled_actor->position = x1_GameLoopState.user_position;
    x1_GameLoopState.controlled_actor->status_flags |= 0x1000;
}

int x1_RuntimeJumpPending(int *destination, int *entrance) {
    if (x1_jthreadResetFunc != scriptReset_jump && x1_jthreadResetFunc != scriptReset_evsExit) {
        return 0;
    }
    *destination = args_jump.destination;
    *entrance = args_jump.argument;
    return 1;
}

/* Blocks the calling thread for good: the jump resets the machine, so the native never returns to the script. */
static void runtimeBlockThread(JThread *thread) {
    thread->resume_frames = thread->frame_depth;
    thread->flags |= RUNTIME_THREAD_BLOCK_FLAGS;
}

/*
 * Native for Runtime.jumpCF(int, int): schedules scriptReset_jump with the two
 * arguments as destination and argument, then blocks the thread.
 */
void x1_Java_xeno_util_Runtime_jumpCF__II(JThread *thread, VMSlot *arguments, VMSlot *result) {
    args_jump.destination = arguments[0].i;
    args_jump.argument = arguments[1].i;
    x1_jthreadResetFunc = scriptReset_jump;
    x1_SCRIPT_talkIgnoreSet();
    runtimeBlockThread(thread);
}

/*
 * Native for Runtime.jumpEvent(int, int): schedules scriptReset_jump for the event
 * (first argument plus RUNTIME_JUMP_EVENT_BASE) with the second argument as the
 * entrance, then blocks the thread. The method's descriptor has one int, so the
 * entrance is whatever lies in the operand stack slot above the argument, as in the
 * original (probably the leftover of an older two-argument form). A negative value
 * keeps the entrance.
 */
void x1_Java_xeno_util_Runtime_jumpEvent__I(JThread *thread, VMSlot *arguments, VMSlot *result) {
    args_jump.destination = arguments[0].i + RUNTIME_JUMP_EVENT_BASE;
    args_jump.argument = arguments[1].i;
    x1_jthreadResetFunc = scriptReset_jump;
    x1_SCRIPT_talkIgnoreSet();
    runtimeBlockThread(thread);
}

void x1_Java_xeno_util_Runtime_setDefocusQuick__IIII(JThread *thread, VMSlot *arguments, VMSlot *result) {
    x1_GameDefocusQuickSet(arguments[0].i, arguments[1].i, arguments[2].i, arguments[3].i);
}

/*
 * Native for Runtime.setDefocus(int, int, int[]): the table's elements, or null when no table is given.
 * GameDefocusSet copies GAME_DEFOCUS_LAYER_PARAMETERS words from the table. The original passed
 * the table's data, so a shorter table was read past its end into the next object of the script
 * heap. The layer types read at most their first eight parameters. The port copies the table's
 * own elements and gives 0 for the words behind it, and reports a table shorter than that.
 */
void x1_Java_xeno_util_Runtime_setDefocus__IIaI(JThread *thread, VMSlot *arguments, VMSlot *result) {
    VMArrayHeader *table = x1_JNI_objectFromRef(x1_slotRef(&arguments[2]), sizeof(VMArrayHeader));
    int settings[GAME_DEFOCUS_LAYER_PARAMETERS];
    int *elements = 0;

    if (table != 0) {
        unsigned int length = table->length > 0 ? (unsigned int)table->length : 0u;
        const int *data = x1_script_ref(table->data, sizeof(int) * (length > 0 ? length : 1u));

        if (data != 0) {
            unsigned int i;
            static int reported;

            for (i = 0; i < GAME_DEFOCUS_LAYER_PARAMETERS; i++)
                settings[i] = i < length ? data[i] : 0;
            if (length < GAME_DEFOCUS_LAYER_PARAMETERS && !reported) {
                static char text[96];

                reported = 1;
                snprintf(text, sizeof(text), "Runtime.setDefocus: GameDefocusSet reads 16 words of a table of %u (type %d)",
                         length, arguments[1].i);
                X1_ORIGINAL_DEFECT(B6, text);
            }
            elements = settings;
        }
    }
    x1_GameDefocusSet(arguments[0].i, arguments[1].i, elements);
}

void x1_Java_xeno_util_Runtime_setDefocusParam__III(JThread *thread, VMSlot *arguments, VMSlot *result) {
    int layer = arguments[0].i;
    int field = arguments[1].i;

    if (layer < 0 || layer >= RUNTIME_DEFOCUS_LAYER_COUNT || field < 0 || field >= RUNTIME_DEFOCUS_PARAM_STRIDE) {
        x1_script_fault("Runtime.setDefocusParam of layer %d, field %d", layer, field);
        return;
    }
    x1_GameDefocusParamSet(layer, field, arguments[2].i);
}

/* Native for Runtime.setEventTimer(String, int): after the frame count, calls the named method of the map script. */
void x1_Java_xeno_util_Runtime_setEventTimer__Ljava_lang_String_I(JThread *thread, VMSlot *arguments,
                                                                  VMSlot *result) {
    char name[RUNTIME_NAME_SIZE];

    if (!runtimeStringArg(&arguments[0], name, sizeof(name), "setEventTimer")) {
        return;
    }
    x1_setEventTimerTaskEntry(name, arguments[1].i);
}

void x1_Java_xeno_util_Runtime_setMap__II(JThread *thread, VMSlot *arguments, VMSlot *result) {
    x1_MapChangeResource(arguments[0].i, arguments[1].i);
}

/* Sets or clears the shoot_control bits of the mask. */
static void runtimeShootControl(unsigned int mask, int enable) {
    if (enable) {
        x1_GameLoopState.shoot_control |= mask;
    } else {
        x1_GameLoopState.shoot_control &= ~mask;
    }
}

void x1_Java_xeno_util_Runtime_setShootFlag__Z(JThread *thread, VMSlot *arguments, VMSlot *result) {
    runtimeShootControl(RUNTIME_SHOOT_ENABLED, arguments[0].b != 0);
}

void x1_Java_xeno_util_Runtime_setShootHeightCheck__Z(JThread *thread, VMSlot *arguments, VMSlot *result) {
    runtimeShootControl(RUNTIME_SHOOT_HEIGHT_CHECK, arguments[0].b != 0);
}

void x1_Java_xeno_util_Runtime_setShootIDCheck__Z(JThread *thread, VMSlot *arguments, VMSlot *result) {
    runtimeShootControl(RUNTIME_SHOOT_ID_CHECK, arguments[0].b != 0);
}

void x1_Java_xeno_util_Runtime_setShootUwaCheck__Z(JThread *thread, VMSlot *arguments, VMSlot *result) {
    runtimeShootControl(RUNTIME_SHOOT_UWA_CHECK, arguments[0].b != 0);
}

void x1_Java_xeno_util_Runtime_setShootRange__F(JThread *thread, VMSlot *arguments, VMSlot *result) {
    x1_GameLoopState.shoot_range = arguments[0].f;
}

/* Native for Runtime.addItem(int category, int id): adds one, returns 1 when it did (the box holds 99 at most). */
void x1_Java_xeno_util_Runtime_addItem__II(JThread *thread, VMSlot *arguments, VMSlot *result) {
    result->i = x1_dataBoxInc(arguments[0].i, arguments[1].i);
}

/* Native for Runtime.addItemWin(int category, int id): adds the item with the pick-up window. */
void x1_Java_xeno_util_Runtime_addItemWin__II(JThread *thread, VMSlot *arguments, VMSlot *result) {
    result->i = (signed char)x1_CreateEvtItemGetTask(arguments[0].i, arguments[1].i);
}

/* Native for Runtime.removeItem(int category, int id): removes one, returns 1 when it did. */
void x1_Java_xeno_util_Runtime_removeItem__II(JThread *thread, VMSlot *arguments, VMSlot *result) {
    result->i = x1_dataBoxDec(arguments[0].i, arguments[1].i);
}

/* Native for Runtime.checkItem(int category, int id): the quantity held. */
void x1_Java_xeno_util_Runtime_checkItem__II(JThread *thread, VMSlot *arguments, VMSlot *result) {
    result->i = x1_dataBoxChk(arguments[0].i, arguments[1].i);
}

/* Native for Runtime.getItemName(int category, int id): returns a new String holding the item's name. */
void x1_Java_xeno_util_Runtime_getItemName__II(JThread *thread, VMSlot *arguments, VMSlot *result) {
    const char *name = x1_GetItemName(arguments[0].i, arguments[1].i);

    x1_slotSetPtr(result, x1_JNI_newStringUTF(name != 0 ? name : "", -1));
}

void x1_Java_xeno_util_Runtime_addGold__I(JThread *thread, VMSlot *arguments, VMSlot *result) {
    result->i = x1_dataMoneyBoxInc(arguments[0].i);
}

void x1_Java_xeno_util_Runtime_removeGold__I(JThread *thread, VMSlot *arguments, VMSlot *result) {
    result->i = x1_dataMoneyBoxDec(arguments[0].i);
}

void x1_Java_xeno_util_Runtime_checkGold__(JThread *thread, VMSlot *arguments, VMSlot *result) {
    result->i = x1_dataMoneyBoxChk();
}

void x1_Java_xeno_util_Runtime_progressEffect__I(JThread *thread, VMSlot *arguments, VMSlot *result) {
    x1_sefProgressEffect(arguments[0].i);
}

/* Native for Runtime.enterShop(int): runs the shop menu with the camera and light state saved around it. */
void x1_Java_xeno_util_Runtime_enterShop__I(JThread *thread, VMSlot *arguments, VMSlot *result) {
    x1_GameStateSaveCameraLight();
    x1_MenuShopMain(arguments[0].i);
    x1_GameStateRestoreCameraLight();
}

/* Native for Runtime.getLeader(): the battle id of the party leader. */
void x1_Java_xeno_util_Runtime_getLeader__(JThread *thread, VMSlot *arguments, VMSlot *result) {
    result->i = x1_PartyDataGet()->leader_battle_id;
}

/*
 * Returns the address of a party field of `size` bytes, or null when the field does not lie in the
 * party state. The selector's bits 16..23 pick the base (0: party data, 1: +0x30, 2: +0x3C,
 * 3: +0x140) and its low 16 bits the offset.
 */
static unsigned char *getPartyDataOfs(unsigned int selector, unsigned int size) {
    int type = (selector >> 16) & 0xff;
    unsigned int offset = selector & 0xffff;
    unsigned int base;

    switch (type) {
    case 1: base = 0x30; break;
    case 2: base = 0x3c; break;
    case 3: base = 0x140; break;
    case 0:
    default: base = 0; break;
    }
    if (base + offset + size > X1_SAVE_PARTY_STATE_SIZE) {
        x1_script_fault("Runtime party data selector 0x%08x lies outside the party state", selector);
        return 0;
    }
    return (unsigned char *)x1_PartyDataGet() + base + offset;
}

/* The byte count of the access width in the bits 24..31 of a party data selector. */
static unsigned int runtimePartyWidthSize(unsigned int selector) {
    switch (selector >> 24) {
    case RUNTIME_PARTY_WIDTH_HALFWORD: return 2;
    case RUNTIME_PARTY_WIDTH_WORD: return 4;
    case RUNTIME_PARTY_WIDTH_DOUBLEWORD: return 8;
    case RUNTIME_PARTY_WIDTH_BYTE:
    default: return 1;
    }
}

/*
 * Native for Runtime.getPartyData(int): reads the selected party field at the width in selector
 * bits 24..31. The byte and halfword reads are unsigned in the original for the byte and
 * signed for the halfword, and a doubleword gives its low word.
 */
void x1_Java_xeno_util_Runtime_getPartyData__I(JThread *thread, VMSlot *arguments, VMSlot *result) {
    unsigned int selector = (unsigned int)arguments[0].i;
    unsigned char *data = getPartyDataOfs(selector, runtimePartyWidthSize(selector));
    short halfword;
    int word;
    long long wide_word;

    result->i = 0;
    if (data == 0) {
        return;
    }
    switch (selector >> 24) {
    case RUNTIME_PARTY_WIDTH_HALFWORD:
        memcpy(&halfword, data, sizeof(halfword));
        result->i = halfword;
        break;
    case RUNTIME_PARTY_WIDTH_WORD:
        memcpy(&word, data, sizeof(word));
        result->i = word;
        break;
    case RUNTIME_PARTY_WIDTH_DOUBLEWORD:
        memcpy(&wide_word, data, sizeof(wide_word));
        result->i = (int)wide_word;
        break;
    case RUNTIME_PARTY_WIDTH_BYTE:
    default: result->i = *data; break;
    }
}

/*
 * Native for Runtime.setPartyData(int, int): writes the value to the selected party
 * field at the selector's width. Setting the player's in-use id reloads the model
 * when the id differs.
 */
void x1_Java_xeno_util_Runtime_setPartyData__II(JThread *thread, VMSlot *arguments, VMSlot *result) {
    unsigned int selector = (unsigned int)arguments[0].i;
    int value = arguments[1].i;
    unsigned char *data = getPartyDataOfs(selector, runtimePartyWidthSize(selector));
    unsigned short halfword = (unsigned short)value;
    long long wide_word = value;

    if (data == 0) {
        return;
    }
    switch (selector >> 24) {
    case RUNTIME_PARTY_WIDTH_HALFWORD: memcpy(data, &halfword, sizeof(halfword)); break;
    case RUNTIME_PARTY_WIDTH_WORD: memcpy(data, &value, sizeof(value)); break;
    case RUNTIME_PARTY_WIDTH_DOUBLEWORD: memcpy(data, &wide_word, sizeof(wide_word)); break;
    case RUNTIME_PARTY_WIDTH_BYTE:
    default: *data = (unsigned char)value; break;
    }
    if (selector == RUNTIME_PARTY_SELECTOR_IN_USE_ID) {
        Actor *player = x1_GameLoopState.controlled_actor;
        void *model_resource = player->modelResource;
        if (player->inUseId != value) {
            player->modelResource = 0;
            x1_xglSleep();
            x1_xglSleep();
            player->modelResource = model_resource;
            x1_GameCfPlayerLoadResource(1);
        }
    }
}

/* Maps a character id to its 1-based index in the party id table; returns 0 when it is not listed. */
static int cid2bic(int character_id) {
    unsigned short *tbl = runtime_party_id_table();
    int index;

    for (index = 0; tbl[index] != 0; index++) {
        if (tbl[index] == character_id) {
            return index + 1;
        }
    }
    return 0;
}

void x1_Java_xeno_util_Runtime_setFriend__I(JThread *thread, VMSlot *arguments, VMSlot *result) {
    x1_PartyFriendOn(cid2bic(arguments[0].i));
}

void x1_Java_xeno_util_Runtime_resetFriend__I(JThread *thread, VMSlot *arguments, VMSlot *result) {
    x1_PartyFriendOff(cid2bic(arguments[0].i));
}

void x1_Java_xeno_util_Runtime_checkFriend__I(JThread *thread, VMSlot *arguments, VMSlot *result) {
    result->i = x1_PartyFriendCheck(cid2bic(arguments[0].i));
}

void x1_Java_xeno_util_Runtime_setLockParty__I(JThread *thread, VMSlot *arguments, VMSlot *result) {
    x1_PartyLockPartyOn(cid2bic(arguments[0].i));
}

void x1_Java_xeno_util_Runtime_resetLockParty__I(JThread *thread, VMSlot *arguments, VMSlot *result) {
    x1_PartyLockPartyOff(cid2bic(arguments[0].i));
}

void x1_Java_xeno_util_Runtime_checkLockParty__I(JThread *thread, VMSlot *arguments, VMSlot *result) {
    result->i = x1_PartyLockPartyCheck(cid2bic(arguments[0].i));
}

void x1_Java_xeno_util_Runtime_setOutFriend__I(JThread *thread, VMSlot *arguments, VMSlot *result) {
    x1_PartyOutFriendOn(cid2bic(arguments[0].i));
}

void x1_Java_xeno_util_Runtime_resetOutFriend__I(JThread *thread, VMSlot *arguments, VMSlot *result) {
    x1_PartyOutFriendOff(cid2bic(arguments[0].i));
}

void x1_Java_xeno_util_Runtime_checkOutFriend__I(JThread *thread, VMSlot *arguments, VMSlot *result) {
    result->i = x1_PartyOutFriendCheck(cid2bic(arguments[0].i));
}

void x1_Java_xeno_util_Runtime_setTakeAgws__I(JThread *thread, VMSlot *arguments, VMSlot *result) {
    x1_PartyTakeAgwsOn(cid2bic(arguments[0].i));
}

void x1_Java_xeno_util_Runtime_resetTakeAgws__I(JThread *thread, VMSlot *arguments, VMSlot *result) {
    x1_PartyTakeAgwsOff(cid2bic(arguments[0].i));
}

void x1_Java_xeno_util_Runtime_checkTakeAgws__I(JThread *thread, VMSlot *arguments, VMSlot *result) {
    result->i = x1_PartyTakeAgwsCheck(cid2bic(arguments[0].i));
}

void x1_Java_xeno_util_Runtime_battleChangeParty__I(JThread *thread, VMSlot *arguments, VMSlot *result) {
    x1_PartyBattleChange(cid2bic(arguments[0].i));
}

static inline void runtimeLightVector(Vector4 *value, float x, float y, float z) {
    value->x = x;
    value->y = y;
    value->z = z;
    value->w = 1.0f;
}

/* The id light slot of a script's 1-based number (0 and 1 both name the first), or -1 when it is out of range. */
static int runtimeIdLightSlot(int number) {
    int slot = number > 0 ? number - 1 : number;

    if (slot < 0 || slot >= RUNTIME_ID_LIGHT_COUNT) {
        x1_script_fault("Runtime id light slot %d does not exist", number);
        return -1;
    }
    return slot;
}

/*
 * Native for Runtime.setIdLightCol(int, int, float, float, float). The slot is
 * 1-based. Light 0 sets the ambient colour; otherwise light - 1 is the parallel light.
 */
void x1_Java_xeno_util_Runtime_setIdLightCol__IIFFF(JThread *thread, VMSlot *arguments, VMSlot *result) {
    Vector4 color;
    int slot = runtimeIdLightSlot(arguments[0].i);
    int light = arguments[1].i;

    runtimeLightVector(&color, arguments[2].f, arguments[3].f, arguments[4].f);
    if (slot < 0) {
        return;
    }
    if (light == 0) {
        x1_xglLightIntensityAmbient(&x1_GameIdLight[slot], &color);
    } else {
        x1_xglLightIntensityParallel(&x1_GameIdLight[slot], light - 1, &color);
    }
}

/*
 * Native for Runtime.setIdLightDir(int, int, float, float, float): sets the angle of
 * parallel light light - 1 of the id light slot (1-based) when light is non-zero.
 */
void x1_Java_xeno_util_Runtime_setIdLightDir__IIFFF(JThread *thread, VMSlot *arguments, VMSlot *result) {
    Vector4 angle;
    int slot = runtimeIdLightSlot(arguments[0].i);
    int light = arguments[1].i;

    runtimeLightVector(&angle, arguments[2].f, arguments[3].f, arguments[4].f);
    if (slot >= 0 && light > 0) {
        x1_xglLightAngle(&x1_GameIdLight[slot], light - 1, &angle);
    }
}

/*
 * Native for Runtime.setIdLightVec(int, int, float, float, float): as setIdLightDir,
 * but sets the direction vector of parallel light light - 1.
 */
void x1_Java_xeno_util_Runtime_setIdLightVec__IIFFF(JThread *thread, VMSlot *arguments, VMSlot *result) {
    Vector4 direction;
    int slot = runtimeIdLightSlot(arguments[0].i);
    int light = arguments[1].i;

    runtimeLightVector(&direction, arguments[2].f, arguments[3].f, arguments[4].f);
    if (slot >= 0 && light > 0) {
        x1_xglLightDirection(&x1_GameIdLight[slot], light - 1, &direction);
    }
}

/*
 * Native for Runtime.setWindParam(int mode, float power, float time, float z, float w).
 * Mode 0 stops the wind, 1 sets the shake power and time, 2 a directional wind and
 * 3 a point wind.
 */
void x1_Java_xeno_util_Runtime_setWindParam__IFFFF(JThread *thread, VMSlot *arguments, VMSlot *result) {
    Vector4 wind;
    wind.x = arguments[1].f;
    wind.y = arguments[2].f;
    wind.z = arguments[3].f;
    wind.w = arguments[4].f;
    switch (arguments[0].i) {
    case 0: x1_EXM_StopWind(); break;
    case 1:
        x1_EXM_SetShakePower(wind.x);
        x1_EXM_SetShakeTime(wind.y);
        break;
    case 2: x1_EXM_SetDirectionalWind(&wind); break;
    case 3: x1_EXM_SetPointWind(&wind); break;
    }
}

/*
 * Native for Runtime.mpeg2(String): plays the movie named by the argument from the
 * movie folder. The mode is 4 when a cross-fade was reserved, 2 while a fade is
 * active, and 3 otherwise.
 */
void x1_Java_xeno_util_Runtime_mpeg2__Ljava_lang_String_(JThread *thread, VMSlot *arguments, VMSlot *result) {
    char name[RUNTIME_MOVIE_NAME_SIZE];
    char path[sizeof(base_1) + RUNTIME_MOVIE_NAME_SIZE + sizeof(ext_2_004DC078)];
    int mode;

    if (!runtimeStringArg(&arguments[0], name, sizeof(name), "mpeg2")) {
        return;
    }
    snprintf(path, sizeof(path), "%s%s%s", base_1, name, ext_2_004DC078);
    mode = 3;
    if (x1_SCRIPT_fadeGet()) {
        mode = 2;
    }
    if (s_nMpeg2ReserveCrossFade) {
        s_nMpeg2ReserveCrossFade = 0;
        mode = 4;
    }
    x1_GameMpeg2Play(path, mode);
}

/* Native for Runtime.mpeg2AfterCrossFade(int): reserves a cross-fade for the next mpeg2 call and sets its time. */
void x1_Java_xeno_util_Runtime_mpeg2AfterCrossFade__I(JThread *thread, VMSlot *arguments, VMSlot *result) {
    s_nMpeg2ReserveCrossFade = 1;
    x1_nmlModelSetMpeg2CrossFadeTime(arguments[0].i);
}

/*
 * Native for Runtime.mailFlag(int): the high byte of the argument selects a query or
 * an action on the mail whose id is in the low 24 bits. Action 4 marks the mail as
 * received, plays its sound and vibrates. The mail table holds RUNTIME_UMN_BOX_SLOTS
 * mails: an id past it was an access outside the save block in the original, and is
 * reported here and answered with 0.
 */
void x1_Java_xeno_util_Runtime_mailFlag__I(JThread *thread, VMSlot *arguments, VMSlot *result) {
    int value = 0;
    int command = arguments[0].i >> 24;
    int mail_id = arguments[0].i & 0xFFFFFF;
    unsigned char *mail = 0;

    if (command != 5) {
        if (mail_id >= RUNTIME_UMN_BOX_SLOTS) {
            x1_script_fault("Runtime.mailFlag of mail %d, past the %d mails of the save block", mail_id,
                            RUNTIME_UMN_BOX_SLOTS);
            result->i = 0;
            return;
        }
        mail = x1_UmnMailDataGet(mail_id);
    }

    switch (command) {
    case 0: value = mail[0] & RUNTIME_MAIL_RECEIVED; break;
    case 1: {
        unsigned int flags = mail[0];

        value = (flags >> 1) & 1;
        break;
    }
    case 2: value = mail[1] == 0 ? 0 : (mail[1] & 0x80) ? 2 : 1; break;
    case 3: value = (mail[0] & 0x30) >> 4; break;
    case 4:
        mail[0] |= RUNTIME_MAIL_RECEIVED;
        x1_UmnMailBoxSet(mail_id);
        x1_xglSoundEffectNormalID(RUNTIME_MAIL_RECEIVED_SE, 0);
        x1_Vibration_Set_Weak(RUNTIME_MAIL_RECEIVED_VIBRATION);
        break;
    case 5: {
        signed char *boxes = (signed char *)(x1_SaveData + RUNTIME_UMN_BOX_OFFSET);
        int count = 0;
        int i;

        for (i = 0; i < RUNTIME_UMN_BOX_SLOTS; i++) {
            if (boxes[i] >= 0) {
                count++;
            } else {
                break;
            }
        }
        switch (mail_id) {
        case 0: value = count; break;
        case 1:
            value = 0;
            for (i = 0; i < count; i++) {
                mail = x1_UmnMailDataGet(boxes[i]);
                if ((mail[0] & RUNTIME_MAIL_READ) == 0) {
                    value++;
                }
            }
            break;
        }
        break;
    }
    }
    result->i = value;
}

/* Native for Runtime.mailExec(int): runs the mail screen with culling ignored and the camera and light state saved. */
void x1_Java_xeno_util_Runtime_mailExec__I(JThread *thread, VMSlot *arguments, VMSlot *result) {
    x1_GameStateSaveCameraLight();
    x1_xglCullingIgnore();
    x1_UmnMailMain(arguments[0].i);
    x1_xglCullingIgnoreOff();
    x1_GameStateRestoreCameraLight();
}

/*
 * Native for Runtime.minigameExec(int): runs the minigame chosen by the argument
 * (12, 13 or 14) between the game data push and pop. Sets RUNTIME_GAME_FLAG_MINIGAME
 * while it runs.
 */
void x1_Java_xeno_util_Runtime_minigameExec__I(JThread *thread, VMSlot *arguments, VMSlot *result) {
    x1_GameLoopState.flags |= RUNTIME_GAME_FLAG_MINIGAME;
    x1_Vibration_Stop();
    x1_xglPadRead();
    x1_Game_Data_Push();
    x1_ACT_init();
    switch (arguments[0].i) {
    case 12:
        x1_xglCdLoadOverlay(12);
        X1_OVERLAY_CALL(12, x1_RobotGameMain)();
        break;
    case 13:
        x1_xglCdLoadOverlay(10);
        X1_OVERLAY_CALL(10, x1_CardGameRoot)();
        x1_xglRenderClearDepth();
        break;
    case 14:
        x1_xglCdLoadOverlay(11);
        X1_OVERLAY_CALL(11, x1_TanakaTest)();
        break;
    }
    x1_xglCdLoadOverlay(1);
    x1_ACT_init();
    x1_Game_Data_Pop();
    x1_GameCfPlayerLoadResource(1);
    x1_GameLoopState.flags &= ~RUNTIME_GAME_FLAG_MINIGAME;
}

/*
 * Native for Runtime.setMenuLock(): arms the script scene-change timer with 62
 * frames. SCRIPT_sceneChangeTimeDec counts it down once per game frame.
 */
void x1_Java_xeno_util_Runtime_setMenuLock__(JThread *thread, VMSlot *arguments, VMSlot *result) {
    x1_SCRIPT_sceneChangeTimeSet(RUNTIME_MENU_LOCK_FRAMES);
}

/* Native for Runtime.evsSetRetPoint(): records the active event id and the player's position for evsExit. */
void x1_Java_xeno_util_Runtime_evsSetRetPoint__(JThread *thread, VMSlot *arguments, VMSlot *result) {
    Actor *player = x1_GameLoopState.controlled_actor;

    x1_GameLoopState.user_word = x1_GameLoopState.current_event_id;
    x1_GameLoopState.user_position = player->position;
}

/*
 * Native for Runtime.evsExit(): schedules scriptReset_evsExit for the saved event
 * and blocks the calling thread for good. The entrance is -1, so the entrance stays.
 */
void x1_Java_xeno_util_Runtime_evsExit__(JThread *thread, VMSlot *arguments, VMSlot *result) {
    args_jump.destination = x1_GameLoopState.user_word;
    args_jump.argument = -1;
    x1_jthreadResetFunc = scriptReset_evsExit;
    runtimeBlockThread(thread);
}

void x1_Java_xeno_util_Runtime_etherTecSet__I(JThread *thread, VMSlot *arguments, VMSlot *result) {
    x1_dataEtherTecSet(arguments[0].i);
}

void x1_Java_xeno_util_Runtime_charAllRecovery__(JThread *thread, VMSlot *arguments, VMSlot *result) {
    x1_CharactorAllRecovery();
}

void x1_Java_xeno_util_Runtime_AGWSAllRecovery__(JThread *thread, VMSlot *arguments, VMSlot *result) {
    x1_AgwsAllRecovery();
}

/* Defined here, not with the data above: in the original object it follows data that the functions above emit into the
 * same section. */
const char x1_jthreadDefaultName[16] = "JTHREAD_default";

const char x1_jthreadDefaultStageName[24] = "JTHREAD_defaultStage";

const char x1_jthreadDefaultSceneName[24] = "JTHREAD_defaultScene";

const char x1_jthreadDefaultChrName[24] = "JTHREAD_defaultChr";

const char x1_jthreadDefaultUnitName[24] = "JTHREAD_defaultUnit";

const char *x1_tiAlgName[6] = {x1_JTHREADAlgSystemName, x1_JTHREADAlgChrName,     x1_JTHREADAlgStageName,
                            x1_JTHREADAlgSceneName,  x1_JTHREADAlgDefaultName, x1_JTHREADAlgUnitName};

void *x1_tiSymbol[12] = {(void *)x1_JTHREAD_defaultUnit,
                      (void *)x1_jthreadDefaultUnitName,
                      (void *)x1_JTHREAD_defaultChr,
                      (void *)x1_jthreadDefaultChrName,
                      (void *)x1_JTHREAD_defaultScene,
                      (void *)x1_jthreadDefaultSceneName,
                      (void *)x1_JTHREAD_defaultStage,
                      (void *)x1_jthreadDefaultStageName,
                      (void *)x1_JTHREAD_default,
                      (void *)x1_jthreadDefaultName,
                      0,
                      0};
