#ifndef INCLUDE_UMBRELLA_PUBLIC_H
#define INCLUDE_UMBRELLA_PUBLIC_H

void x1_ACT_draw(void);

extern u8 *x1_WorkEnd;

extern void x1_eBattleWinClose2(void);
extern int x1_eBattleWinPageCheck4(void);
extern void x1_eBattleWinClose4(void);
void x1_eBattleWinClose(void *window);
void x1_eBattleWinClose3(void);
void x1_eBattleWinInit(void);

void x1_endPrintInit(void);
void x1_endPrintDirectFrameCopy(XglPacket *packet, int tagLow, int tagHigh);

extern int x1_Get_ActorNumber(int target);

extern int x1_MenuFileMain(int mode);

void *x1_newObject(JavaClass *clazz);
void *x1_newClass(void);
void x1_loadStaticClass(void *class_slot, const char *name);

void x1_MenuGameDataPush(void);
void x1_MenuGameDataPop(void);
void x1_GamePushSaveDataUser(void);
void x1_Game(void);

void x1_GameCameraStateSave(void);
void x1_GameCameraStateRestore(void);

void x1_GameMovieMain(void);

void x1_GameSnapShotCheck(void);

int x1_Get_Rnd(int min, int max);
int x1_Check_Angle(float angle, float rangeStart, float rangeEnd);

extern short x1_Times;

int x1_CrossPointUwamono(const Vector4 *position, const Vector4 *previous, float radius, Vector4 *result);
int x1_HitCheckMapUnitPos(const Vector4 *position);

extern JavaClass *x1_classString;

extern JavaClass *x1_classJava_xeno_Scene;
extern JavaClass *x1_classJava_xeno_Stage;
extern JavaClass *x1_classJava_xeno_Chr;
extern JavaClass *x1_classJava_xeno_Unit;
extern JavaClass *x1_classJava_xeno_Enepc;
extern JavaClass *x1_classJava_xeno_util_Window;
extern JavaClass *x1_classJava_xeno_Uwamono;
extern JavaClass *x1_classJava_xeno_util_Vector4f;
extern JavaClass *x1_classJava_xeno_util_Layout;
extern JavaClass *x1_classJava_xeno_Effect;
extern JavaClass *x1_classJava_xeno_Light;
extern JavaClass *x1_classJava_xeno_util_Menu;
extern JavaClass *x1_classJava_xeno_util_TCHParams;
extern JavaClass *x1_classJava_xeno_util_Spline;
extern JavaClass *x1_classJava_xeno_util_Input;
extern JavaClass *x1_classJava_xeno_Camera;
extern JavaClass *x1_classJava_xeno_Movie;
void x1_JNI_popFrame(void);

extern char *x1_STR_tokenGetNext(char *text, const char *delimiters);
extern int x1_STR_tokenGetType(void);

void x1_GameCfPlayerLoadResource(int use_cache);

int x1_MEfObjDestroy(void *object);

float *x1_MMathCalcHermite(float *destination, float parameter, HermiteVector *tangent_first,
                        HermiteVector *tangent_second, HermiteVector *endpoint_first, HermiteVector *endpoint_second);
void x1_MMathCalcHermitePrm(HermiteVector *tangent_start, HermiteVector *tangent_end, const HermiteVector *point_prev,
                         const HermiteVector *point_start, const HermiteVector *point_end,
                         const HermiteVector *point_next);

void x1_MapDraw(void);

void x1_MAP_drawUnit(void);

void x1_CUR_MATRIX_Unit4s(void);
void x1_CUR_MATRIX_Get(Matrix4 matrix);
void x1_CUR_MATRIX_SetT(const Vector4 *translation);
void x1_CUR_MATRIX_Sxyz4s(const Vector4 *scale);

int x1_MenuMaryIdChange(int id);
int x1_MenuScenarioNoGet(void);
int x1_MenuEquipStealMaskCheck(void);
const unsigned char *x1_MenuSaveMapNameGet(int mapId);
int x1_MenuMainCharCheck(int charId);
int x1_MenuAccessoryEquipCheck(int charId, int accessoryId, int slotIndex);

int x1_MenuEtherWhoCheck(int etherId);

void x1_MenuModelMemorySet(int state);
void x1_MenuModelMemoryInit(void *base, int size);
void x1_MenuModelMenuMotionLoad(void);
void x1_MenuModelMain(void);
void x1_MenuModelAllBreak(void);

void x1_MenuShopMain(int shopType);

struct WindowDX;
void x1_MenuPasWindow(struct WindowDX *window, void *arg);

void x1_nmlFilterSetTexClear(int frameBase);

void x1_nmlModelSetSortOffset(float offset);
void x1_nmlModelSetGlobalPointLightCol(int index, const Vector4 *color);
void x1_nmlModelSetSpecularOff(int disableSpecular);
void x1_nmlModelSetRenderStatus(int status);
void x1_nmlModelSetClip(int clip);
int x1_nmlModelSetGlobalFogReset(void);
void x1_nmlModelSetFogCancel(void);
void x1_nmlModelFlush(void);

extern const char x1_nmlEmptyName[4];
void x1_nmlPacketAddGsScissor(u64 scissor);

int x1_CheckPointLine(const Vector4 *first, const Vector4 *second, const Vector4 *point);

struct PartyDataPrefix *x1_PartyDataGet(void);
extern void x1_PartyDataInit(void);
void x1_PartyFriendOff(int id);
int x1_PartyFriendCheck(int id);
void x1_PartyOutFriendOn(int id);
void x1_PartyOutFriendOff(int id);
int x1_PartyOutFriendCheck(int id);
int x1_PartyFriendLockCheck(int id, int flag);
int x1_PartyAllPartyGet(int *out, int mode);

void x1_GameResourceWorkReload(void);

int x1_scGetImmAdrImmIdx2(int base, unsigned short *table, int index);

extern void x1_CallMethod(const char *method_name);
int x1_SCRIPT_getCfTime(void);
void x1_SCRIPT_execTalkto(void *x1_actor);
int x1_SCRIPT_load2(const char *path);

int x1_sefIsDeadSchduler(unsigned int scheduler_index);
void x1_sefKillEffect(int effect_no);
int x1_sefSearchMapperIndex(int effect_id);
void x1_sefInitEffectCf(void);
void x1_sefExecEffect(void);
int x1_sefLoadEffectCf(int cf_id, int effect_no);
int x1_sefIsFinishEffect2(int effect_no);
void x1_sefSetLoadQue(int effect_no);
int *x1_sefGetLoadQue(void);
void *x1_sevGetPtAllocator2(int allocator_index);

void *x1_smAlloc(unsigned int size);

int x1_srsLoadEffectData(void *buffer, int effectNo);
int x1_srsFileLoadCf(int cfId, int effectNo);

void x1_SsdSetOutputMode(int mode);

void x1_reloadConstString(void *heap_boundary);

void x1_TWSYS_draw(void);

void x1_Vibration_Set_Weak(int duration);
void x1_VibrationEngine(void);

void *x1_MenuWorkEndGet(void);
void x1_UmnMailBoxSet(int box_id);
unsigned char *x1_UmnMailDataGet(int box_id);
void x1_MoveSlide(short *current, short *target, float rate);
int x1_MenuLoadSync(void);
void x1_MenuLoadInit(void);
void x1_MenuLoadCancel(void);
extern void x1_MenuBgTaskBreak(void);
void x1_ChangeTopLevel(int top_level);
void x1_MenuKeepSelectReset(void);
void x1_MenuFontLoad(int original_font, int asynchronous);
void x1_MenuCfTaikiPush(void);
void x1_MenuCfTaikiPop(void);
void x1_MenuBgTaskMain(void);

extern void x1_xglVectorLength(float *destination, const Vector4 *vector);
extern void x1_xglMatrixStackUnit(void);
void x1_xglMatrixStackReverse(void);
void x1_xglMatrixStackInverse(void);
void x1_xglMatrixStackScale(const float scale[4]);
void x1_xglMatrixStackTrans(const float translation[4]);
extern void x1_xglMatrixStackRotX(float angle);
extern void x1_xglMatrixStackRotY(float angle);
extern void x1_xglMatrixStackRotZ(float angle);
extern void x1_xglMatrixStackSave(float matrix[4][4]);
unsigned short x1_xglSRand(void);
float x1_xglSin(float angle);
float x1_xglCos(float angle);
void x1_xglVectorScale(Vector4 *destination, const Vector4 *source, float scale);

extern int x1_xglCdReadFile(const char *name, void *buffer, int mode, int flags);
void x1_xglClockRead(XglClock *clock);
extern int x1_xglCdGetFileSize(const char *name);

extern void x1_xglFlagsInitial(void);

extern void x1_xglFontPrint(int x, int y, int color, const char *text);

int x1_xglHddMount(void);
extern int x1_xglHddActivate(int state);
extern int x1_xglHddMcUmount(void);
extern int x1_xglHddMcLoadMount(void);
extern int x1_xglHddMcLoadCore(void *save);

extern unsigned char x1_SaveData[];
extern void x1_xglMcSetMapName(const unsigned char *primary_euc_name, const unsigned char *secondary_euc_name);
void x1_xglMcWriteMapName(char *buffer, int slot);

extern XglPacket *x1_xglPacketGetCurrent(void);

extern void x1_xglPrimAddGifTagDirect(XglPacket *packet, const void *data, int count);

extern int x1_xglSoundStreamMain(void);
extern void x1_xglSoundEffectNormalID(int sound_id, int variant);
void x1_xglSoundSendEffect(void *swd, void *sed, int bank);

extern StudioCamera *x1_xglStudioGetCamera2(int camera_id);
extern void x1_xglStudioChange(int studio_index);
extern StudioCamera *x1_xglStudioMainCameraMove(void);
extern void x1_xglStudioMove(void);

XglTaskPrefix *x1_xglTaskEntryNext(XglTaskScheduler *scheduler, int (*callback)(XglTaskPrefix *task),
                                XglTaskPrefix *entry);
int x1_xglTaskWaitRemove(XglTaskPrefix *task);
void x1_xglTaskExecute(XglTaskScheduler *scheduler);

extern void x1_xglSleep(void);

int x1_xglArxExtract(u32 *dest, u32 *src);

void x1_calcPara2Org(void);

void x1_objRemovePure(ObjectTask *task);

void x1_resultProcInit(void);

char *x1_RgFileSysDataGetName(RgFileSysData *pFile);

void x1_RgGeomRobotSetDir(RgGeom *geom, RgVector direction);

extern void x1_DisposeRgSimpleDB(RgSimpleDB *database);
extern RgSimpleDB *x1_CreateRgSimpleDB(int capacity, int entry_size);

void *x1_RgSingletonIDGet(unsigned int singleton_id);
extern void x1_RgSingletonIDEntry(int singleton_id, void *instance, void (*destructor)(void *instance));

int x1_XrgHostRead(int handle, void *buffer, int size);

extern void x1_XrgCopyMatrix(RgMatrix destination, const RgMatrix source);
extern void x1_XrgCopyVector(RgVector destination, RgVector source);
void x1_XrgSetVectorXYZ(RgVector destination, float x, float y, float z);
void x1_XrgClearVector(RgVector destination);
void x1_XrgSubVector(RgVector destination, RgVector first, RgVector second);
void x1_XrgCalcMatrixXtoZ(RgMatrix matrix, RgVector xAxis, RgVector zAxis);

#endif /* INCLUDE_UMBRELLA_PUBLIC_H */
