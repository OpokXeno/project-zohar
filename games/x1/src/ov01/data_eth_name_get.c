/*
 * OV01 original TU 11: 0x00a2c5a8..0x00a2c9b8 (13 functions)
 */
#include "common.h"
#include "ov01/data_eth_name_get.h"

#define ENEMY_NAME_FIRST_ID 33
#define PLAYER_NAME_COUNT 32
#define PLAYER_ID_ZIGGURAT8 5
/* From this scenario number on, dataPlayerNameGet returns ziggyName for
 * PLAYER_ID_ZIGGURAT8 (the number is a threshold the code compares against). */
#define ZIGGURAT8_NAME_SCENARIO_FIRST 108
#define SPC_NAME_FIRST_ID 45

/*
 * One row of the name tables. The accessors return the address of `name`, so
 * callers read the help text as element [1] through that pointer (menu.c does
 * this for the ethName family).
 */
typedef struct EthNameHelp {
    const char *help;
    const char *initial;
} EthNameHelp;

typedef struct EthName {
    const char *name;
    EthNameHelp text;
} EthName;

extern const char x1_ethNameSelfIncreaseSpeed50Format[];
extern const char x1_ethNameSpeedBoostText[];
extern const char x1_ethNameOneEnemy1xOnly80RiticalText[];
extern const char x1_ethNameRedMarkText[];
extern const char x1_ethNameSelf1xOnlyHPEPRecoveryText[];
extern const char x1_ethNameChargeXText[];
extern const char x1_ethNameSelfFocusEtherAtkText[];
extern const char x1_ethNameEtherShiftBText[];
extern const char x1_ethNameSelfFocusEtherDefText[];
extern const char x1_ethNameEtherShiftAText[];
extern const char x1_ethNameSelfHPRecoveryMidText[];
extern const char x1_ethNameRechargeText[];
extern const char x1_ethNameSelfIncreaseStrDefWhenMOMOText[];
extern const char x1_ethNameBodyguardText[];
extern const char x1_ethNameSelfFocusPhysDefText[];
extern const char x1_ethNameMyGuardText[];
extern const char x1_ethNameReserveText[];
extern const char x1_ethNameAllEnemies1xPerBattleSummonText[];
extern const char x1_ethNameBusterJoeText[];
extern const char x1_ethNameOneEnemy1xPerBattleSummonText[];
extern const char x1_ethNameMagnumJoeText[];
extern const char x1_ethNameSpeedMachineText[];
extern const char x1_ethNameOneAllyBlockStatChangesSupportText[];
extern const char x1_ethNameCoinLockText[];
extern const char x1_ethNameOneEnemyDisableBGEnemiesText[];
extern const char x1_ethNameMistyText[];
extern const char x1_ethNameOneEnemyEvadeDownForBText[];
extern const char x1_ethNameChainText[];
extern const char x1_ethNameOneEnemyStealItemsText[];
extern const char x1_ethNamePsychoPocketText[];
extern const char x1_ethNameSelf1xOnlyReviveWhenFemaleText[];
extern const char x1_ethNameDandyismText[];
extern const char x1_ethNameOneEnemyAllyIncreaseEtherEffectFormat[];
extern const char x1_ethNameEtherFlareText[];
extern const char x1_ethNameSelfIncreasePhysAtkText[];
extern const char x1_ethNamePsychoArmText[];
extern const char x1_ethNameAllEnemies1xPerStarlightNonText[];
extern const char x1_ethNameStarBunnieText[];
extern const char x1_ethNameOneEnemyOnlyDuringStarlightNonText[];
extern const char x1_ethNameStarBellText[];
extern const char x1_ethNameSelf1xPerBattleUseStarlightText[];
extern const char x1_ethNameStarlightText[];
extern const char x1_ethNameOneAlly1xPerStarWindText[];
extern const char x1_ethNameStarActionText[];
extern const char x1_ethNameAllAlliesOnlyDuringStarWindFormat[];
extern const char x1_ethNameStarVeilText[];
extern const char x1_ethNameSelf1xPerBattleUseStarText[];
extern const char x1_ethNameStarWindText[];
extern const char x1_ethNameOneEnemyReduceMEnemyActionFormat[];
extern const char x1_ethNameJunkBeamText[];
extern const char x1_ethNameOneAllyReviveHPRecoveryLowText[];
extern const char x1_ethNameRefineText[];
extern const char x1_ethNameSelfAHeavenlyGiftText[];
extern const char x1_ethNamePrayerText[];
extern const char x1_ethNameOneEnemyPutMEnemyPilotsText[];
extern const char x1_ethNameSheepBeamText[];
extern const char x1_ethNameOneEnemyNonElementalEtherAtkText[];
extern const char x1_ethNameMiracleStarText[];
extern const char x1_ethNameOneEnemyAllyHPRecoveryMidText[];
extern const char x1_ethNameLifeShotText[];
extern const char x1_ethNameAllEnemiesAttackClearAllStText[];
extern const char x1_ethNameLightWingsText[];
extern const char x1_ethNameCText[];
extern const char x1_ethNameAllEnemiesResetAttackWaitTimeText[];
extern const char x1_ethNameCataclysmText[];
extern const char x1_ethNameOneEnemyHPRecoveryDown1Text[];
extern const char x1_ethNameSupremeJudgmentText[];
extern const char x1_ethNameAllAllies1xPerBattleReviveText[];
extern const char x1_ethNameBestAllyText[];
extern const char x1_ethNameLText[];
extern const char x1_ethNameOneEnemyLightningLightningEtherAtkText[];
extern const char x1_ethNameLightningWingsText[];
extern const char x1_ethNameFText[];
extern const char x1_ethNameOneEnemyFireFireEtherAtkText[];
extern const char x1_ethNameFlameWingsText[];
extern const char x1_ethNameAllAlliesClearAllStatusChangesText[];
extern const char x1_ethNamePurifyingStormText[];
extern const char x1_ethNameIText[];
extern const char x1_ethNameOneEnemyIceIceEtherAtkText[];
extern const char x1_ethNameIceWingsText[];
extern const char x1_ethNameHText[];
extern const char x1_ethNameAllAlliesHPRecoveryLowText[];
extern const char x1_ethNameHealingDewText[];
extern const char x1_ethNamePText[];
extern const char x1_ethNameOneEnemyAllyEtherEffectDownFormat[];
extern const char x1_ethNameProtectiveWearText[];
extern const char x1_ethNameAllEnemiesLightningLightningEtherAtkText[];
extern const char x1_ethNameDexEtherLeText[];
extern const char x1_ethNameAllEnemiesFireFireEtherAtkText[];
extern const char x1_ethNameDexEtherFaText[];
extern const char x1_ethNameAllEnemiesIceIceEtherAtkText[];
extern const char x1_ethNameDexEtherRaText[];
extern const char x1_ethNameAllEnemiesBeam1xPerBattleText[];
extern const char x1_ethNameSatelliteText[];
extern const char x1_ethNameSelfEtherAtkDamageAndCostText[];
extern const char x1_ethNameEtherLimitText[];
extern const char x1_ethNameOneEnemyOccasionallyInstantKOHPText[];
extern const char x1_ethNameGateText[];
extern const char x1_ethNameOneEnemyEtherDownForBText[];
extern const char x1_ethNameDownEtherText[];
extern const char x1_ethNameOneEnemyPhysAtkDownForText[];
extern const char x1_ethNameDownForceText[];
extern const char x1_ethNameOneEnemyDexterityDownForBText[];
extern const char x1_ethNameDownDexText[];
extern const char x1_ethNameSelfFocusPhysAtkText[];
extern const char x1_ethNameModeA7Text[];
extern const char x1_ethNameEText[];
extern const char x1_ethNameAllEnemiesSlash1xPerBattleText[];
extern const char x1_ethNameErdeKaiserText[];
extern const char x1_ethNameDText[];
extern const char x1_ethNameAllEnemiesHit1xPerBattleText[];
extern const char x1_ethNameDominionTankText[];
extern const char x1_ethNameTText[];
extern const char x1_ethNameAllEnemiesSlash1xPerBattleText2[];
extern const char x1_ethNameThroniBladeText[];
extern const char x1_ethNameAllEnemiesBeam1xPerBattleText2[];
extern const char x1_ethNameSeraphimBirdText[];
extern const char x1_ethNameOneEnemyOccasionallyInstantKOStealText[];
extern const char x1_ethNameQueenSKissText[];
extern const char x1_ethNameQText[];
extern const char x1_ethNameOneAllyIncreaseSpeed25Format[];
extern const char x1_ethNameQuickText[];
extern const char x1_ethNameSText[];
extern const char x1_ethName1xPerAllySurviveWith1Text[];
extern const char x1_ethNameSafetyLevelText[];
extern const char x1_ethNameOneAllyReviveHPRecoveryMidText[];
extern const char x1_ethNameRevertText[];
extern const char x1_ethNameOneEnemyAllyHPRecoveryMaxText[];
extern const char x1_ethNameMedicaRestText[];
extern const char x1_ethNameJText[];
extern const char x1_ethNameOneEnemyDexterityDownForMText[];
extern const char x1_ethNameJammingText[];
extern const char x1_ethNameBText[];
extern const char x1_ethNameOneAllyIncreaseBoostBy1Text[];
extern const char x1_ethNameBoost1Text[];
extern const char x1_ethNameRText[];
extern const char x1_ethNameOneAllyClearAllStatusChangesText[];
extern const char x1_ethNameRefreshText[];
extern const char x1_ethNameAllAlliesHPRecoveryMidText[];
extern const char x1_ethNameMedicaAllText[];
extern const char x1_ethNameGText[];
extern const char x1_ethNameAllyEscapeFromBattleText[];
extern const char x1_ethNameGoodbyeText[];
extern const char x1_ethNameAText[];
extern const char x1_ethNameOneEnemyAnalyzeItemsAndHPText[];
extern const char x1_ethNameAnalyzeText[];
extern const char x1_ethNameMText[];
extern const char x1_ethNameOneEnemyAllyHPRecoveryLowText[];
extern const char x1_ethNameMedicaText[];
extern const char x1_ethNameDiamondText[];
extern const char x1_ethNameEmeraldText[];
extern const char x1_ethNameRubyText[];
extern const char x1_ethNameSapphireText[];
extern const char x1_ethNameGarnetText[];
extern const char x1_ethNameJunkedCircuitBText[];
extern const char x1_ethNamePreciousStoneText[];
extern const char x1_ethNameKText[];
extern const char x1_ethNameKoboldBladeText[];
extern const char x1_ethNameUText[];
extern const char x1_ethNameUnicornHornText[];
extern const char x1_ethNameOneAllySPts100Text[];
extern const char x1_ethNameSkillUpgradeZText[];
extern const char x1_ethNameOneAllySPts50Text[];
extern const char x1_ethNameSkillUpgradeSText[];
extern const char x1_ethNameOneAllySPts10Text[];
extern const char x1_ethNameSkillUpgradeAText[];
extern const char x1_ethNameOneAllyEPts100Text[];
extern const char x1_ethNameEtherUpgradeZText[];
extern const char x1_ethNameOneAllyEPts50Text[];
extern const char x1_ethNameEtherUpgradeSText[];
extern const char x1_ethNameOneAllyEPts10Text[];
extern const char x1_ethNameEtherUpgradeAText[];
extern const char x1_ethNameOneAllyTPts100Text[];
extern const char x1_ethNameTechUpgradeZText[];
extern const char x1_ethNameOneAllyTPts50Text[];
extern const char x1_ethNameTechUpgradeSText[];
extern const char x1_ethNameOneAllyTPts10Text[];
extern const char x1_ethNameTechUpgradeAText[];
extern const char x1_ethNameOneAllySkillLevel1Text[];
extern const char x1_ethNameSkillUpgradeText[];
extern const char x1_ethNameJunkedCircuitAText[];
extern const char x1_ethNameBarterItemText[];
extern const char x1_ethNameScrapIronText[];
extern const char x1_ethNameAGWSFHPRecoveryText[];
extern const char x1_ethNameFrameRepairZText[];
extern const char x1_ethNameAGWSFHPRecoveryText2[];
extern const char x1_ethNameFrameRepairAText[];
extern const char x1_ethNameAllAlliesSavePointsOnlyHPText[];
extern const char x1_ethNameBioSphereText[];
extern const char x1_ethNameAntiVeilText[];
extern const char x1_ethNameVText[];
extern const char x1_ethNameOneEnemyAllyWPressAtFormat[];
extern const char x1_ethNameVeilText[];
extern const char x1_ethNameOneAllyWPressAtAP6Format[];
extern const char x1_ethNameSpeedStimDXText[];
extern const char x1_ethNameOneAllyWPressAtAP6Text[];
extern const char x1_ethNameDefenseShieldText[];
extern const char x1_ethNameOneAllyIncreasesSpeed50Format[];
extern const char x1_ethNameSpeedStimSXText[];
extern const char x1_ethNameOneAllyWPressAtAP6Format2[];
extern const char x1_ethNameSpeedStimText[];
extern const char x1_ethNameOneAllyHP1Text[];
extern const char x1_ethNameHemlockText[];
extern const char x1_ethNameOneAllyWPressAtAP6Format3[];
extern const char x1_ethNameStimDXText[];
extern const char x1_ethNameOneAllyWPressAtAP6Format4[];
extern const char x1_ethNameStimText[];
extern const char x1_ethNameOneAllyEscapeFromBattleText[];
extern const char x1_ethNameEscapePackText[];
extern const char x1_ethNameOneAllyBoost1Text[];
extern const char x1_ethNameBoosterPackText[];
extern const char x1_ethNameNText[];
extern const char x1_ethNameOneAllyWPressAtAP6Text2[];
extern const char x1_ethNameNeuroStimText[];
extern const char x1_ethNameOneAllyWPressAtAP6Text3[];
extern const char x1_ethNameAntidoteText[];
extern const char x1_ethNameOneAllyWPressAtAP6Text4[];
extern const char x1_ethNameCureAllText[];
extern const char x1_ethNameOneAllyWPressAtAP6Text5[];
extern const char x1_ethNameReviveDXText[];
extern const char x1_ethNameOneAllyWPressAtAP6Text6[];
extern const char x1_ethNameReviveText[];
extern const char x1_ethNameOneAllyWPressAtAP6Text7[];
extern const char x1_ethNameRejuvenatorText[];
extern const char x1_ethNameOneAllyWPressAtAP6Text8[];
extern const char x1_ethNameEtherPackMAXText[];
extern const char x1_ethNameOneAllyWPressAtAP6Text9[];
extern const char x1_ethNameEtherPackDXText[];
extern const char x1_ethNameOneAllyWPressAtAP6Text10[];
extern const char x1_ethNameEtherPackSText[];
extern const char x1_ethNameOneAllyWPressAtAP6Text11[];
extern const char x1_ethNameEtherPackText[];
extern const char x1_ethNameOneEnemyAllyWPressAtText[];
extern const char x1_ethNameMedKitMAXText[];
extern const char x1_ethNameOneEnemyAllyWPressAtText2[];
extern const char x1_ethNameMedKitDXText[];
extern const char x1_ethNameOneEnemyAllyWPressAtText3[];
extern const char x1_ethNameMedKitSText[];
extern const char x1_ethNameOneEnemyAllyWPressAtText4[];
extern const char x1_ethNameMedKitText[];
extern const char x1_ethNamePreventsStopText[];
extern const char x1_ethNameStopGuardText[];
extern const char x1_ethNamePreventsConfusionText[];
extern const char x1_ethNameConfusionGuardText[];
extern const char x1_ethNameDisplaysEnemyHPInformationText[];
extern const char x1_ethNameSearchEyesText[];
extern const char x1_ethNameAutoBoostWhenAttackedCounter10Text[];
extern const char x1_ethNameCBOnText[];
extern const char x1_ethNameIncreasesEtherDefAsAlliesAreText[];
extern const char x1_ethNameLonelyEDUPText[];
extern const char x1_ethNameIncreasesPhysDefAsAlliesAreText[];
extern const char x1_ethNameLonelyPDUPText[];
extern const char x1_ethNameEtherDef42xEffectWhenText[];
extern const char x1_ethNameEDEF4Text[];
extern const char x1_ethNamePhysDef42xEffectWhenText[];
extern const char x1_ethNamePDEF4Text[];
extern const char x1_ethNameReducesSlshPrceTypeDamage20Format[];
extern const char x1_ethNameSword20Text[];
extern const char x1_ethNameReducesBTypeDamage202xFormat[];
extern const char x1_ethNameBeam20Text[];
extern const char x1_ethNameReducesITypeDamage202xFormat[];
extern const char x1_ethNameIce20Text[];
extern const char x1_ethNameReducesLTypeDamage202xFormat[];
extern const char x1_ethNameLightning20Text[];
extern const char x1_ethNameReducesFTypeDamage202xFormat[];
extern const char x1_ethNameFire20Text[];
extern const char x1_ethNameBoost1AtStartOfBattleText[];
extern const char x1_ethNameBattleBC1Text[];
extern const char x1_ethNameStrIncreasesAsHPDecreasesText[];
extern const char x1_ethNameHPStrongText[];
extern const char x1_ethNameIncreaseSPtsEarned252xFormat[];
extern const char x1_ethNameSkillP25Text[];
extern const char x1_ethNameIncreasesEPtsEarned252xFormat[];
extern const char x1_ethNameEtherP25Text[];
extern const char x1_ethNameIncreasesTPtsEarned252xFormat[];
extern const char x1_ethNameTechP25Text[];
extern const char x1_ethNameIncreasesExperiencePoints252xEffectFormat[];
extern const char x1_ethNameExperienceP25Text[];
extern const char x1_ethNameHISlotTechAttackIncreasesInText[];
extern const char x1_ethNameTechAttackACText[];
extern const char x1_ethNameHISlotTechAttackEP0Text[];
extern const char x1_ethNameTechAttackAEText[];
extern const char x1_ethNameWText[];
extern const char x1_ethName2xTechAttackPossibleText[];
extern const char x1_ethNameWSpecialText[];
extern const char x1_ethNameFluctuatingDamageDependingOnHPText[];
extern const char x1_ethNameDamageUDText[];
extern const char x1_ethNameEachTurnAP1CharacterOnlyText[];
extern const char x1_ethNameAP1Text[];
extern const char x1_ethNameIncreasesRareItemAcquisitionRate30Format[];
extern const char x1_ethNameRare30Text[];
extern const char x1_ethNameIncreasesRareItemAcquisitionRate10Format[];
extern const char x1_ethNameRare10Text[];
extern const char x1_ethNameIncreasesMaxEP152xEffectFormat[];
extern const char x1_ethNameEPMAX15Text[];
extern const char x1_ethNameIncreasesMaxHP152xEffectFormat[];
extern const char x1_ethNameHPMAX15Text[];
extern const char x1_ethNameReducesDamage102xEffectWhenFormat[];
extern const char x1_ethNameDamage10Text[];
extern const char x1_ethNameIncreasesCounterRate102xEffectFormat[];
extern const char x1_ethNameCounter10Text[];
extern const char x1_ethNameIncreasesCriticalHitRate52xFormat[];
extern const char x1_ethNameCRTC5Text[];
extern const char x1_ethNameAgility12xEffectWhenCombinedText[];
extern const char x1_ethNameAGL1Text[];
extern const char x1_ethNameEtherDef22xEffectWhenText[];
extern const char x1_ethNameEDEF2Text[];
extern const char x1_ethNameEtherAtk22xEffectWhenText[];
extern const char x1_ethNameEATK2Text[];
extern const char x1_ethNameEvade22xEffectWhenCombinedText[];
extern const char x1_ethNameEVA2Text[];
extern const char x1_ethNameDexterity22xEffectWhenCombinedText[];
extern const char x1_ethNameDEX2Text[];
extern const char x1_ethNamePhysDef22xEffectWhenText[];
extern const char x1_ethNamePDEF2Text[];
extern const char x1_ethNamePhysAtk22xEffectWhenText[];
extern const char x1_ethNamePATK2Text[];
extern const char x1_ethNameAntiVeilSupportEffectText[];
extern const char x1_ethNameEtherPowerUText[];
extern const char x1_ethNameVeilSupportEffectText[];
extern const char x1_ethNameEtherPowerDText[];
extern const char x1_ethNameRecoveryAmountX2Text[];
extern const char x1_ethNameRecoveryDoubleText[];
extern const char x1_ethNameStatusEffectTimeX2Text[];
extern const char x1_ethNameSTDoubleText[];
extern const char x1_ethNameEPConsumption12Text[];
extern const char x1_ethNameEPHalfText[];
extern const char x1_ethNameIncreasesSpeed252xEffectWhenFormat[];
extern const char x1_ethNameSpeed25Text[];
extern const char x1_ethNamePreventsEPDamageText[];
extern const char x1_ethNameEPGuardText[];
extern const char x1_ethNamePreventsAllStatusAbnormalitiesSupportEffectsText[];
extern const char x1_ethNameAllGuardText[];
extern const char x1_ethNamePreventsAttackDisableText[];
extern const char x1_ethNameSpecialGuardText[];
extern const char x1_ethNamePreventsInstantKOText[];
extern const char x1_ethNameKOGuardText[];
extern const char x1_ethNamePreventsPoisonText[];
extern const char x1_ethNamePoisonGuardText[];
extern const char x1_ethNamePreventsSlowText[];
extern const char x1_ethNameSlowGuardText[];
extern const char x1_ethNamePreventsAPHalfText[];
extern const char x1_ethNameAPGuardText[];
extern const char x1_ethNamePreventsEtherAtkDownText[];
extern const char x1_ethNameEATKGuardText[];
extern const char x1_ethNamePreventsLostText[];
extern const char x1_ethNameLostGuardText[];
extern const char x1_ethNamePreventsSleepText[];
extern const char x1_ethNameSleepGuardText[];
extern const char x1_ethNamePreventsPhysDefDownText[];
extern const char x1_ethNamePDEFGuardText[];
extern const char x1_ethNamePreventsPhysAtkDownText[];
extern const char x1_ethNamePATKGuardText[];
extern const char x1_ethNamePreventsEvadeDownText[];
extern const char x1_ethNameEVAGuardText[];
extern const char x1_ethNamePreventsDexterityDownText[];
extern const char x1_ethNameDEXGuardText[];
extern const char x1_ethNamePreventsEPOverconsumptionText[];
extern const char x1_ethNameEPDoubleGuardText[];
extern const char x1_ethNamePreventsBindText[];
extern const char x1_ethNameBindGuardText[];
extern const char x1_ethNamePreventsAttackPoisonText[];
extern const char x1_ethNameAPoisonGuardText[];
extern const char x1_ethNamePreventsCriticalHitText[];
extern const char x1_ethNameCRTCGuardText[];
extern const char x1_ethNameReducesBTypeDamage25Format[];
extern const char x1_ethNameAntiBeamArmorText[];
extern const char x1_ethNameReducesLTypeDamage25Format[];
extern const char x1_ethNameAntiLightningArmorText[];
extern const char x1_ethNameReducesITypeDamage25Format[];
extern const char x1_ethNameAntiIceArmorText[];
extern const char x1_ethNameReducesFTypeDamage25Format[];
extern const char x1_ethNameAntiFireArmorText[];
extern const char x1_ethNameEtherDef6Text[];
extern const char x1_ethNameEFCircuitCText[];
extern const char x1_ethNameEFCircuitBText[];
extern const char x1_ethNameEFCircuitAText[];
extern const char x1_ethNameArmor6Text[];
extern const char x1_ethNameAuxiliaryArmorCText[];
extern const char x1_ethNameArmor4Text[];
extern const char x1_ethNameAuxiliaryArmorBText[];
extern const char x1_ethNameArmor2Text[];
extern const char x1_ethNameAuxiliaryArmorAText[];
extern const char x1_ethNameRecovers10FMaxFHPWhenText[];
extern const char x1_ethNameGuardRecoveryText[];
extern const char x1_ethNameClearsStatusAbnormalitiesWhenGuardingText[];
extern const char x1_ethNameGuardCleanerText[];
extern const char x1_ethNameTunedCircuitText[];
extern const char x1_ethNamePreventsPilotConfusionSleepText[];
extern const char x1_ethNameCockpitGuardText[];
extern const char x1_ethNameWCircuitShieldText[];
extern const char x1_ethNameAPShieldText[];
extern const char x1_ethNamePreventsWearText[];
extern const char x1_ethNameMChipGuardText[];
extern const char x1_ethNamePreventsEtherCrashText[];
extern const char x1_ethNameECircuitShieldText[];
extern const char x1_ethNameGearShieldText[];
extern const char x1_ethNamePreventsEngineStopText[];
extern const char x1_ethNameEngineShieldText[];
extern const char x1_ethNamePreventsPowerLossText[];
extern const char x1_ethNamePowerShieldText[];
extern const char x1_ethNamePreventsDexterityDownEvadeDownText[];
extern const char x1_ethNameScopeShieldText[];
extern const char x1_ethNamePreventsArmorFailureText[];
extern const char x1_ethNameArmorProtectUnitText[];
extern const char x1_ethNameEnablesUseOfBoostText[];
extern const char x1_ethNameBMAXCircuitText[];
extern const char x1_ethNameIncreasesSpeed50Format[];
extern const char x1_ethNameFastCircuit50Text[];
extern const char x1_ethNameFastCircuit25Text[];
extern const char x1_ethNameBoostPackText[];
extern const char x1_ethNameAutoBoostWhenAttackedCounter10Text2[];
extern const char x1_ethNameRevengePowerText[];
extern const char x1_ethNameFieldRingText[];
extern const char x1_ethNameBladeSoulText[];
extern const char x1_ethNameScopeText[];
extern const char x1_ethNameEtherDef4Text[];
extern const char x1_ethNameOrangeRingSText[];
extern const char x1_ethNameEtherAtk4Text[];
extern const char x1_ethNamePurpleRingSText[];
extern const char x1_ethNameEvade4Text[];
extern const char x1_ethNameCobaltRingSText[];
extern const char x1_ethNameDexterity4Text[];
extern const char x1_ethNameBlueRingSText[];
extern const char x1_ethNamePhysDef4Text[];
extern const char x1_ethNameGreenRingSText[];
extern const char x1_ethNamePhysAtk4Text[];
extern const char x1_ethNameRedRingSText[];
extern const char x1_ethNameAntiVeilSupportEffectText2[];
extern const char x1_ethNameRedTopazText[];
extern const char x1_ethNameBlueTopazText[];
extern const char x1_ethNameIncreasesStrAsHPDecreasesText[];
extern const char x1_ethNameBravesoulText[];
extern const char x1_ethNameIncreasesExperiencePoints25Format[];
extern const char x1_ethNameMasterSPendantText[];
extern const char x1_ethNameLifeStoneText[];
extern const char x1_ethNameGeminiClockText[];
extern const char x1_ethNameAngelRingText[];
extern const char x1_ethNameIncreasesHISlotTechAttackCriticalText[];
extern const char x1_ethNameBattleMaskText[];
extern const char x1_ethNameDoubleBusterText[];
extern const char x1_ethNameIncreasesSpeed25Format[];
extern const char x1_ethNameSpeedShoesText[];
extern const char x1_ethNameGoldenDiceText[];
extern const char x1_ethNameEachTurnAP1CharactersOnlyText[];
extern const char x1_ethNameCommanderSCrestText[];
extern const char x1_ethNameIncreasesRareItemAcquisitionRate30Format2[];
extern const char x1_ethNameCatBurglarGlovesText[];
extern const char x1_ethNameIncreasesRareItemAcquisitionRate10Format2[];
extern const char x1_ethNameThiefRingText[];
extern const char x1_ethNameIncreasesMaxEP15Format[];
extern const char x1_ethNameSilverCrownText[];
extern const char x1_ethNameYText[];
extern const char x1_ethNameIncreasesMaxHP15Format[];
extern const char x1_ethNameYamatoBeltText[];
extern const char x1_ethNameDamageDown10Format[];
extern const char x1_ethNameCrossText[];
extern const char x1_ethNameIncreasesCounterRate1012Format[];
extern const char x1_ethNameSamuraiHeartText[];
extern const char x1_ethNameIncreasesCriticalHitRate5Format[];
extern const char x1_ethNameHunterGoggleText[];
extern const char x1_ethNameAgility1Text[];
extern const char x1_ethNameWhiteRingText[];
extern const char x1_ethNameOText[];
extern const char x1_ethNameEtherDef2Text[];
extern const char x1_ethNameOrangeRingText[];
extern const char x1_ethNameEtherAtk2Text[];
extern const char x1_ethNamePurpleRingText[];
extern const char x1_ethNameEvade2Text[];
extern const char x1_ethNameKoboldRingText[];
extern const char x1_ethNameDexterity2Text[];
extern const char x1_ethNameBlueRingText[];
extern const char x1_ethNamePhysDef2Text[];
extern const char x1_ethNameGreenRingText[];
extern const char x1_ethNamePhysAtk2Text[];
extern const char x1_ethNameRedRingText[];
extern const char x1_ethNameChakraShieldText[];
extern const char x1_ethNamePreventsAttackDisableText2[];
extern const char x1_ethNameSoldierSHonorText[];
extern const char x1_ethNamePreventsInstantKOText2[];
extern const char x1_ethNameDefibrillatorVestText[];
extern const char x1_ethNamePreventsPoisonText2[];
extern const char x1_ethNameSnakeHunterText[];
extern const char x1_ethNamePreventsSlowText2[];
extern const char x1_ethNameClockShieldText[];
extern const char x1_ethNamePreventsAPHalfText2[];
extern const char x1_ethNameJadeMaskText[];
extern const char x1_ethNamePreventsEtherAtkDownText2[];
extern const char x1_ethNameSpiritPendantText[];
extern const char x1_ethNamePreventsPhysDefDownText2[];
extern const char x1_ethNameGuardPendantText[];
extern const char x1_ethNamePreventsPhysAtkDownText2[];
extern const char x1_ethNamePowerBraceText[];
extern const char x1_ethNamePreventsEvadeDownText2[];
extern const char x1_ethNameHyperShoesText[];
extern const char x1_ethNamePreventsDexterityDownText2[];
extern const char x1_ethNameSniperGogglesText[];
extern const char x1_ethNamePreventsEPOverconsumptionText2[];
extern const char x1_ethNameRuneCrystalText[];
extern const char x1_ethNamePreventsCurseText[];
extern const char x1_ethNameWoodenIdolText[];
extern const char x1_ethNameVenomBlockText[];
extern const char x1_ethNamePreventsCriticalHitsText[];
extern const char x1_ethNameTraumaPlateText[];
extern const char x1_ethNameAuxiliaryArmorForArmsPhysDefText[];
extern const char x1_ethNameProtectorText[];
extern const char x1_ethNameIncreasesEPtsEarned25PhysFormat[];
extern const char x1_ethNameStarHatText[];
extern const char x1_ethNamePreventsLostPhysDef4Text[];
extern const char x1_ethNameMagicalHatText[];
extern const char x1_ethNamePreventsSleepPhysDef4Text[];
extern const char x1_ethNameNightwalkerText[];
extern const char x1_ethNameHatReserveText[];
extern const char x1_ethNameMatchesTechtronClothesOutfitPhysDefText[];
extern const char x1_ethNameTechtronHelmetText[];
extern const char x1_ethNameMatchesRubySuitOutfitPhysDefText[];
extern const char x1_ethNameRubyHelmetText[];
extern const char x1_ethNameSpaceUseHelmetPhysDef4Text[];
extern const char x1_ethNameSpaceHelmetText[];
extern const char x1_ethNameMatchesSurvivalWearOutfitPhysDefText[];
extern const char x1_ethNameCowboyHatText[];
extern const char x1_ethNameMatchesMetalWearOutfitPhysDefText[];
extern const char x1_ethNameMetalHelmetText[];
extern const char x1_ethNameIncreasesTPtsEarned25PhysFormat[];
extern const char x1_ethNameSwimsuitText[];
extern const char x1_ethNameSpecialClothingReserveText[];
extern const char x1_ethNameIncreasesEtherDefAsAlliesAreText2[];
extern const char x1_ethNameSpiritText[];
extern const char x1_ethNameIncreasesPhysDefAsAlliesAreText2[];
extern const char x1_ethNameSoulText[];
extern const char x1_ethNameReducesSlshPrceTypeDamage20Format2[];
extern const char x1_ethNameCoatSwordText[];
extern const char x1_ethNameReducesBTypeDamage20PhysFormat[];
extern const char x1_ethNameCoatBeamText[];
extern const char x1_ethNameReducesITypeDamage20PhysFormat[];
extern const char x1_ethNameCoatIceText[];
extern const char x1_ethNameReducesLTypeDamage20PhysFormat[];
extern const char x1_ethNameCoatLightningText[];
extern const char x1_ethNameReducesFTypeDamage20PhysFormat[];
extern const char x1_ethNameCoatFireText[];
extern const char x1_ethNameIncreasesSPtsEarned25PhysFormat[];
extern const char x1_ethNameCraftApronText[];
extern const char x1_ethNamePreventsAllStatusEffectsAbnormalitiesPhysText[];
extern const char x1_ethNameShieldArmorText[];
extern const char x1_ethNameCyborgArmorUnitPhysDef44Text[];
extern const char x1_ethNameVOLG50Text[];
extern const char x1_ethNameCyborgArmorUnitPhysDef36Text[];
extern const char x1_ethNameVOLG40Text[];
extern const char x1_ethNameCyborgArmorUnitPhysDef28Text[];
extern const char x1_ethNameVOLG30Text[];
extern const char x1_ethNameCyborgArmorUnitPhysDef16Text[];
extern const char x1_ethNameVOLG20Text[];
extern const char x1_ethNameCyborgArmorUnitPhysDef3Text[];
extern const char x1_ethNameVOLG10Text[];
extern const char x1_ethNameClothingMadeForAdventureEnthusiastsPhysText[];
extern const char x1_ethNameSurvivalWearText[];
extern const char x1_ethNameJpText[];
extern const char x1_ethNameRegularClothingReserveText[];
extern const char x1_ethNameKOSMOSArmorUnitPhysDefText[];
extern const char x1_ethNameDUnitV6Text[];
extern const char x1_ethNameKOSMOSArmorUnitPhysDefText2[];
extern const char x1_ethNameDUnitV5Text[];
extern const char x1_ethNameKOSMOSArmorUnitPhysDefText3[];
extern const char x1_ethNameDUnitV4Text[];
extern const char x1_ethNameKOSMOSArmorUnitPhysDefText4[];
extern const char x1_ethNameDUnitV3Text[];
extern const char x1_ethNameKOSMOSArmorUnitPhysDefText5[];
extern const char x1_ethNameDUnitV2Text[];
extern const char x1_ethNameKOSMOSArmorUnitPhysDefText6[];
extern const char x1_ethNameDUnitV1Text[];
extern const char x1_ethNameTheLatestTopOfTheLineText[];
extern const char x1_ethNameTechtronClothesText[];
extern const char x1_ethNameReinforcedClothingThatGeneratesADefensiveText[];
extern const char x1_ethNameRubySuitText[];
extern const char x1_ethNameHasEDEF4SkillPhysDefText[];
extern const char x1_ethNameNeoArmorText[];
extern const char x1_ethNameHasPDEF4SkillPhysDefText[];
extern const char x1_ethNameNeoArmorText2[];
extern const char x1_ethNameReinforcedClothingMadeForBattlesInText[];
extern const char x1_ethNameBattleGearText[];
extern const char x1_ethNameReinforcedClothingThatAutoAdjustsToText[];
extern const char x1_ethNameStylishArmorText[];
extern const char x1_ethNameClothingWovenOutOfHighStrengthText[];
extern const char x1_ethNameFiberSuitText[];
extern const char x1_ethNameClothingWovenWithSpecialAlloyThreadsText[];
extern const char x1_ethNameMetalWearText[];
extern const char x1_ethNameUniformForFemaleVectorEmployeesPhysText[];
extern const char x1_ethNameUniformText[];
extern const char x1_ethNameAllAirPierceFederationArmyHandText[];
extern const char x1_ethNameAllAlliesEtherShieldDefensiveShieldText[];
extern const char x1_ethNameDEFVXText[];
extern const char x1_ethNameAllAirBeamEA300LanceManufacturedFormat[];
extern const char x1_ethNameLWVX2Text[];
extern const char x1_ethNameSingleNearSlashWACTElectroText[];
extern const char x1_ethNameERVXText[];
extern const char x1_ethNameAllAirHitFederationArmyMissileText[];
extern const char x1_ethNameSMP53AGText[];
extern const char x1_ethNameAllAirSECMPodManufacturedText[];
extern const char x1_ethNameECM2VXText[];
extern const char x1_ethNameSingleLineSECMPodManufacturedText[];
extern const char x1_ethNameECM1VXText[];
extern const char x1_ethNameAllAirBeamEA250FederationArmyFormat[];
extern const char x1_ethNameAIRDAG2Text[];
extern const char x1_ethNameSingleLineBeamEA600FederationArmyFormat[];
extern const char x1_ethNameBBCAG5Text[];
extern const char x1_ethNameDefenseShieldManufacturedByVectorText[];
extern const char x1_ethNameSHD12VXText[];
extern const char x1_ethNameDefenseFederationArmyShieldText[];
extern const char x1_ethNameSHD02AGText[];
extern const char x1_ethNameSingleAirBeamEA130DefenseFederationFormat[];
extern const char x1_ethNameSHB67AGText[];
extern const char x1_ethNameAllAirHitFederationArmyLargeText[];
extern const char x1_ethNameBMPAG5Text[];
extern const char x1_ethNameSingleLinePierceFederationArmyLongText[];
extern const char x1_ethNameLCAG5Text[];
extern const char x1_ethNameAllAirBeamEA130WideBeamFormat[];
extern const char x1_ethNameBMP45VXText[];
extern const char x1_ethNameAIRCAG2Text[];
extern const char x1_ethNameEnemiesAllAlliesAirSChaffText[];
extern const char x1_ethNameCB85VXText[];
extern const char x1_ethNameSingleLineBeamEA200FederationArmyFormat[];
extern const char x1_ethNameBL24AGText[];
extern const char x1_ethNameHMPAG5Text[];
extern const char x1_ethNameAllAirHitFederationArmyHandText[];
extern const char x1_ethNameHMP33AGText[];
extern const char x1_ethNameHGGAG5Text[];
extern const char x1_ethNameSingleLinePierceWACTFederationText[];
extern const char x1_ethNameGLG76AGText[];
extern const char x1_ethNameSingleLineFireWACTFederationText[];
extern const char x1_ethNameGRD20AGText[];
extern const char x1_ethNameSingleLineFireEA150WACTFormat[];
extern const char x1_ethNameFLM64AGText[];
extern const char x1_ethNameSingleNearPierceFederationArmyBunkerText[];
extern const char x1_ethNamePB55AGText[];
extern const char x1_ethNameSingleNearSlashWACTLancerText[];
extern const char x1_ethNameLM11VXText[];
extern const char x1_ethNameSingleNearSlashBeamWACTText[];
extern const char x1_ethNameBSW13AGText[];
extern const char x1_ethNameSingleLineBeamEA185WACTFormat[];
extern const char x1_ethNameBA15VXText[];
extern const char x1_ethNameSingleLineBeamEA300LongBeamFormat[];
extern const char x1_ethNameLG100VXText[];
extern const char x1_ethNameSingleLineBeamEA120WACTFormat[];
extern const char x1_ethNameLG24VXText[];
extern const char x1_ethNameSingleLinePierceWACTFederationText2[];
extern const char x1_ethNameLG10AGText[];
extern const char x1_ethNameSingleLinePierceWACTSubmachineText[];
extern const char x1_ethNameSMG32VXText[];
extern const char x1_ethNameSingleLinePierceWACTFederationText3[];
extern const char x1_ethNameSMG99AGText[];
extern const char x1_ethNameSingleNearHitFederationArmyHeavyText[];
extern const char x1_ethNameHMRAG5Text[];
extern const char x1_ethNameSingleNearSlashWACTFederationText[];
extern const char x1_ethNameWCT02AG4Text[];
extern const char x1_ethNameSingleNearHitWACTFederationText[];
extern const char x1_ethNameHMR55AGText[];
extern const char x1_ethNameHG75VXText[];
extern const char x1_ethNameSingleLinePierceWACTHandgunText[];
extern const char x1_ethNameHG45VXText[];
extern const char x1_ethNameSingleNearPierceWACTFederationText[];
extern const char x1_ethNameDLCO2AG4Text[];
extern const char x1_ethNameSingleNearSlashWACTVectorText[];
extern const char x1_ethNameSWD34VXText[];
extern const char x1_ethNameSingleNearSlashWACTFederationText2[];
extern const char x1_ethNameSWD21AGText[];
extern const char x1_ethNameSingleNearSlashWACTFederationText3[];
extern const char x1_ethNameAXE11AGText[];
extern const char x1_ethNameSingleNearHitText[];
extern const char x1_ethNameHANDText[];
extern const char x1_ethNameShionSpecialWeaponManufacturedByVectorText[];
extern const char x1_ethNameMWSText[];
extern const char x1_ethNameJrLegendaryGunHailedAsTheText[];
extern const char x1_ethNameBLOOD9Text[];
extern const char x1_ethNameJrAnOriginalGunMadeByText[];
extern const char x1_ethNameCROSSText[];
extern const char x1_ethNameJrSecondGenerationGunBySaifarText[];
extern const char x1_ethNameSAIFAR45Text[];
extern const char x1_ethNameJrAnHeirloomQualityAntiqueGunText[];
extern const char x1_ethNameMAKAROVText[];
extern const char x1_ethNameJrStandardRookCoGunText[];
extern const char x1_ethNameROOK505Text[];
extern const char x1_ethNameAllLineHitZiggySMissileText[];
extern const char x1_ethNameMSP89SXText[];
extern const char x1_ethNameAllLineBeamEA135ZiggySFormat[];
extern const char x1_ethNameBMP55SXText[];
extern const char x1_ethNameMOMOSlowAgainstBGTypesText[];
extern const char x1_ethNamePenguinRodText[];
extern const char x1_ethNameMOMOScepterWithConcentratedEnergyWithinText[];
extern const char x1_ethNameDragonRodText[];
extern const char x1_ethNameMOMOAHeroSScepterMadeText[];
extern const char x1_ethNameSaintRodText[];
extern const char x1_ethNameMOMOConfusionAgainstBGTypesText[];
extern const char x1_ethNameWHammerRodText[];
extern const char x1_ethNameMOMOScepterMadeFromRareMaterialsText[];
extern const char x1_ethNameMithrilRodText[];
extern const char x1_ethNameMOMOLightPowerfulScepterPhysAtkText[];
extern const char x1_ethNamePlatinumRodText[];
extern const char x1_ethNameMOMOHardAndHeavyBattleScepterText[];
extern const char x1_ethNameMetalRodText[];
extern const char x1_ethNameMOMOTypicalSelfDefenseScepterPhysText[];
extern const char x1_ethNameBattleRodText[];
extern const char x1_ethNameAllLineNoneEA300ScytheThatFormat[];
extern const char x1_ethNameFSCYTHEText[];
extern const char x1_ethNameSingleLinePierceShortRailCannonText[];
extern const char x1_ethNameFRSHOTText[];
extern const char x1_ethNameSingleLineBeamEA120DragonSkullFormat[];
extern const char x1_ethNameFBSHOTText[];
extern const char x1_ethNameAllAirHitArmMissilePodText[];
extern const char x1_ethNameFMSHOTText[];
extern const char x1_ethNameSingleLinePierceTripleGatlingGunText[];
extern const char x1_ethNameFGSHOTText[];
extern const char x1_ethNameChaosWornOutGlovesWithHolesText[];
extern const char x1_ethNameHoleyGlovesText[];
extern const char x1_ethNameChaosGlovesForDoItYourselfersText[];
extern const char x1_ethNameWorkGlovesText[];
extern const char x1_ethNameChaosTypicalRidingGlovesForWinterText[];
extern const char x1_ethNameRiderGlovesText[];
extern const char x1_ethNameChaosMilitaryIssueGlovesMadeOfText[];
extern const char x1_ethNameNavyGlovesText[];
extern const char x1_ethNameChaosGlovesUsedWhenWorkingInText[];
extern const char x1_ethNameSpaceGlovesText[];
extern const char x1_ethNameReserve10Text[];
extern const char x1_ethNameReserve9Text[];
extern const char x1_ethNameReserve8Text[];
extern const char x1_ethNameReserve7Text[];
extern const char x1_ethNameReserve6Text[];
extern const char x1_ethNameReserve5Text[];
extern const char x1_ethNameReserve4Text[];
extern const char x1_ethNameReserve3Text[];
extern const char x1_ethNameReserve2Text[];
extern const char x1_ethNameReserve1Text[];
extern const char x1_ethNameLCAG5LongCannonAmmoText[];
extern const char x1_ethNameLCB1Text[];
extern const char x1_ethNameHGGAG5GatlingGunBulletsText[];
extern const char x1_ethNameHGGB1Text[];
extern const char x1_ethNameHMPAG5HandMissilePodAmmoText[];
extern const char x1_ethNameHMPB1Text[];
extern const char x1_ethNameBMPB1Text[];
extern const char x1_ethNameECM2VXECMPodBulletsWearText[];
extern const char x1_ethNameECM2B5Text[];
extern const char x1_ethNameECM2VXECMPodBulletsSlowText[];
extern const char x1_ethNameECM2B4Text[];
extern const char x1_ethNameECM2VXECMPodBulletsDexterityText[];
extern const char x1_ethNameECM2B3Text[];
extern const char x1_ethNameECM2VXECMPodBulletsPhysText[];
extern const char x1_ethNameECM2B2Text[];
extern const char x1_ethNameECM2VXECMPodBulletsPhysText2[];
extern const char x1_ethNameECM2B1Text[];
extern const char x1_ethNameSMG32VXSubmachineGunBulletsText[];
extern const char x1_ethNameSMG32B1Text[];
extern const char x1_ethNameSMP53AGMissilePodAmmoText[];
extern const char x1_ethNameSMP53B1Text[];
extern const char x1_ethNameAXE11B1Text[];
extern const char x1_ethNameGLG76AGGatlingGunBulletsText[];
extern const char x1_ethNameGLG76B1Text[];
extern const char x1_ethNameHG75VXHandgunBulletsText[];
extern const char x1_ethNameHG75B1Text[];
extern const char x1_ethNameECM1VXECMPodBulletsWearText[];
extern const char x1_ethNameECM1B5Text[];
extern const char x1_ethNameECM1VXECMPodBulletsSlowText[];
extern const char x1_ethNameECM1B4Text[];
extern const char x1_ethNameECM1VXECMPodBulletsDexterityText[];
extern const char x1_ethNameECM1B3Text[];
extern const char x1_ethNameECM1VXECMPodBulletsArmorText[];
extern const char x1_ethNameECM1B2Text[];
extern const char x1_ethNameECM1VXECMPodBulletsPowerText[];
extern const char x1_ethNameECM1B1Text[];
extern const char x1_ethNameCB85B5Text[];
extern const char x1_ethNameCB85VXChaffBoxBulletsPhysDefText[];
extern const char x1_ethNameCB85B4Text[];
extern const char x1_ethNameCB85VXChaffBoxBulletsPhysAtkText[];
extern const char x1_ethNameCB85B3Text[];
extern const char x1_ethNameCB85VXChaffBoxBulletsEtherAtkText[];
extern const char x1_ethNameCB85B2Text[];
extern const char x1_ethNameCB85VXChaffBoxBulletsDexterityDownText[];
extern const char x1_ethNameCB85B1Text[];
extern const char x1_ethNameNoBulletsText[];
extern const char x1_ethNameLG100B1Text[];
extern const char x1_ethNameHMP33HandMissilePodAmmoText[];
extern const char x1_ethNameHMP33B1Text[];
extern const char x1_ethNameGRD20AGGrenadeAmmoText[];
extern const char x1_ethNameGRD20B1Text[];
extern const char x1_ethNameSMG99AGSubmachineGunBulletsText[];
extern const char x1_ethNameSMG99B1Text[];
extern const char x1_ethNameLG10AGRifleBulletsText[];
extern const char x1_ethNameLG10B1Text[];
extern const char x1_ethNameHG45VXHandgunBulletsText[];
extern const char x1_ethNameHG45B1Text[];
extern const char x1_ethNameJrBulletsForCROSSEtherAtkText[];
extern const char x1_ethNameCS700UVLText[];
extern const char x1_ethNameJrBulletsForCROSSPhysDefText[];
extern const char x1_ethNameCS700DFDText[];
extern const char x1_ethNameJrBulletsForCROSSPhysAtkText[];
extern const char x1_ethNameCS700PWDText[];
extern const char x1_ethNameJrBulletsForCROSSSlowAgainstText[];
extern const char x1_ethNameCS700SLWText[];
extern const char x1_ethNameJrBulletsForBLOOD9PhysAtkText[];
extern const char x1_ethNameBD900Text[];
extern const char x1_ethNameJrBulletsForCROSSPhysAtkText2[];
extern const char x1_ethNameCS700Text[];
extern const char x1_ethNameJrBulletsForSAIFARPhysAtkText[];
extern const char x1_ethNameSR500Text[];
extern const char x1_ethNameJrBulletsForROOK505PhysAtkText[];
extern const char x1_ethNameRK280Text[];
extern const char x1_ethNameJrValuableBulletsForMAKAROVGunText[];
extern const char x1_ethNameMAKAROVBulletsText[];
extern const char x1_ethNameJrBulletsForROOK505PhysAtkText2[];
extern const char x1_ethNameRK200Text[];
extern const char x1_ethNameMSS580Text[];
extern const char x1_ethNameMSS560Text[];
extern const char x1_ethNameZiggyMissilesForMSP89SXPhysAtkText[];
extern const char x1_ethNameMSS540Text[];
extern const char x1_ethNameMSS520Text[];
extern const char x1_ethNameZiggyMissilesForMSP89SXPhysAtkText2[];
extern const char x1_ethNameMSS500Text[];
extern const char x1_ethNameKRS54VText[];
extern const char x1_ethNameKMS38VText[];
extern const char x1_ethNameKGS16VText[];
extern const char x1_ethNameKMS36VText[];
extern const char x1_ethNameKRS52VText[];
extern const char x1_ethNameKMS34VText[];
extern const char x1_ethNameKGS14VText[];
extern const char x1_ethNameKOSMOSBulletsForFRSHOTText[];
extern const char x1_ethNameKRS50VText[];
extern const char x1_ethNameKMS32VText[];
extern const char x1_ethNameKGS12VText[];
extern const char x1_ethNameKOSMOSBulletsForFMSHOTText[];
extern const char x1_ethNameKMS30VText[];
extern const char x1_ethNameKOSMOSBulletsForFGSHOTText[];
extern const char x1_ethNameKGS10VText[];
extern const char x1_ethNameBXS015VText[];
extern const char x1_ethNameBXS014VText[];
extern const char x1_ethNameBXS013VText[];
extern const char x1_ethNameBXS012VText[];
extern const char x1_ethNameBXS011VText[];
extern const char x1_ethNameBXS010VText[];
extern const char x1_ethNameBXS009VText[];
extern const char x1_ethNameBXS008VText[];
extern const char x1_ethNameBXS007VText[];
extern const char x1_ethNameBXS006VText[];
extern const char x1_ethNameShionTechAttackShockBladePhysText[];
extern const char x1_ethNameBXS005VText[];
extern const char x1_ethNameShionTechAttackShockBladePhysText2[];
extern const char x1_ethNameBXS004VText[];
extern const char x1_ethNameShionTechAttackShockBladeArmorText[];
extern const char x1_ethNameBXS003VText[];
extern const char x1_ethNameShionTechAttackShockBladePowerText[];
extern const char x1_ethNameBXS002VText[];
extern const char x1_ethNameShionTechAttackShockBladeSlowText[];
extern const char x1_ethNameBXS001VText[];
extern const char x1_ethNameRushText[];
extern const char x1_ethNameRifleShotText[];
extern const char x1_ethNameHipShotText[];
extern const char x1_ethNameCrossfireText[];
extern const char x1_ethNameCoinSnapText[];
extern const char x1_ethNameTrickShotText[];
extern const char x1_ethNameSouthpawText[];
extern const char x1_ethNameCrossShotText[];
extern const char x1_ethNameCosmicFlipText[];
extern const char x1_ethNameFlowerStormText[];
extern const char x1_ethNameDreamWhirlText[];
extern const char x1_ethNameTwinStarsText[];
extern const char x1_ethNameMelodyRayText[];
extern const char x1_ethNameStardustText[];
extern const char x1_ethNameJackBladeText[];
extern const char x1_ethNameLaserSwingText[];
extern const char x1_ethNameIgnitionText[];
extern const char x1_ethNameJackKnifeText[];
extern const char x1_ethNameLaserBladeText[];
extern const char x1_ethNameHighKickText[];
extern const char x1_ethNameSpinKickText[];
extern const char x1_ethNameCherryBombText[];
extern const char x1_ethNameStunShockText[];
extern const char x1_ethNamePowerKickText[];
extern const char x1_ethNameFirecrackerText[];
extern const char x1_ethNameKnuckleText[];
extern const char x1_ethNameNEEDLEText[];
extern const char x1_ethNameSWORDText[];
extern const char x1_ethNameSSAULTText[];
extern const char x1_ethNameBLASTERText[];
extern const char x1_ethNamePUNCHText[];
extern const char x1_ethNameStarThrustText[];
extern const char x1_ethNameAngelShotText[];
extern const char x1_ethNameElectroUpperText[];
extern const char x1_ethNameSeraphimRushText[];
extern const char x1_ethNameArrowText[];
extern const char x1_ethNameTornadoSlashText[];
extern const char x1_ethNameOneEnemyLineSpiritAGunText[];
extern const char x1_ethNameSoulRhapsodyText[];
extern const char x1_ethNameAllEnemiesAirPierceSnipeFromText[];
extern const char x1_ethNameAngelicRequiemText[];
extern const char x1_ethNameAllEnemiesAirSpiritAttackWithText[];
extern const char x1_ethNameMysticNocturneText[];
extern const char x1_ethNameOneEnemyLinePierceConcentratedHeavyText[];
extern const char x1_ethNameLastSymphonyText[];
extern const char x1_ethNameAllEnemiesLinePierceCoinShotText[];
extern const char x1_ethNameStormWaltzText[];
extern const char x1_ethNameOneEnemyLineSpiritAttackWithText[];
extern const char x1_ethNameMoonlitSerenadeText[];
extern const char x1_ethNameOneEnemyLinePierceCrossShotText[];
extern const char x1_ethNamePreludeToBattleText[];
extern const char x1_ethNameOneEnemyLineCanBeUsedText[];
extern const char x1_ethNameMagicCasterText[];
extern const char x1_ethNameOneEnemyLineBeamCanBeText[];
extern const char x1_ethNameMOMOSKissText[];
extern const char x1_ethNameOneEnemyNearHitTurnGText[];
extern const char x1_ethNameDarkScepterText[];
extern const char x1_ethNameAllEnemiesAirPierceAttackWithText[];
extern const char x1_ethNameAngelArrowText[];
extern const char x1_ethNameAllEnemiesAirHitStrikeWithText[];
extern const char x1_ethNameStarCannonText[];
extern const char x1_ethNameOneEnemyLineNoneAttackFromText[];
extern const char x1_ethNameMeteorStormText[];
extern const char x1_ethNameOneEnemyNearSlashSlashWithText[];
extern const char x1_ethNameFloralTempestText[];
extern const char x1_ethNameOneEnemyNearHitStrikeWithText[];
extern const char x1_ethNameStarStrikeText[];
extern const char x1_ethNameOneEnemyNearSlashFireFireText[];
extern const char x1_ethNameHellFireText[];
extern const char x1_ethNameAllEnemiesAirLightningLightningAttackText[];
extern const char x1_ethNameExecutionerText[];
extern const char x1_ethNameOneEnemyNearPierceACrossedText[];
extern const char x1_ethNameCrossLancerText[];
extern const char x1_ethNameOneEnemyNearSlashATornadoText[];
extern const char x1_ethNameCycloneText[];
extern const char x1_ethNameAllEnemiesAirFireFireAttackText[];
extern const char x1_ethNameMeteorShotText[];
extern const char x1_ethNameOneEnemyLineLightningLightningAttackText[];
extern const char x1_ethNameLightningFistText[];
extern const char x1_ethNameOneEnemyNearHitFireHundredText[];
extern const char x1_ethNameCyberKickText[];
extern const char x1_ethNameAllEnemiesAirBeamRainOfText[];
extern const char x1_ethNameRainBladeText[];
extern const char x1_ethNameOneEnemyNearSlashBeamSliceText[];
extern const char x1_ethNameLunarBladeText[];
extern const char x1_ethNameOneEnemyNearHitSSlowText[];
extern const char x1_ethNameGravityWellText[];
extern const char x1_ethNameOneEnemyNearS1TimeText[];
extern const char x1_ethNameEtherAmpText[];
extern const char x1_ethNameOneEnemyNearHitFireViciousText[];
extern const char x1_ethNameThermalBlastText[];
extern const char x1_ethNameOneEnemyNearPierceSDifferentText[];
extern const char x1_ethNameShockBladeText[];
extern const char x1_ethNameOneEnemyLineBeamConcentratedEtherText[];
extern const char x1_ethNameSpellRayText[];
extern const char x1_ethNameOneEnemyNearHitLightningLightningText[];
extern const char x1_ethNameLightningBlastText[];
extern const char x1_ethNameOneEnemyNearHitAttackWithText[];
extern const char x1_ethNameRDRAGONText[];
extern const char x1_ethNameOneEnemyNearHitAttackWithText2[];
extern const char x1_ethNameRHAMMERText[];
extern const char x1_ethNameOneEnemyLineSMultipleStatusText[];
extern const char x1_ethNameSCHAINText[];
extern const char x1_ethNameXText[];
extern const char x1_ethNameAllEnemiesLineBeamAbdominalSpreadText[];
extern const char x1_ethNameXBUSTERText[];
extern const char x1_ethNameOneEnemyNearPierceAttackWithText[];
extern const char x1_ethNameRDRILLText[];
extern const char x1_ethNameOneEnemyLineBeamAttackWithText[];
extern const char x1_ethNameRCANNONText[];
extern const char x1_ethNameOneEnemyNearSlashAttackWithText[];
extern const char x1_ethNameRBLADEText[];
extern const char x1_ethNameOneEnemyNearPierceSpiritOnlyText[];
extern const char x1_ethNameDivineSpearText[];
extern const char x1_ethNameAllEnemiesAirIceHurlDownText[];
extern const char x1_ethNameArcticBlastText[];
extern const char x1_ethNameOneEnemyLineSCurseAgainstText[];
extern const char x1_ethNameDemonBanisherText[];
extern const char x1_ethNameOneEnemyNearSpiritSPilotText[];
extern const char x1_ethNameChainedBlastText[];
extern const char x1_ethNameAllEnemiesAirSpiritGiantChiText[];
extern const char x1_ethNameAngelBlowText[];
extern const char x1_ethNameOneEnemyNearSlashLightningSlashText[];
extern const char x1_ethNameHeavenSWrathText[];
extern const char x1_ethNameOneEnemyLineSpiritAChiText[];
extern const char x1_ethNameLunarSealText[];
extern const char x1_ethNameOneEnemyNearHitSpiritImpactText[];
extern const char x1_ethNameAngelWingsText[];
extern const char x1_ethNameBOSS120Text[];
extern const char x1_ethNameAlbedoText[];
extern const char x1_ethNameBOSS032Text[];
extern const char x1_ethNameBOSS031Text[];
extern const char x1_ethNameMintiaText[];
extern const char x1_ethNameGreatJoeText[];
extern const char x1_ethNameBOSS028Text[];
extern const char x1_ethNameBOSS027Text[];
extern const char x1_ethNameSophiePeithosText[];
extern const char x1_ethNameRatatoskText[];
extern const char x1_ethNameJaldabaothText[];
extern const char x1_ethNameBOSS023Text[];
extern const char x1_ethNameBOSS022Text[];
extern const char x1_ethNameSimeonText[];
extern const char x1_ethNameMargulisText[];
extern const char x1_ethNameDoppelwogelText[];
extern const char x1_ethNameProtoDoraText[];
extern const char x1_ethNameRianonSeText[];
extern const char x1_ethNameGigasText[];
extern const char x1_ethNameDragonText[];
extern const char x1_ethNameEinRugelText[];
extern const char x1_ethNameTiamatText[];
extern const char x1_ethNameGargoyleText[];
extern const char x1_ethNameStribogText[];
extern const char x1_ethNamePerunText[];
extern const char x1_ethNameSvarozicText[];
extern const char x1_ethNameBOSS008Text[];
extern const char x1_ethNameDroneGXText[];
extern const char x1_ethNameBOSS006Text[];
extern const char x1_ethNameDOMOCarrierText[];
extern const char x1_ethNameGolemText[];
extern const char x1_ethNameGremlinText[];
extern const char x1_ethNameMinotaurText[];
extern const char x1_ethNameCyclopsText[];
extern const char x1_ethNameMr300000PointsText[];
extern const char x1_ethNameMr100000PointsText[];
extern const char x1_ethNameMr10000PointsText[];
extern const char x1_ethNameMr1000PointsText[];
extern const char x1_ethNameMr100PointsText[];
extern const char x1_ethNameMONS035Text[];
extern const char x1_ethNameMONS034Text[];
extern const char x1_ethNameMONS033Text[];
extern const char x1_ethNameMONS032Text[];
extern const char x1_ethNameMONS031Text[];
extern const char x1_ethNameMONS030Text[];
extern const char x1_ethNameMONS029Text[];
extern const char x1_ethNameMONS028Text[];
extern const char x1_ethNameMONS027Text[];
extern const char x1_ethNameMONS026Text[];
extern const char x1_ethNameMONS025Text[];
extern const char x1_ethNameMONS024Text[];
extern const char x1_ethNameMONS023Text[];
extern const char x1_ethNameMONS022Text[];
extern const char x1_ethNameMONS021Text[];
extern const char x1_ethNameMONS020Text[];
extern const char x1_ethNameMONS019Text[];
extern const char x1_ethNameMONS018Text[];
extern const char x1_ethNameMONS017Text[];
extern const char x1_ethNameMONS016Text[];
extern const char x1_ethNameMONS015Text[];
extern const char x1_ethNameMONS014Text[];
extern const char x1_ethNameMONS013Text[];
extern const char x1_ethNameMONS012Text[];
extern const char x1_ethNameMONS011Text[];
extern const char x1_ethNameMONS010Text[];
extern const char x1_ethNameMONS009Text[];
extern const char x1_ethNameMONS008Text[];
extern const char x1_ethNameDOMOText[];
extern const char x1_ethNameAcePilotText[];
extern const char x1_ethNameUTICSoldierXText[];
extern const char x1_ethNameEinzatsText[];
extern const char x1_ethNameDirlewangerText[];
extern const char x1_ethNameUTICSoldierText[];
extern const char x1_ethNameXanthosisText[];
extern const char x1_ethNameIosysText[];
extern const char x1_ethNameAmbixText[];
extern const char x1_ethNameZolfoText[];
extern const char x1_ethNameMercurioText[];
extern const char x1_ethNameUTRE006Text[];
extern const char x1_ethNameAthra26SeriesText[];
extern const char x1_ethNameByproduct172Text[];
extern const char x1_ethNameByproduct145Text[];
extern const char x1_ethNameByproduct103Text[];
extern const char x1_ethNameUTRE001Text[];
extern const char x1_ethNameUTMA014Text[];
extern const char x1_ethNameDinGarethText[];
extern const char x1_ethNameSchutzText[];
extern const char x1_ethNameKubelText[];
extern const char x1_ethNameUTMA010Text[];
extern const char x1_ethNameGertzogUTText[];
extern const char x1_ethNameCaptoMortumText[];
extern const char x1_ethNameWorkDroidText[];
extern const char x1_ethNameGardisF10Text[];
extern const char x1_ethNameGardisM1Text[];
extern const char x1_ethNameShotCrabText[];
extern const char x1_ethNameCyberCrabText[];
extern const char x1_ethNameDOMOBText[];
extern const char x1_ethNameDOMOAText[];
extern const char x1_ethNameFedSoldierText[];
extern const char x1_ethNameDroneFText[];
extern const char x1_ethNameDroneMText[];
extern const char x1_ethNameDroneSPXText[];
extern const char x1_ethNameFERE003Text[];
extern const char x1_ethNameViveText[];
extern const char x1_ethNameCalxText[];
extern const char x1_ethNameFEMA006Text[];
extern const char x1_ethNameMeldGarethText[];
extern const char x1_ethNameFEMA004Text[];
extern const char x1_ethNameFEMA003Text[];
extern const char x1_ethNameGertzogFEText[];
extern const char x1_ethNameAttackDroneText[];
extern const char x1_ethNameOudogogueText[];
extern const char x1_ethNameDroneG3Text[];
extern const char x1_ethNameDroneG2Text[];
extern const char x1_ethNameDroneG1Text[];
extern const char x1_ethNameBaraqijalText[];
extern const char x1_ethNameArmarosText[];
extern const char x1_ethNameAzazelText[];
extern const char x1_ethNameDelphyneText[];
extern const char x1_ethNameBasiliskText[];
extern const char x1_ethNameBugbearText[];
extern const char x1_ethNameWyrmText[];
extern const char x1_ethNameUnicornText[];
extern const char x1_ethNameLizardmanText[];
extern const char x1_ethNameHydraText[];
extern const char x1_ethNameDemonText[];
extern const char x1_ethNameGelFishText[];
extern const char x1_ethNameCerberusText[];
extern const char x1_ethNameLarvaFaceText[];
extern const char x1_ethNameLarvaDollText[];
extern const char x1_ethNameFairyText[];
extern const char x1_ethNameTrollText[];
extern const char x1_ethNameOgreText[];
extern const char x1_ethNameKoboldText[];
extern const char x1_ethNameSkyFishText[];
extern const char x1_ethNameManticoreText[];
extern const char x1_ethNameGoblinText[];
extern const char x1_ethNameDebugsterText[];
extern const char x1_ethNameBunnieText[];
extern const char x1_ethNameAG06Text[];
extern const char x1_ethNameAG05Text[];
extern const char x1_ethNameAG04Text[];
extern const char x1_ethNameAG03Text[];
extern const char x1_ethNameAG02Text[];
extern const char x1_ethNameAG01Text[];
extern const char x1_ethNameVX06Text[];
extern const char x1_ethNameVX05Text[];
extern const char x1_ethNameVX04Text[];
extern const char x1_ethNameVX03Text[];
extern const char x1_ethNameVX02Text[];
extern const char x1_ethNameVX01Text[];
extern const char x1_ethNameMaryText[];
extern const char x1_ethNameVirgilText[];
extern const char x1_ethNameJrText[];
extern const char x1_ethNameMOMOText[];
extern const char x1_ethNameZiggurat8Text[];
extern const char x1_ethNameShionText[];
extern const char x1_ethNameKOSMOSText[];
extern const char x1_ethNameChaosText[];
extern const char x1_ethNameZiggyText[];
extern const char x1_ethNameAG05G06Text[];
extern const char x1_ethNameAG04G06Text[];
extern const char x1_ethNameAG04G05Text[];
extern const char x1_ethNameAG02G06Text[];
extern const char x1_ethNameAG02G05Text[];
extern const char x1_ethNameAG02G04Text[];
extern const char x1_ethNameAG02G03Text[];
extern const char x1_ethNameAGO2G02Text[];
extern const char x1_ethNameVX06G06Text[];
extern const char x1_ethNameVX06G05Text[];
extern const char x1_ethNameVX4000Text[];
extern const char x1_ethNameVX06G04Text[];
extern const char x1_ethNameVX02G06Text[];
extern const char x1_ethNameVX02G05Text[];
extern const char x1_ethNameVX02G04Text[];
extern const char x1_ethNameVX7000Text[];
extern const char x1_ethNameVX02G03Text[];
extern const char x1_ethNameVX01G06Text[];
extern const char x1_ethNameVX01G05Text[];
extern const char x1_ethNameVX01G04Text[];
extern const char x1_ethNameVX01G03Text[];
extern const char x1_ethNameVX01G02Text[];
extern const char x1_ethNameVX10000Text[];
extern const char x1_ethNameVX01G01Text[];
extern const char x1_ethNameAG05F06Text[];
extern const char x1_ethNameAG04F06Text[];
extern const char x1_ethNameAG04F05Text[];
extern const char x1_ethNameAG02F06Text[];
extern const char x1_ethNameAG02F05Text[];
extern const char x1_ethNameAG02F04Text[];
extern const char x1_ethNameAG02F03Text[];
extern const char x1_ethNameAG02F02Text[];
extern const char x1_ethNameVX06F06Text[];
extern const char x1_ethNameVX06F05Text[];
extern const char x1_ethNameVX06F04Text[];
extern const char x1_ethNameVX02F06Text[];
extern const char x1_ethNameVX02F05Text[];
extern const char x1_ethNameVX02F04Text[];
extern const char x1_ethNameVX02F03Text[];
extern const char x1_ethNameVX01F06Text[];
extern const char x1_ethNameVX01F05Text[];
extern const char x1_ethNameVX01F04Text[];
extern const char x1_ethNameVX01F03Text[];
extern const char x1_ethNameVX01F02Text[];
extern const char x1_ethNameVX01F01Text[];
extern const char x1_ethNameReverseText[];
extern const char x1_ethNameHPHalfText[];
extern const char x1_ethNameAPHalfText[];
extern const char x1_ethNameAttackDisabledText[];
extern const char x1_ethNamePoisonText[];
extern const char x1_ethNameDexterityDownText[];
extern const char x1_ethNameStopText[];
extern const char x1_ethNameSlowText[];
extern const char x1_ethNamePhysAtkDownText[];
extern const char x1_ethNameEvadeDownText[];
extern const char x1_ethNamePhysDefDownText[];
extern const char x1_ethNameEtherBombText[];
extern const char x1_ethNameCurseText[];
extern const char x1_ethNameEPOverconsumptionText[];
extern const char x1_ethNameEtherPoisonText[];
extern const char x1_ethNameConfusionText[];
extern const char x1_ethNameSleepText[];
extern const char x1_ethNameEtherAtkDownText[];
extern const char x1_ethNameLostText[];
extern const char x1_ethNameBlockBoostText[];
extern const char x1_ethNameAttackPoisonText[];
extern const char x1_ethNameFocusPhysAtkText[];
extern const char x1_ethNameSTLockText[];
extern const char x1_ethNameSpeed50Text[];
extern const char x1_ethNameSafetyText[];
extern const char x1_ethNameAutoReviveText[];
extern const char x1_ethNamePhysDefUpText[];
extern const char x1_ethNameAPMAXText[];
extern const char x1_ethNameEvadeUpText[];
extern const char x1_ethNameDexterityUpText[];
extern const char x1_ethNameSpeed25Text2[];
extern const char x1_ethNamePhysAtkUpText[];
extern const char x1_ethNameFocusPhysDefText[];
extern const char x1_ethNameFocusEtherAtkText[];
extern const char x1_ethNameFocusEtherDefText[];
extern const char x1_ethNameMOMOGuardText[];
extern const char x1_ethNameRecoveryX2Text[];
extern const char x1_ethNameChivalryText[];
extern const char x1_ethNameEPX2Text[];
extern const char x1_ethNameEngineStopText[];
extern const char x1_ethNamePowerLossText[];
extern const char x1_ethNameCRTCMarkText[];
extern const char x1_ethNameArmorFailureText[];
extern const char x1_ethNameWearText[];
extern const char x1_ethNameEtherCrashText[];
extern const char x1_ethNamePilotKOText[];
extern const char x1_ethNamePilotConfusionText[];
extern const char x1_ethNamePilotSleepText[];
extern const char x1_ethNameEtherShieldText[];

static const char *aa1[13];
static const char *aa2[3];
static const char *ab[4];
static const char *ba[14];
static const char *bb[12];
static const char *ma[11];
static const char *mb[8];

extern int x1_MenuScenarioNoGet(void);
const char x1_ethNameDataEthnameGetErrText[] = "** dataEthnameGet: err %d\n";

static EthName ethNameTbl[79] = {
    {x1_ethNameMedicaText, {x1_ethNameOneEnemyAllyHPRecoveryLowText, x1_ethNameMText}},
    {x1_ethNameAnalyzeText, {x1_ethNameOneEnemyAnalyzeItemsAndHPText, x1_ethNameAText}},
    {x1_ethNameGoodbyeText, {x1_ethNameAllyEscapeFromBattleText, x1_ethNameGText}},
    {x1_ethNameMedicaAllText, {x1_ethNameAllAlliesHPRecoveryMidText, x1_ethNameMText}},
    {x1_ethNameRefreshText, {x1_ethNameOneAllyClearAllStatusChangesText, x1_ethNameRText}},
    {x1_ethNameBoost1Text, {x1_ethNameOneAllyIncreaseBoostBy1Text, x1_ethNameBText}},
    {x1_ethNameJammingText, {x1_ethNameOneEnemyDexterityDownForMText, x1_ethNameJText}},
    {x1_ethNameMedicaRestText, {x1_ethNameOneEnemyAllyHPRecoveryMaxText, x1_ethNameMText}},
    {x1_ethNameRevertText, {x1_ethNameOneAllyReviveHPRecoveryMidText, x1_ethNameRText}},
    {x1_ethNameSafetyLevelText, {x1_ethName1xPerAllySurviveWith1Text, x1_ethNameSText}},
    {x1_ethNameQuickText, {x1_ethNameOneAllyIncreaseSpeed25Format, x1_ethNameQText}},
    {x1_ethNameQueenSKissText, {x1_ethNameOneEnemyOccasionallyInstantKOStealText, x1_ethNameQText}},
    {x1_ethNameSeraphimBirdText, {x1_ethNameAllEnemiesBeam1xPerBattleText2, x1_ethNameSText}},
    {x1_ethNameThroniBladeText, {x1_ethNameAllEnemiesSlash1xPerBattleText2, x1_ethNameTText}},
    {x1_ethNameDominionTankText, {x1_ethNameAllEnemiesHit1xPerBattleText, x1_ethNameDText}},
    {x1_ethNameErdeKaiserText, {x1_ethNameAllEnemiesSlash1xPerBattleText, x1_ethNameEText}},
    {x1_ethNameModeA7Text, {x1_ethNameSelfFocusPhysAtkText, x1_ethNameMText}},
    {x1_ethNameDownDexText, {x1_ethNameOneEnemyDexterityDownForBText, x1_ethNameDText}},
    {x1_ethNameDownForceText, {x1_ethNameOneEnemyPhysAtkDownForText, x1_ethNameDText}},
    {x1_ethNameDownEtherText, {x1_ethNameOneEnemyEtherDownForBText, x1_ethNameDText}},
    {x1_ethNameGateText, {x1_ethNameOneEnemyOccasionallyInstantKOHPText, x1_ethNameGText}},
    {x1_ethNameEtherLimitText, {x1_ethNameSelfEtherAtkDamageAndCostText, x1_ethNameEText}},
    {x1_ethNameSatelliteText, {x1_ethNameAllEnemiesBeam1xPerBattleText, x1_ethNameSText}},
    {x1_ethNameDexEtherRaText, {x1_ethNameAllEnemiesIceIceEtherAtkText, x1_ethNameDText}},
    {x1_ethNameDexEtherFaText, {x1_ethNameAllEnemiesFireFireEtherAtkText, x1_ethNameDText}},
    {x1_ethNameDexEtherLeText, {x1_ethNameAllEnemiesLightningLightningEtherAtkText, x1_ethNameDText}},
    {x1_ethNameProtectiveWearText, {x1_ethNameOneEnemyAllyEtherEffectDownFormat, x1_ethNamePText}},
    {x1_ethNameHealingDewText, {x1_ethNameAllAlliesHPRecoveryLowText, x1_ethNameHText}},
    {x1_ethNameIceWingsText, {x1_ethNameOneEnemyIceIceEtherAtkText, x1_ethNameIText}},
    {x1_ethNamePurifyingStormText, {x1_ethNameAllAlliesClearAllStatusChangesText, x1_ethNamePText}},
    {x1_ethNameFlameWingsText, {x1_ethNameOneEnemyFireFireEtherAtkText, x1_ethNameFText}},
    {x1_ethNameLightningWingsText, {x1_ethNameOneEnemyLightningLightningEtherAtkText, x1_ethNameLText}},
    {x1_ethNameBestAllyText, {x1_ethNameAllAllies1xPerBattleReviveText, x1_ethNameBText}},
    {x1_ethNameSupremeJudgmentText, {x1_ethNameOneEnemyHPRecoveryDown1Text, x1_ethNameSText}},
    {x1_ethNameCataclysmText, {x1_ethNameAllEnemiesResetAttackWaitTimeText, x1_ethNameCText}},
    {x1_ethNameLightWingsText, {x1_ethNameAllEnemiesAttackClearAllStText, x1_ethNameLText}},
    {x1_ethNameLifeShotText, {x1_ethNameOneEnemyAllyHPRecoveryMidText, x1_ethNameLText}},
    {x1_ethNameMiracleStarText, {x1_ethNameOneEnemyNonElementalEtherAtkText, x1_ethNameMText}},
    {x1_ethNameSheepBeamText, {x1_ethNameOneEnemyPutMEnemyPilotsText, x1_ethNameSText}},
    {x1_ethNamePrayerText, {x1_ethNameSelfAHeavenlyGiftText, x1_ethNamePText}},
    {x1_ethNameRefineText, {x1_ethNameOneAllyReviveHPRecoveryLowText, x1_ethNameRText}},
    {x1_ethNameJunkBeamText, {x1_ethNameOneEnemyReduceMEnemyActionFormat, x1_ethNameJText}},
    {x1_ethNameStarWindText, {x1_ethNameSelf1xPerBattleUseStarText, x1_ethNameSText}},
    {x1_ethNameStarVeilText, {x1_ethNameAllAlliesOnlyDuringStarWindFormat, x1_ethNameSText}},
    {x1_ethNameStarActionText, {x1_ethNameOneAlly1xPerStarWindText, x1_ethNameSText}},
    {x1_ethNameStarlightText, {x1_ethNameSelf1xPerBattleUseStarlightText, x1_ethNameSText}},
    {x1_ethNameStarBellText, {x1_ethNameOneEnemyOnlyDuringStarlightNonText, x1_ethNameSText}},
    {x1_ethNameStarBunnieText, {x1_ethNameAllEnemies1xPerStarlightNonText, x1_ethNameSText}},
    {x1_ethNamePsychoArmText, {x1_ethNameSelfIncreasePhysAtkText, x1_ethNamePText}},
    {x1_ethNameEtherFlareText, {x1_ethNameOneEnemyAllyIncreaseEtherEffectFormat, x1_ethNameEText}},
    {x1_ethNameDandyismText, {x1_ethNameSelf1xOnlyReviveWhenFemaleText, x1_ethNameDText}},
    {x1_ethNamePsychoPocketText, {x1_ethNameOneEnemyStealItemsText, x1_ethNamePText}},
    {x1_ethNameChainText, {x1_ethNameOneEnemyEvadeDownForBText, x1_ethNameCText}},
    {x1_ethNameMistyText, {x1_ethNameOneEnemyDisableBGEnemiesText, x1_ethNameMText}},
    {x1_ethNameCoinLockText, {x1_ethNameOneAllyBlockStatChangesSupportText, x1_ethNameCText}},
    {x1_ethNameSpeedMachineText, {x1_ethNameOneAllyIncreaseSpeed25Format, x1_ethNameSText}},
    {x1_ethNameMagnumJoeText, {x1_ethNameOneEnemy1xPerBattleSummonText, x1_ethNameMText}},
    {x1_ethNameBusterJoeText, {x1_ethNameAllEnemies1xPerBattleSummonText, x1_ethNameBText}},
    {x1_ethNameReserveText, {x1_ethNameReserveText, x1_ethNameRText}},
    {x1_ethNameReserveText, {x1_ethNameReserveText, x1_ethNameRText}},
    {x1_ethNameReserveText, {x1_ethNameReserveText, x1_ethNameRText}},
    {x1_ethNameReserveText, {x1_ethNameReserveText, x1_ethNameRText}},
    {x1_ethNameReserveText, {x1_ethNameReserveText, x1_ethNameRText}},
    {x1_ethNameReserveText, {x1_ethNameReserveText, x1_ethNameRText}},
    {x1_ethNameReserveText, {x1_ethNameReserveText, x1_ethNameRText}},
    {x1_ethNameReserveText, {x1_ethNameReserveText, x1_ethNameRText}},
    {x1_ethNameReserveText, {x1_ethNameReserveText, x1_ethNameRText}},
    {x1_ethNameReserveText, {x1_ethNameReserveText, x1_ethNameRText}},
    {x1_ethNameReserveText, {x1_ethNameReserveText, x1_ethNameRText}},
    {x1_ethNameReserveText, {x1_ethNameReserveText, x1_ethNameRText}},
    {x1_ethNameReserveText, {x1_ethNameReserveText, x1_ethNameRText}},
    {x1_ethNameMyGuardText, {x1_ethNameSelfFocusPhysDefText, x1_ethNameMText}},
    {x1_ethNameBodyguardText, {x1_ethNameSelfIncreaseStrDefWhenMOMOText, x1_ethNameBText}},
    {x1_ethNameRechargeText, {x1_ethNameSelfHPRecoveryMidText, x1_ethNameRText}},
    {x1_ethNameEtherShiftAText, {x1_ethNameSelfFocusEtherDefText, x1_ethNameEText}},
    {x1_ethNameEtherShiftBText, {x1_ethNameSelfFocusEtherAtkText, x1_ethNameEText}},
    {x1_ethNameChargeXText, {x1_ethNameSelf1xOnlyHPEPRecoveryText, x1_ethNameCText}},
    {x1_ethNameRedMarkText, {x1_ethNameOneEnemy1xOnly80RiticalText, x1_ethNameRText}},
    {x1_ethNameSpeedBoostText, {x1_ethNameSelfIncreaseSpeed50Format, x1_ethNameBText}}};

static EthName itmNameTbl[72] = {{x1_ethNameMedKitText, {x1_ethNameOneEnemyAllyWPressAtText4, x1_ethNameMText}},
                                 {x1_ethNameMedKitSText, {x1_ethNameOneEnemyAllyWPressAtText3, x1_ethNameMText}},
                                 {x1_ethNameMedKitDXText, {x1_ethNameOneEnemyAllyWPressAtText2, x1_ethNameMText}},
                                 {x1_ethNameMedKitMAXText, {x1_ethNameOneEnemyAllyWPressAtText, x1_ethNameMText}},
                                 {x1_ethNameEtherPackText, {x1_ethNameOneAllyWPressAtAP6Text11, x1_ethNameEText}},
                                 {x1_ethNameEtherPackSText, {x1_ethNameOneAllyWPressAtAP6Text10, x1_ethNameEText}},
                                 {x1_ethNameEtherPackDXText, {x1_ethNameOneAllyWPressAtAP6Text9, x1_ethNameEText}},
                                 {x1_ethNameEtherPackMAXText, {x1_ethNameOneAllyWPressAtAP6Text8, x1_ethNameEText}},
                                 {x1_ethNameRejuvenatorText, {x1_ethNameOneAllyWPressAtAP6Text7, x1_ethNameRText}},
                                 {x1_ethNameReviveText, {x1_ethNameOneAllyWPressAtAP6Text6, x1_ethNameRText}},
                                 {x1_ethNameReviveDXText, {x1_ethNameOneAllyWPressAtAP6Text5, x1_ethNameRText}},
                                 {x1_ethNameCureAllText, {x1_ethNameOneAllyWPressAtAP6Text4, x1_ethNameCText}},
                                 {x1_ethNameAntidoteText, {x1_ethNameOneAllyWPressAtAP6Text3, x1_ethNameAText}},
                                 {x1_ethNameNeuroStimText, {x1_ethNameOneAllyWPressAtAP6Text2, x1_ethNameNText}},
                                 {x1_ethNameBoosterPackText, {x1_ethNameOneAllyBoost1Text, x1_ethNameBText}},
                                 {x1_ethNameEscapePackText, {x1_ethNameOneAllyEscapeFromBattleText, x1_ethNameEText}},
                                 {x1_ethNameStimText, {x1_ethNameOneAllyWPressAtAP6Format4, x1_ethNameSText}},
                                 {x1_ethNameStimDXText, {x1_ethNameOneAllyWPressAtAP6Format3, x1_ethNameSText}},
                                 {x1_ethNameHemlockText, {x1_ethNameOneAllyHP1Text, x1_ethNameHText}},
                                 {x1_ethNameSpeedStimText, {x1_ethNameOneAllyWPressAtAP6Format2, x1_ethNameSText}},
                                 {x1_ethNameSpeedStimSXText, {x1_ethNameOneAllyIncreasesSpeed50Format, x1_ethNameSText}},
                                 {x1_ethNameDefenseShieldText, {x1_ethNameOneAllyWPressAtAP6Text, x1_ethNameDText}},
                                 {x1_ethNameSpeedStimDXText, {x1_ethNameOneAllyWPressAtAP6Format, x1_ethNameSText}},
                                 {x1_ethNameVeilText, {x1_ethNameOneEnemyAllyWPressAtFormat, x1_ethNameVText}},
                                 {x1_ethNameAntiVeilText, {x1_ethNameOneEnemyAllyWPressAtFormat, x1_ethNameAText}},
                                 {x1_ethNameReserveText, {x1_ethNameReserveText, x1_ethNameRText}},
                                 {x1_ethNameReserveText, {x1_ethNameReserveText, x1_ethNameRText}},
                                 {x1_ethNameReserveText, {x1_ethNameReserveText, x1_ethNameRText}},
                                 {x1_ethNameReserveText, {x1_ethNameReserveText, x1_ethNameRText}},
                                 {x1_ethNameReserveText, {x1_ethNameReserveText, x1_ethNameRText}},
                                 {x1_ethNameReserveText, {x1_ethNameReserveText, x1_ethNameRText}},
                                 {x1_ethNameReserveText, {x1_ethNameReserveText, x1_ethNameRText}},
                                 {x1_ethNameReserveText, {x1_ethNameReserveText, x1_ethNameRText}},
                                 {x1_ethNameReserveText, {x1_ethNameReserveText, x1_ethNameRText}},
                                 {x1_ethNameReserveText, {x1_ethNameReserveText, x1_ethNameRText}},
                                 {x1_ethNameBioSphereText, {x1_ethNameAllAlliesSavePointsOnlyHPText, x1_ethNameBText}},
                                 {x1_ethNameFrameRepairAText, {x1_ethNameAGWSFHPRecoveryText2, x1_ethNameFText}},
                                 {x1_ethNameFrameRepairZText, {x1_ethNameAGWSFHPRecoveryText, x1_ethNameFText}},
                                 {x1_ethNameScrapIronText, {x1_ethNameBarterItemText, x1_ethNameSText}},
                                 {x1_ethNameJunkedCircuitAText, {x1_ethNameBarterItemText, x1_ethNameJText}},
                                 {x1_ethNameSkillUpgradeText, {x1_ethNameOneAllySkillLevel1Text, x1_ethNameSText}},
                                 {x1_ethNameTechUpgradeAText, {x1_ethNameOneAllyTPts10Text, x1_ethNameTText}},
                                 {x1_ethNameTechUpgradeSText, {x1_ethNameOneAllyTPts50Text, x1_ethNameTText}},
                                 {x1_ethNameTechUpgradeZText, {x1_ethNameOneAllyTPts100Text, x1_ethNameTText}},
                                 {x1_ethNameEtherUpgradeAText, {x1_ethNameOneAllyEPts10Text, x1_ethNameEText}},
                                 {x1_ethNameEtherUpgradeSText, {x1_ethNameOneAllyEPts50Text, x1_ethNameEText}},
                                 {x1_ethNameEtherUpgradeZText, {x1_ethNameOneAllyEPts100Text, x1_ethNameEText}},
                                 {x1_ethNameSkillUpgradeAText, {x1_ethNameOneAllySPts10Text, x1_ethNameSText}},
                                 {x1_ethNameSkillUpgradeSText, {x1_ethNameOneAllySPts50Text, x1_ethNameSText}},
                                 {x1_ethNameSkillUpgradeZText, {x1_ethNameOneAllySPts100Text, x1_ethNameSText}},
                                 {x1_ethNameReserveText, {x1_ethNameReserveText, x1_ethNameRText}},
                                 {x1_ethNameUnicornHornText, {x1_ethNameBarterItemText, x1_ethNameUText}},
                                 {x1_ethNameKoboldBladeText, {x1_ethNameBarterItemText, x1_ethNameKText}},
                                 {x1_ethNamePreciousStoneText, {x1_ethNameBarterItemText, x1_ethNamePText}},
                                 {x1_ethNameJunkedCircuitBText, {x1_ethNameBarterItemText, x1_ethNameJText}},
                                 {x1_ethNameReserveText, {x1_ethNameReserveText, x1_ethNameRText}},
                                 {x1_ethNameGarnetText, {x1_ethNameBarterItemText, x1_ethNameGText}},
                                 {x1_ethNameSapphireText, {x1_ethNameBarterItemText, x1_ethNameSText}},
                                 {x1_ethNameRubyText, {x1_ethNameBarterItemText, x1_ethNameRText}},
                                 {x1_ethNameEmeraldText, {x1_ethNameBarterItemText, x1_ethNameEText}},
                                 {x1_ethNameDiamondText, {x1_ethNameBarterItemText, x1_ethNameDText}},
                                 {x1_ethNameReserveText, {x1_ethNameReserveText, x1_ethNameRText}},
                                 {x1_ethNameReserveText, {x1_ethNameReserveText, x1_ethNameRText}},
                                 {x1_ethNameReserveText, {x1_ethNameReserveText, x1_ethNameRText}},
                                 {x1_ethNameReserveText, {x1_ethNameReserveText, x1_ethNameRText}},
                                 {x1_ethNameReserveText, {x1_ethNameReserveText, x1_ethNameRText}},
                                 {x1_ethNameReserveText, {x1_ethNameReserveText, x1_ethNameRText}},
                                 {x1_ethNameReserveText, {x1_ethNameReserveText, x1_ethNameRText}},
                                 {x1_ethNameReserveText, {x1_ethNameReserveText, x1_ethNameRText}},
                                 {x1_ethNameReserveText, {x1_ethNameReserveText, x1_ethNameRText}},
                                 {x1_ethNameReserveText, {x1_ethNameReserveText, x1_ethNameRText}},
                                 {x1_ethNameReserveText, {x1_ethNameReserveText, x1_ethNameRText}}};

static EthName sklNameTbl[67] = {
    {x1_ethNameCRTCGuardText, {x1_ethNamePreventsCriticalHitText, x1_ethNameCText}},
    {x1_ethNameAPoisonGuardText, {x1_ethNamePreventsAttackPoisonText, x1_ethNameAText}},
    {x1_ethNameReserveText, {x1_ethNameReserveText, x1_ethNameRText}},
    {x1_ethNameBindGuardText, {x1_ethNamePreventsBindText, x1_ethNameBText}},
    {x1_ethNameEPDoubleGuardText, {x1_ethNamePreventsEPOverconsumptionText, x1_ethNameEText}},
    {x1_ethNameDEXGuardText, {x1_ethNamePreventsDexterityDownText, x1_ethNameDText}},
    {x1_ethNameEVAGuardText, {x1_ethNamePreventsEvadeDownText, x1_ethNameEText}},
    {x1_ethNamePATKGuardText, {x1_ethNamePreventsPhysAtkDownText, x1_ethNamePText}},
    {x1_ethNamePDEFGuardText, {x1_ethNamePreventsPhysDefDownText, x1_ethNamePText}},
    {x1_ethNameSleepGuardText, {x1_ethNamePreventsSleepText, x1_ethNameSText}},
    {x1_ethNameLostGuardText, {x1_ethNamePreventsLostText, x1_ethNameLText}},
    {x1_ethNameEATKGuardText, {x1_ethNamePreventsEtherAtkDownText, x1_ethNameEText}},
    {x1_ethNameAPGuardText, {x1_ethNamePreventsAPHalfText, x1_ethNameAText}},
    {x1_ethNameSlowGuardText, {x1_ethNamePreventsSlowText, x1_ethNameSText}},
    {x1_ethNamePoisonGuardText, {x1_ethNamePreventsPoisonText, x1_ethNamePText}},
    {x1_ethNameKOGuardText, {x1_ethNamePreventsInstantKOText, x1_ethNameKText}},
    {x1_ethNameSpecialGuardText, {x1_ethNamePreventsAttackDisableText, x1_ethNameSText}},
    {x1_ethNameAllGuardText, {x1_ethNamePreventsAllStatusAbnormalitiesSupportEffectsText, x1_ethNameAText}},
    {x1_ethNameEPGuardText, {x1_ethNamePreventsEPDamageText, x1_ethNameEText}},
    {x1_ethNameSpeed25Text, {x1_ethNameIncreasesSpeed252xEffectWhenFormat, x1_ethNameSText}},
    {x1_ethNameEPHalfText, {x1_ethNameEPConsumption12Text, x1_ethNameEText}},
    {x1_ethNameSTDoubleText, {x1_ethNameStatusEffectTimeX2Text, x1_ethNameSText}},
    {x1_ethNameRecoveryDoubleText, {x1_ethNameRecoveryAmountX2Text, x1_ethNameRText}},
    {x1_ethNameEtherPowerDText, {x1_ethNameVeilSupportEffectText, x1_ethNameEText}},
    {x1_ethNameEtherPowerUText, {x1_ethNameAntiVeilSupportEffectText, x1_ethNameEText}},
    {x1_ethNamePATK2Text, {x1_ethNamePhysAtk22xEffectWhenText, x1_ethNamePText}},
    {x1_ethNamePDEF2Text, {x1_ethNamePhysDef22xEffectWhenText, x1_ethNamePText}},
    {x1_ethNameDEX2Text, {x1_ethNameDexterity22xEffectWhenCombinedText, x1_ethNameDText}},
    {x1_ethNameEVA2Text, {x1_ethNameEvade22xEffectWhenCombinedText, x1_ethNameEText}},
    {x1_ethNameEATK2Text, {x1_ethNameEtherAtk22xEffectWhenText, x1_ethNameEText}},
    {x1_ethNameEDEF2Text, {x1_ethNameEtherDef22xEffectWhenText, x1_ethNameEText}},
    {x1_ethNameAGL1Text, {x1_ethNameAgility12xEffectWhenCombinedText, x1_ethNameAText}},
    {x1_ethNameCRTC5Text, {x1_ethNameIncreasesCriticalHitRate52xFormat, x1_ethNameCText}},
    {x1_ethNameCounter10Text, {x1_ethNameIncreasesCounterRate102xEffectFormat, x1_ethNameCText}},
    {x1_ethNameDamage10Text, {x1_ethNameReducesDamage102xEffectWhenFormat, x1_ethNameDText}},
    {x1_ethNameHPMAX15Text, {x1_ethNameIncreasesMaxHP152xEffectFormat, x1_ethNameHText}},
    {x1_ethNameEPMAX15Text, {x1_ethNameIncreasesMaxEP152xEffectFormat, x1_ethNameEText}},
    {x1_ethNameRare10Text, {x1_ethNameIncreasesRareItemAcquisitionRate10Format, x1_ethNameRText}},
    {x1_ethNameRare30Text, {x1_ethNameIncreasesRareItemAcquisitionRate30Format, x1_ethNameRText}},
    {x1_ethNameAP1Text, {x1_ethNameEachTurnAP1CharacterOnlyText, x1_ethNameAText}},
    {x1_ethNameDamageUDText, {x1_ethNameFluctuatingDamageDependingOnHPText, x1_ethNameDText}},
    {x1_ethNameWSpecialText, {x1_ethName2xTechAttackPossibleText, x1_ethNameWText}},
    {x1_ethNameTechAttackAEText, {x1_ethNameHISlotTechAttackEP0Text, x1_ethNameTText}},
    {x1_ethNameTechAttackACText, {x1_ethNameHISlotTechAttackIncreasesInText, x1_ethNameTText}},
    {x1_ethNameExperienceP25Text, {x1_ethNameIncreasesExperiencePoints252xEffectFormat, x1_ethNameEText}},
    {x1_ethNameTechP25Text, {x1_ethNameIncreasesTPtsEarned252xFormat, x1_ethNameTText}},
    {x1_ethNameEtherP25Text, {x1_ethNameIncreasesEPtsEarned252xFormat, x1_ethNameEText}},
    {x1_ethNameSkillP25Text, {x1_ethNameIncreaseSPtsEarned252xFormat, x1_ethNameSText}},
    {x1_ethNameHPStrongText, {x1_ethNameStrIncreasesAsHPDecreasesText, x1_ethNameHText}},
    {x1_ethNameBattleBC1Text, {x1_ethNameBoost1AtStartOfBattleText, x1_ethNameBText}},
    {x1_ethNameFire20Text, {x1_ethNameReducesFTypeDamage202xFormat, x1_ethNameFText}},
    {x1_ethNameLightning20Text, {x1_ethNameReducesLTypeDamage202xFormat, x1_ethNameLText}},
    {x1_ethNameIce20Text, {x1_ethNameReducesITypeDamage202xFormat, x1_ethNameIText}},
    {x1_ethNameBeam20Text, {x1_ethNameReducesBTypeDamage202xFormat, x1_ethNameBText}},
    {x1_ethNameSword20Text, {x1_ethNameReducesSlshPrceTypeDamage20Format, x1_ethNameSText}},
    {x1_ethNameReserveText, {x1_ethNameReserveText, x1_ethNameRText}},
    {x1_ethNamePDEF4Text, {x1_ethNamePhysDef42xEffectWhenText, x1_ethNamePText}},
    {x1_ethNameReserveText, {x1_ethNameReserveText, x1_ethNameRText}},
    {x1_ethNameReserveText, {x1_ethNameReserveText, x1_ethNameRText}},
    {x1_ethNameReserveText, {x1_ethNameReserveText, x1_ethNameRText}},
    {x1_ethNameEDEF4Text, {x1_ethNameEtherDef42xEffectWhenText, x1_ethNameEText}},
    {x1_ethNameLonelyPDUPText, {x1_ethNameIncreasesPhysDefAsAlliesAreText, x1_ethNameLText}},
    {x1_ethNameLonelyEDUPText, {x1_ethNameIncreasesEtherDefAsAlliesAreText, x1_ethNameLText}},
    {x1_ethNameCBOnText, {x1_ethNameAutoBoostWhenAttackedCounter10Text, x1_ethNameCText}},
    {x1_ethNameSearchEyesText, {x1_ethNameDisplaysEnemyHPInformationText, x1_ethNameSText}},
    {x1_ethNameConfusionGuardText, {x1_ethNamePreventsConfusionText, x1_ethNameCText}},
    {x1_ethNameStopGuardText, {x1_ethNamePreventsStopText, x1_ethNameSText}}};

static EthName accNameTbl[180] = {
    {x1_ethNameUniformText, {x1_ethNameUniformForFemaleVectorEmployeesPhysText, x1_ethNameUText}},
    {x1_ethNameMetalWearText, {x1_ethNameClothingWovenWithSpecialAlloyThreadsText, x1_ethNameMText}},
    {x1_ethNameFiberSuitText, {x1_ethNameClothingWovenOutOfHighStrengthText, x1_ethNameFText}},
    {x1_ethNameStylishArmorText, {x1_ethNameReinforcedClothingThatAutoAdjustsToText, x1_ethNameSText}},
    {x1_ethNameBattleGearText, {x1_ethNameReinforcedClothingMadeForBattlesInText, x1_ethNameBText}},
    {x1_ethNameNeoArmorText2, {x1_ethNameHasPDEF4SkillPhysDefText, x1_ethNameNText}},
    {x1_ethNameNeoArmorText, {x1_ethNameHasEDEF4SkillPhysDefText, x1_ethNameNText}},
    {x1_ethNameRubySuitText, {x1_ethNameReinforcedClothingThatGeneratesADefensiveText, x1_ethNameRText}},
    {x1_ethNameTechtronClothesText, {x1_ethNameTheLatestTopOfTheLineText, x1_ethNameTText}},
    {x1_ethNameDUnitV1Text, {x1_ethNameKOSMOSArmorUnitPhysDefText6, x1_ethNameDText}},
    {x1_ethNameDUnitV2Text, {x1_ethNameKOSMOSArmorUnitPhysDefText5, x1_ethNameDText}},
    {x1_ethNameDUnitV3Text, {x1_ethNameKOSMOSArmorUnitPhysDefText4, x1_ethNameDText}},
    {x1_ethNameDUnitV4Text, {x1_ethNameKOSMOSArmorUnitPhysDefText3, x1_ethNameDText}},
    {x1_ethNameDUnitV5Text, {x1_ethNameKOSMOSArmorUnitPhysDefText2, x1_ethNameDText}},
    {x1_ethNameDUnitV6Text, {x1_ethNameKOSMOSArmorUnitPhysDefText, x1_ethNameDText}},
    {x1_ethNameRegularClothingReserveText, {x1_ethNameJpText, x1_ethNameRText}},
    {x1_ethNameSurvivalWearText, {x1_ethNameClothingMadeForAdventureEnthusiastsPhysText, x1_ethNameSText}},
    {x1_ethNameRegularClothingReserveText, {x1_ethNameJpText, x1_ethNameRText}},
    {x1_ethNameRegularClothingReserveText, {x1_ethNameJpText, x1_ethNameRText}},
    {x1_ethNameVOLG10Text, {x1_ethNameCyborgArmorUnitPhysDef3Text, x1_ethNameVText}},
    {x1_ethNameVOLG20Text, {x1_ethNameCyborgArmorUnitPhysDef16Text, x1_ethNameVText}},
    {x1_ethNameVOLG30Text, {x1_ethNameCyborgArmorUnitPhysDef28Text, x1_ethNameVText}},
    {x1_ethNameVOLG40Text, {x1_ethNameCyborgArmorUnitPhysDef36Text, x1_ethNameVText}},
    {x1_ethNameVOLG50Text, {x1_ethNameCyborgArmorUnitPhysDef44Text, x1_ethNameVText}},
    {x1_ethNameRegularClothingReserveText, {x1_ethNameJpText, x1_ethNameRText}},
    {x1_ethNameRegularClothingReserveText, {x1_ethNameJpText, x1_ethNameRText}},
    {x1_ethNameRegularClothingReserveText, {x1_ethNameJpText, x1_ethNameRText}},
    {x1_ethNameRegularClothingReserveText, {x1_ethNameJpText, x1_ethNameRText}},
    {x1_ethNameRegularClothingReserveText, {x1_ethNameJpText, x1_ethNameRText}},
    {x1_ethNameRegularClothingReserveText, {x1_ethNameJpText, x1_ethNameRText}},
    {x1_ethNameRegularClothingReserveText, {x1_ethNameJpText, x1_ethNameRText}},
    {x1_ethNameShieldArmorText, {x1_ethNamePreventsAllStatusEffectsAbnormalitiesPhysText, x1_ethNameSText}},
    {x1_ethNameCraftApronText, {x1_ethNameIncreasesSPtsEarned25PhysFormat, x1_ethNameCText}},
    {x1_ethNameCoatFireText, {x1_ethNameReducesFTypeDamage20PhysFormat, x1_ethNameCText}},
    {x1_ethNameCoatLightningText, {x1_ethNameReducesLTypeDamage20PhysFormat, x1_ethNameCText}},
    {x1_ethNameCoatIceText, {x1_ethNameReducesITypeDamage20PhysFormat, x1_ethNameCText}},
    {x1_ethNameCoatBeamText, {x1_ethNameReducesBTypeDamage20PhysFormat, x1_ethNameCText}},
    {x1_ethNameCoatSwordText, {x1_ethNameReducesSlshPrceTypeDamage20Format2, x1_ethNameCText}},
    {x1_ethNameSoulText, {x1_ethNameIncreasesPhysDefAsAlliesAreText2, x1_ethNameSText}},
    {x1_ethNameSpiritText, {x1_ethNameIncreasesEtherDefAsAlliesAreText2, x1_ethNameSText}},
    {x1_ethNameSpecialClothingReserveText, {x1_ethNameJpText, x1_ethNameSText}},
    {x1_ethNameSpecialClothingReserveText, {x1_ethNameJpText, x1_ethNameSText}},
    {x1_ethNameSpecialClothingReserveText, {x1_ethNameJpText, x1_ethNameSText}},
    {x1_ethNameSpecialClothingReserveText, {x1_ethNameJpText, x1_ethNameSText}},
    {x1_ethNameSwimsuitText, {x1_ethNameIncreasesTPtsEarned25PhysFormat, x1_ethNameSText}},
    {x1_ethNameMetalHelmetText, {x1_ethNameMatchesMetalWearOutfitPhysDefText, x1_ethNameMText}},
    {x1_ethNameCowboyHatText, {x1_ethNameMatchesSurvivalWearOutfitPhysDefText, x1_ethNameCText}},
    {x1_ethNameSpaceHelmetText, {x1_ethNameSpaceUseHelmetPhysDef4Text, x1_ethNameSText}},
    {x1_ethNameReserveText, {x1_ethNameReserveText, x1_ethNameRText}},
    {x1_ethNameReserveText, {x1_ethNameReserveText, x1_ethNameRText}},
    {x1_ethNameRubyHelmetText, {x1_ethNameMatchesRubySuitOutfitPhysDefText, x1_ethNameRText}},
    {x1_ethNameTechtronHelmetText, {x1_ethNameMatchesTechtronClothesOutfitPhysDefText, x1_ethNameTText}},
    {x1_ethNameHatReserveText, {x1_ethNameJpText, x1_ethNameHText}},
    {x1_ethNameHatReserveText, {x1_ethNameJpText, x1_ethNameHText}},
    {x1_ethNameHatReserveText, {x1_ethNameJpText, x1_ethNameHText}},
    {x1_ethNameNightwalkerText, {x1_ethNamePreventsSleepPhysDef4Text, x1_ethNameNText}},
    {x1_ethNameMagicalHatText, {x1_ethNamePreventsLostPhysDef4Text, x1_ethNameMText}},
    {x1_ethNameReserveText, {x1_ethNameReserveText, x1_ethNameRText}},
    {x1_ethNameStarHatText, {x1_ethNameIncreasesEPtsEarned25PhysFormat, x1_ethNameSText}},
    {x1_ethNameHatReserveText, {x1_ethNameJpText, x1_ethNameHText}},
    {x1_ethNameHatReserveText, {x1_ethNameJpText, x1_ethNameHText}},
    {x1_ethNameHatReserveText, {x1_ethNameJpText, x1_ethNameHText}},
    {x1_ethNameHatReserveText, {x1_ethNameJpText, x1_ethNameHText}},
    {x1_ethNameHatReserveText, {x1_ethNameJpText, x1_ethNameHText}},
    {x1_ethNameProtectorText, {x1_ethNameAuxiliaryArmorForArmsPhysDefText, x1_ethNamePText}},
    {x1_ethNameReserveText, {x1_ethNameReserveText, x1_ethNameRText}},
    {x1_ethNameReserveText, {x1_ethNameReserveText, x1_ethNameRText}},
    {x1_ethNameReserveText, {x1_ethNameReserveText, x1_ethNameRText}},
    {x1_ethNameTraumaPlateText, {x1_ethNamePreventsCriticalHitsText, x1_ethNameTText}},
    {x1_ethNameVenomBlockText, {x1_ethNamePreventsAttackPoisonText, x1_ethNameVText}},
    {x1_ethNameReserveText, {x1_ethNameReserveText, x1_ethNameRText}},
    {x1_ethNameWoodenIdolText, {x1_ethNamePreventsCurseText, x1_ethNameWText}},
    {x1_ethNameRuneCrystalText, {x1_ethNamePreventsEPOverconsumptionText2, x1_ethNameRText}},
    {x1_ethNameSniperGogglesText, {x1_ethNamePreventsDexterityDownText2, x1_ethNameSText}},
    {x1_ethNameHyperShoesText, {x1_ethNamePreventsEvadeDownText2, x1_ethNameHText}},
    {x1_ethNamePowerBraceText, {x1_ethNamePreventsPhysAtkDownText2, x1_ethNamePText}},
    {x1_ethNameGuardPendantText, {x1_ethNamePreventsPhysDefDownText2, x1_ethNameGText}},
    {x1_ethNameSpiritPendantText, {x1_ethNamePreventsEtherAtkDownText2, x1_ethNameSText}},
    {x1_ethNameJadeMaskText, {x1_ethNamePreventsAPHalfText2, x1_ethNameJText}},
    {x1_ethNameClockShieldText, {x1_ethNamePreventsSlowText2, x1_ethNameCText}},
    {x1_ethNameSnakeHunterText, {x1_ethNamePreventsPoisonText2, x1_ethNameSText}},
    {x1_ethNameDefibrillatorVestText, {x1_ethNamePreventsInstantKOText2, x1_ethNameDText}},
    {x1_ethNameSoldierSHonorText, {x1_ethNamePreventsAttackDisableText2, x1_ethNameSText}},
    {x1_ethNameChakraShieldText, {x1_ethNamePreventsEPDamageText, x1_ethNameCText}},
    {x1_ethNameRedRingText, {x1_ethNamePhysAtk2Text, x1_ethNameRText}},
    {x1_ethNameGreenRingText, {x1_ethNamePhysDef2Text, x1_ethNameGText}},
    {x1_ethNameBlueRingText, {x1_ethNameDexterity2Text, x1_ethNameBText}},
    {x1_ethNameKoboldRingText, {x1_ethNameEvade2Text, x1_ethNameKText}},
    {x1_ethNamePurpleRingText, {x1_ethNameEtherAtk2Text, x1_ethNamePText}},
    {x1_ethNameOrangeRingText, {x1_ethNameEtherDef2Text, x1_ethNameOText}},
    {x1_ethNameWhiteRingText, {x1_ethNameAgility1Text, x1_ethNameWText}},
    {x1_ethNameHunterGoggleText, {x1_ethNameIncreasesCriticalHitRate5Format, x1_ethNameHText}},
    {x1_ethNameSamuraiHeartText, {x1_ethNameIncreasesCounterRate1012Format, x1_ethNameSText}},
    {x1_ethNameCrossText, {x1_ethNameDamageDown10Format, x1_ethNameCText}},
    {x1_ethNameYamatoBeltText, {x1_ethNameIncreasesMaxHP15Format, x1_ethNameYText}},
    {x1_ethNameSilverCrownText, {x1_ethNameIncreasesMaxEP15Format, x1_ethNameSText}},
    {x1_ethNameThiefRingText, {x1_ethNameIncreasesRareItemAcquisitionRate10Format2, x1_ethNameTText}},
    {x1_ethNameCatBurglarGlovesText, {x1_ethNameIncreasesRareItemAcquisitionRate30Format2, x1_ethNameCText}},
    {x1_ethNameCommanderSCrestText, {x1_ethNameEachTurnAP1CharactersOnlyText, x1_ethNameCText}},
    {x1_ethNameGoldenDiceText, {x1_ethNameFluctuatingDamageDependingOnHPText, x1_ethNameGText}},
    {x1_ethNameSpeedShoesText, {x1_ethNameIncreasesSpeed25Format, x1_ethNameSText}},
    {x1_ethNameDoubleBusterText, {x1_ethName2xTechAttackPossibleText, x1_ethNameDText}},
    {x1_ethNameBattleMaskText, {x1_ethNameIncreasesHISlotTechAttackCriticalText, x1_ethNameBText}},
    {x1_ethNameAngelRingText, {x1_ethNameEPConsumption12Text, x1_ethNameAText}},
    {x1_ethNameGeminiClockText, {x1_ethNameStatusEffectTimeX2Text, x1_ethNameGText}},
    {x1_ethNameLifeStoneText, {x1_ethNameRecoveryAmountX2Text, x1_ethNameLText}},
    {x1_ethNameMasterSPendantText, {x1_ethNameIncreasesExperiencePoints25Format, x1_ethNameMText}},
    {x1_ethNameReserveText, {x1_ethNameReserveText, x1_ethNameRText}},
    {x1_ethNameBravesoulText, {x1_ethNameIncreasesStrAsHPDecreasesText, x1_ethNameBText}},
    {x1_ethNameBlueTopazText, {x1_ethNameVeilSupportEffectText, x1_ethNameBText}},
    {x1_ethNameRedTopazText, {x1_ethNameAntiVeilSupportEffectText2, x1_ethNameRText}},
    {x1_ethNameRedRingSText, {x1_ethNamePhysAtk4Text, x1_ethNameRText}},
    {x1_ethNameGreenRingSText, {x1_ethNamePhysDef4Text, x1_ethNameGText}},
    {x1_ethNameBlueRingSText, {x1_ethNameDexterity4Text, x1_ethNameBText}},
    {x1_ethNameCobaltRingSText, {x1_ethNameEvade4Text, x1_ethNameCText}},
    {x1_ethNamePurpleRingSText, {x1_ethNameEtherAtk4Text, x1_ethNamePText}},
    {x1_ethNameOrangeRingSText, {x1_ethNameEtherDef4Text, x1_ethNameOText}},
    {x1_ethNameScopeText, {x1_ethNameDisplaysEnemyHPInformationText, x1_ethNameSText}},
    {x1_ethNameBladeSoulText, {x1_ethNamePreventsConfusionText, x1_ethNameBText}},
    {x1_ethNameFieldRingText, {x1_ethNamePreventsStopText, x1_ethNameFText}},
    {x1_ethNameRevengePowerText, {x1_ethNameAutoBoostWhenAttackedCounter10Text2, x1_ethNameRText}},
    {x1_ethNameBoostPackText, {x1_ethNameBoost1AtStartOfBattleText, x1_ethNameBText}},
    {x1_ethNameReserveText, {x1_ethNameJpText, x1_ethNameRText}},
    {x1_ethNameReserveText, {x1_ethNameJpText, x1_ethNameRText}},
    {x1_ethNameReserveText, {x1_ethNameJpText, x1_ethNameRText}},
    {x1_ethNameReserveText, {x1_ethNameJpText, x1_ethNameRText}},
    {x1_ethNameReserveText, {x1_ethNameJpText, x1_ethNameRText}},
    {x1_ethNameReserveText, {x1_ethNameJpText, x1_ethNameRText}},
    {x1_ethNameFastCircuit25Text, {x1_ethNameIncreasesSpeed25Format, x1_ethNameFText}},
    {x1_ethNameFastCircuit50Text, {x1_ethNameIncreasesSpeed50Format, x1_ethNameFText}},
    {x1_ethNameBMAXCircuitText, {x1_ethNameEnablesUseOfBoostText, x1_ethNameBText}},
    {x1_ethNameArmorProtectUnitText, {x1_ethNamePreventsArmorFailureText, x1_ethNameAText}},
    {x1_ethNameScopeShieldText, {x1_ethNamePreventsDexterityDownEvadeDownText, x1_ethNameSText}},
    {x1_ethNamePowerShieldText, {x1_ethNamePreventsPowerLossText, x1_ethNamePText}},
    {x1_ethNameEngineShieldText, {x1_ethNamePreventsEngineStopText, x1_ethNameEText}},
    {x1_ethNameGearShieldText, {x1_ethNamePreventsSlowText, x1_ethNameGText}},
    {x1_ethNameECircuitShieldText, {x1_ethNamePreventsEtherCrashText, x1_ethNameEText}},
    {x1_ethNameMChipGuardText, {x1_ethNamePreventsWearText, x1_ethNameMText}},
    {x1_ethNameAPShieldText, {x1_ethNamePreventsAPHalfText, x1_ethNameAText}},
    {x1_ethNameWCircuitShieldText, {x1_ethNamePreventsAttackDisableText, x1_ethNameWText}},
    {x1_ethNameCockpitGuardText, {x1_ethNamePreventsPilotConfusionSleepText, x1_ethNameCText}},
    {x1_ethNameTunedCircuitText, {x1_ethNameAgility1Text, x1_ethNameTText}},
    {x1_ethNameGuardCleanerText, {x1_ethNameClearsStatusAbnormalitiesWhenGuardingText, x1_ethNameGText}},
    {x1_ethNameGuardRecoveryText, {x1_ethNameRecovers10FMaxFHPWhenText, x1_ethNameGText}},
    {x1_ethNameAuxiliaryArmorAText, {x1_ethNameArmor2Text, x1_ethNameAText}},
    {x1_ethNameAuxiliaryArmorBText, {x1_ethNameArmor4Text, x1_ethNameAText}},
    {x1_ethNameAuxiliaryArmorCText, {x1_ethNameArmor6Text, x1_ethNameAText}},
    {x1_ethNameReserveText, {x1_ethNameJpText, x1_ethNameRText}},
    {x1_ethNameReserveText, {x1_ethNameJpText, x1_ethNameRText}},
    {x1_ethNameReserveText, {x1_ethNameJpText, x1_ethNameRText}},
    {x1_ethNameReserveText, {x1_ethNameJpText, x1_ethNameRText}},
    {x1_ethNameReserveText, {x1_ethNameJpText, x1_ethNameRText}},
    {x1_ethNameReserveText, {x1_ethNameJpText, x1_ethNameRText}},
    {x1_ethNameReserveText, {x1_ethNameJpText, x1_ethNameRText}},
    {x1_ethNameEFCircuitAText, {x1_ethNameEtherDef2Text, x1_ethNameEText}},
    {x1_ethNameEFCircuitBText, {x1_ethNameEtherDef4Text, x1_ethNameEText}},
    {x1_ethNameEFCircuitCText, {x1_ethNameEtherDef6Text, x1_ethNameEText}},
    {x1_ethNameReserveText, {x1_ethNameJpText, x1_ethNameRText}},
    {x1_ethNameReserveText, {x1_ethNameJpText, x1_ethNameRText}},
    {x1_ethNameReserveText, {x1_ethNameJpText, x1_ethNameRText}},
    {x1_ethNameReserveText, {x1_ethNameJpText, x1_ethNameRText}},
    {x1_ethNameReserveText, {x1_ethNameJpText, x1_ethNameRText}},
    {x1_ethNameReserveText, {x1_ethNameJpText, x1_ethNameRText}},
    {x1_ethNameReserveText, {x1_ethNameJpText, x1_ethNameRText}},
    {x1_ethNameAntiFireArmorText, {x1_ethNameReducesFTypeDamage25Format, x1_ethNameAText}},
    {x1_ethNameAntiIceArmorText, {x1_ethNameReducesITypeDamage25Format, x1_ethNameAText}},
    {x1_ethNameAntiLightningArmorText, {x1_ethNameReducesLTypeDamage25Format, x1_ethNameAText}},
    {x1_ethNameAntiBeamArmorText, {x1_ethNameReducesBTypeDamage25Format, x1_ethNameAText}},
    {x1_ethNameReserveText, {x1_ethNameJpText, x1_ethNameRText}},
    {x1_ethNameReserveText, {x1_ethNameJpText, x1_ethNameRText}},
    {x1_ethNameReserveText, {x1_ethNameJpText, x1_ethNameRText}},
    {x1_ethNameReserveText, {x1_ethNameJpText, x1_ethNameRText}},
    {x1_ethNameReserveText, {x1_ethNameJpText, x1_ethNameRText}},
    {x1_ethNameReserveText, {x1_ethNameJpText, x1_ethNameRText}},
    {x1_ethNameReserveText, {x1_ethNameJpText, x1_ethNameRText}},
    {x1_ethNameReserveText, {x1_ethNameJpText, x1_ethNameRText}},
    {x1_ethNameReserveText, {x1_ethNameJpText, x1_ethNameRText}},
    {x1_ethNameReserveText, {x1_ethNameJpText, x1_ethNameRText}},
    {x1_ethNameReserveText, {x1_ethNameJpText, x1_ethNameRText}},
    {x1_ethNameReserveText, {x1_ethNameJpText, x1_ethNameRText}}};

static EthName wepNameTbl[114] = {
    {x1_ethNameSpaceGlovesText, {x1_ethNameChaosGlovesUsedWhenWorkingInText, x1_ethNameSText}},
    {x1_ethNameNavyGlovesText, {x1_ethNameChaosMilitaryIssueGlovesMadeOfText, x1_ethNameNText}},
    {x1_ethNameRiderGlovesText, {x1_ethNameChaosTypicalRidingGlovesForWinterText, x1_ethNameRText}},
    {x1_ethNameWorkGlovesText, {x1_ethNameChaosGlovesForDoItYourselfersText, x1_ethNameWText}},
    {x1_ethNameReserveText, {x1_ethNameJpText, x1_ethNameRText}},
    {x1_ethNameReserveText, {x1_ethNameJpText, x1_ethNameRText}},
    {x1_ethNameHoleyGlovesText, {x1_ethNameChaosWornOutGlovesWithHolesText, x1_ethNameHText}},
    {x1_ethNameReserveText, {x1_ethNameJpText, x1_ethNameRText}},
    {x1_ethNameReserveText, {x1_ethNameJpText, x1_ethNameRText}},
    {x1_ethNameReserveText, {x1_ethNameJpText, x1_ethNameRText}},
    {x1_ethNameReserveText, {x1_ethNameJpText, x1_ethNameRText}},
    {x1_ethNameReserveText, {x1_ethNameJpText, x1_ethNameRText}},
    {x1_ethNameReserveText, {x1_ethNameJpText, x1_ethNameRText}},
    {x1_ethNameReserveText, {x1_ethNameJpText, x1_ethNameRText}},
    {x1_ethNameReserveText, {x1_ethNameJpText, x1_ethNameRText}},
    {x1_ethNameReserveText, {x1_ethNameJpText, x1_ethNameRText}},
    {x1_ethNameReserveText, {x1_ethNameJpText, x1_ethNameRText}},
    {x1_ethNameFGSHOTText, {x1_ethNameSingleLinePierceTripleGatlingGunText, x1_ethNameFText}},
    {x1_ethNameFMSHOTText, {x1_ethNameAllAirHitArmMissilePodText, x1_ethNameFText}},
    {x1_ethNameFBSHOTText, {x1_ethNameSingleLineBeamEA120DragonSkullFormat, x1_ethNameFText}},
    {x1_ethNameFRSHOTText, {x1_ethNameSingleLinePierceShortRailCannonText, x1_ethNameFText}},
    {x1_ethNameFSCYTHEText, {x1_ethNameAllLineNoneEA300ScytheThatFormat, x1_ethNameFText}},
    {x1_ethNameReserveText, {x1_ethNameJpText, x1_ethNameRText}},
    {x1_ethNameBattleRodText, {x1_ethNameMOMOTypicalSelfDefenseScepterPhysText, x1_ethNameBText}},
    {x1_ethNameMetalRodText, {x1_ethNameMOMOHardAndHeavyBattleScepterText, x1_ethNameMText}},
    {x1_ethNamePlatinumRodText, {x1_ethNameMOMOLightPowerfulScepterPhysAtkText, x1_ethNamePText}},
    {x1_ethNameMithrilRodText, {x1_ethNameMOMOScepterMadeFromRareMaterialsText, x1_ethNameMText}},
    {x1_ethNameWHammerRodText, {x1_ethNameMOMOConfusionAgainstBGTypesText, x1_ethNameWText}},
    {x1_ethNameSaintRodText, {x1_ethNameMOMOAHeroSScepterMadeText, x1_ethNameSText}},
    {x1_ethNameReserveText, {x1_ethNameJpText, x1_ethNameRText}},
    {x1_ethNameDragonRodText, {x1_ethNameMOMOScepterWithConcentratedEnergyWithinText, x1_ethNameDText}},
    {x1_ethNamePenguinRodText, {x1_ethNameMOMOSlowAgainstBGTypesText, x1_ethNamePText}},
    {x1_ethNameReserveText, {x1_ethNameJpText, x1_ethNameRText}},
    {x1_ethNameReserveText, {x1_ethNameJpText, x1_ethNameRText}},
    {x1_ethNameReserveText, {x1_ethNameJpText, x1_ethNameRText}},
    {x1_ethNameReserveText, {x1_ethNameJpText, x1_ethNameRText}},
    {x1_ethNameReserveText, {x1_ethNameJpText, x1_ethNameRText}},
    {x1_ethNameReserveText, {x1_ethNameJpText, x1_ethNameRText}},
    {x1_ethNameReserveText, {x1_ethNameJpText, x1_ethNameRText}},
    {x1_ethNameReserveText, {x1_ethNameJpText, x1_ethNameRText}},
    {x1_ethNameReserveText, {x1_ethNameJpText, x1_ethNameRText}},
    {x1_ethNameBMP55SXText, {x1_ethNameAllLineBeamEA135ZiggySFormat, x1_ethNameBText}},
    {x1_ethNameMSP89SXText, {x1_ethNameAllLineHitZiggySMissileText, x1_ethNameMText}},
    {x1_ethNameReserveText, {x1_ethNameJpText, x1_ethNameRText}},
    {x1_ethNameReserveText, {x1_ethNameJpText, x1_ethNameRText}},
    {x1_ethNameROOK505Text, {x1_ethNameJrStandardRookCoGunText, x1_ethNameRText}},
    {x1_ethNameMAKAROVText, {x1_ethNameJrAnHeirloomQualityAntiqueGunText, x1_ethNameMText}},
    {x1_ethNameSAIFAR45Text, {x1_ethNameJrSecondGenerationGunBySaifarText, x1_ethNameSText}},
    {x1_ethNameCROSSText, {x1_ethNameJrAnOriginalGunMadeByText, x1_ethNameCText}},
    {x1_ethNameBLOOD9Text, {x1_ethNameJrLegendaryGunHailedAsTheText, x1_ethNameBText}},
    {x1_ethNameReserveText, {x1_ethNameJpText, x1_ethNameRText}},
    {x1_ethNameReserveText, {x1_ethNameJpText, x1_ethNameRText}},
    {x1_ethNameReserveText, {x1_ethNameJpText, x1_ethNameRText}},
    {x1_ethNameReserveText, {x1_ethNameJpText, x1_ethNameRText}},
    {x1_ethNameReserveText, {x1_ethNameJpText, x1_ethNameRText}},
    {x1_ethNameReserveText, {x1_ethNameJpText, x1_ethNameRText}},
    {x1_ethNameReserveText, {x1_ethNameJpText, x1_ethNameRText}},
    {x1_ethNameReserveText, {x1_ethNameJpText, x1_ethNameRText}},
    {x1_ethNameReserveText, {x1_ethNameJpText, x1_ethNameRText}},
    {x1_ethNameReserveText, {x1_ethNameJpText, x1_ethNameRText}},
    {x1_ethNameReserveText, {x1_ethNameJpText, x1_ethNameRText}},
    {x1_ethNameReserveText, {x1_ethNameJpText, x1_ethNameRText}},
    {x1_ethNameReserveText, {x1_ethNameJpText, x1_ethNameRText}},
    {x1_ethNameReserveText, {x1_ethNameJpText, x1_ethNameRText}},
    {x1_ethNameReserveText, {x1_ethNameJpText, x1_ethNameRText}},
    {x1_ethNameReserveText, {x1_ethNameJpText, x1_ethNameRText}},
    {x1_ethNameReserveText, {x1_ethNameJpText, x1_ethNameRText}},
    {x1_ethNameReserveText, {x1_ethNameJpText, x1_ethNameRText}},
    {x1_ethNameMWSText, {x1_ethNameShionSpecialWeaponManufacturedByVectorText, x1_ethNameMText}},
    {x1_ethNameHANDText, {x1_ethNameSingleNearHitText, x1_ethNameHText}},
    {x1_ethNameAXE11AGText, {x1_ethNameSingleNearSlashWACTFederationText3, x1_ethNameAText}},
    {x1_ethNameSWD21AGText, {x1_ethNameSingleNearSlashWACTFederationText2, x1_ethNameSText}},
    {x1_ethNameSWD34VXText, {x1_ethNameSingleNearSlashWACTVectorText, x1_ethNameSText}},
    {x1_ethNameDLCO2AG4Text, {x1_ethNameSingleNearPierceWACTFederationText, x1_ethNameDText}},
    {x1_ethNameHG45VXText, {x1_ethNameSingleLinePierceWACTHandgunText, x1_ethNameHText}},
    {x1_ethNameHG75VXText, {x1_ethNameSingleLinePierceWACTHandgunText, x1_ethNameHText}},
    {x1_ethNameHMR55AGText, {x1_ethNameSingleNearHitWACTFederationText, x1_ethNameHText}},
    {x1_ethNameWCT02AG4Text, {x1_ethNameSingleNearSlashWACTFederationText, x1_ethNameWText}},
    {x1_ethNameHMRAG5Text, {x1_ethNameSingleNearHitFederationArmyHeavyText, x1_ethNameHText}},
    {x1_ethNameSMG99AGText, {x1_ethNameSingleLinePierceWACTFederationText3, x1_ethNameSText}},
    {x1_ethNameSMG32VXText, {x1_ethNameSingleLinePierceWACTSubmachineText, x1_ethNameSText}},
    {x1_ethNameLG10AGText, {x1_ethNameSingleLinePierceWACTFederationText2, x1_ethNameLText}},
    {x1_ethNameLG24VXText, {x1_ethNameSingleLineBeamEA120WACTFormat, x1_ethNameLText}},
    {x1_ethNameLG100VXText, {x1_ethNameSingleLineBeamEA300LongBeamFormat, x1_ethNameLText}},
    {x1_ethNameBA15VXText, {x1_ethNameSingleLineBeamEA185WACTFormat, x1_ethNameBText}},
    {x1_ethNameBSW13AGText, {x1_ethNameSingleNearSlashBeamWACTText, x1_ethNameBText}},
    {x1_ethNameLM11VXText, {x1_ethNameSingleNearSlashWACTLancerText, x1_ethNameLText}},
    {x1_ethNamePB55AGText, {x1_ethNameSingleNearPierceFederationArmyBunkerText, x1_ethNamePText}},
    {x1_ethNameFLM64AGText, {x1_ethNameSingleLineFireEA150WACTFormat, x1_ethNameFText}},
    {x1_ethNameGRD20AGText, {x1_ethNameSingleLineFireWACTFederationText, x1_ethNameGText}},
    {x1_ethNameGLG76AGText, {x1_ethNameSingleLinePierceWACTFederationText, x1_ethNameGText}},
    {x1_ethNameHGGAG5Text, {x1_ethNameSingleLinePierceWACTFederationText, x1_ethNameHText}},
    {x1_ethNameHMP33AGText, {x1_ethNameAllAirHitFederationArmyHandText, x1_ethNameHText}},
    {x1_ethNameHMPAG5Text, {x1_ethNameAllAirHitFederationArmyHandText, x1_ethNameHText}},
    {x1_ethNameBL24AGText, {x1_ethNameSingleLineBeamEA200FederationArmyFormat, x1_ethNameBText}},
    {x1_ethNameCB85VXText, {x1_ethNameEnemiesAllAlliesAirSChaffText, x1_ethNameCText}},
    {x1_ethNameAIRCAG2Text, {x1_ethNameJpText, x1_ethNameAText}},
    {x1_ethNameBMP45VXText, {x1_ethNameAllAirBeamEA130WideBeamFormat, x1_ethNameBText}},
    {x1_ethNameLCAG5Text, {x1_ethNameSingleLinePierceFederationArmyLongText, x1_ethNameLText}},
    {x1_ethNameBMPAG5Text, {x1_ethNameAllAirHitFederationArmyLargeText, x1_ethNameBText}},
    {x1_ethNameSHB67AGText, {x1_ethNameSingleAirBeamEA130DefenseFederationFormat, x1_ethNameSText}},
    {x1_ethNameSHD02AGText, {x1_ethNameDefenseFederationArmyShieldText, x1_ethNameSText}},
    {x1_ethNameSHD12VXText, {x1_ethNameDefenseShieldManufacturedByVectorText, x1_ethNameSText}},
    {x1_ethNameBBCAG5Text, {x1_ethNameSingleLineBeamEA600FederationArmyFormat, x1_ethNameBText}},
    {x1_ethNameAIRDAG2Text, {x1_ethNameAllAirBeamEA250FederationArmyFormat, x1_ethNameAText}},
    {x1_ethNameECM1VXText, {x1_ethNameSingleLineSECMPodManufacturedText, x1_ethNameEText}},
    {x1_ethNameECM2VXText, {x1_ethNameAllAirSECMPodManufacturedText, x1_ethNameEText}},
    {x1_ethNameSMP53AGText, {x1_ethNameAllAirHitFederationArmyMissileText, x1_ethNameSText}},
    {x1_ethNameERVXText, {x1_ethNameSingleNearSlashWACTElectroText, x1_ethNameEText}},
    {x1_ethNameLWVX2Text, {x1_ethNameAllAirBeamEA300LanceManufacturedFormat, x1_ethNameLText}},
    {x1_ethNameDEFVXText, {x1_ethNameAllAlliesEtherShieldDefensiveShieldText, x1_ethNameDText}},
    {x1_ethNameGLG76AGText, {x1_ethNameSingleLinePierceWACTFederationText, x1_ethNameGText}},
    {x1_ethNameHGGAG5Text, {x1_ethNameSingleLinePierceWACTFederationText, x1_ethNameHText}},
    {x1_ethNameHMPAG5Text, {x1_ethNameAllAirPierceFederationArmyHandText, x1_ethNameHText}}};

static EthName bltNameTbl[178] = {
    {x1_ethNameBXS001VText, {x1_ethNameShionTechAttackShockBladeSlowText, x1_ethNameBText}},
    {x1_ethNameBXS002VText, {x1_ethNameShionTechAttackShockBladePowerText, x1_ethNameBText}},
    {x1_ethNameBXS003VText, {x1_ethNameShionTechAttackShockBladeArmorText, x1_ethNameBText}},
    {x1_ethNameBXS004VText, {x1_ethNameShionTechAttackShockBladePhysText2, x1_ethNameBText}},
    {x1_ethNameBXS005VText, {x1_ethNameShionTechAttackShockBladePhysText, x1_ethNameBText}},
    {x1_ethNameBXS006VText, {x1_ethNameJpText, x1_ethNameJpText}},
    {x1_ethNameBXS007VText, {x1_ethNameJpText, x1_ethNameJpText}},
    {x1_ethNameBXS008VText, {x1_ethNameJpText, x1_ethNameJpText}},
    {x1_ethNameBXS009VText, {x1_ethNameJpText, x1_ethNameJpText}},
    {x1_ethNameBXS010VText, {x1_ethNameJpText, x1_ethNameJpText}},
    {x1_ethNameBXS011VText, {x1_ethNameJpText, x1_ethNameJpText}},
    {x1_ethNameBXS012VText, {x1_ethNameJpText, x1_ethNameJpText}},
    {x1_ethNameBXS013VText, {x1_ethNameJpText, x1_ethNameJpText}},
    {x1_ethNameBXS014VText, {x1_ethNameJpText, x1_ethNameJpText}},
    {x1_ethNameBXS015VText, {x1_ethNameJpText, x1_ethNameJpText}},
    {x1_ethNameKGS10VText, {x1_ethNameKOSMOSBulletsForFGSHOTText, x1_ethNameKText}},
    {x1_ethNameKMS30VText, {x1_ethNameKOSMOSBulletsForFMSHOTText, x1_ethNameKText}},
    {x1_ethNameKGS12VText, {x1_ethNameJpText, x1_ethNameJpText}},
    {x1_ethNameKMS32VText, {x1_ethNameJpText, x1_ethNameJpText}},
    {x1_ethNameKRS50VText, {x1_ethNameKOSMOSBulletsForFRSHOTText, x1_ethNameKText}},
    {x1_ethNameKGS14VText, {x1_ethNameJpText, x1_ethNameJpText}},
    {x1_ethNameKMS34VText, {x1_ethNameJpText, x1_ethNameJpText}},
    {x1_ethNameKRS52VText, {x1_ethNameJpText, x1_ethNameJpText}},
    {x1_ethNameKMS36VText, {x1_ethNameJpText, x1_ethNameJpText}},
    {x1_ethNameKGS16VText, {x1_ethNameJpText, x1_ethNameJpText}},
    {x1_ethNameKMS38VText, {x1_ethNameJpText, x1_ethNameJpText}},
    {x1_ethNameKRS54VText, {x1_ethNameJpText, x1_ethNameJpText}},
    {x1_ethNameReserveText, {x1_ethNameJpText, x1_ethNameRText}},
    {x1_ethNameReserveText, {x1_ethNameJpText, x1_ethNameRText}},
    {x1_ethNameReserveText, {x1_ethNameJpText, x1_ethNameRText}},
    {x1_ethNameMSS500Text, {x1_ethNameZiggyMissilesForMSP89SXPhysAtkText2, x1_ethNameMText}},
    {x1_ethNameMSS520Text, {x1_ethNameJpText, x1_ethNameJpText}},
    {x1_ethNameMSS540Text, {x1_ethNameZiggyMissilesForMSP89SXPhysAtkText, x1_ethNameMText}},
    {x1_ethNameMSS560Text, {x1_ethNameJpText, x1_ethNameJpText}},
    {x1_ethNameMSS580Text, {x1_ethNameJpText, x1_ethNameJpText}},
    {x1_ethNameReserveText, {x1_ethNameJpText, x1_ethNameRText}},
    {x1_ethNameReserveText, {x1_ethNameJpText, x1_ethNameRText}},
    {x1_ethNameReserveText, {x1_ethNameJpText, x1_ethNameRText}},
    {x1_ethNameReserveText, {x1_ethNameJpText, x1_ethNameRText}},
    {x1_ethNameReserveText, {x1_ethNameJpText, x1_ethNameRText}},
    {x1_ethNameReserveText, {x1_ethNameJpText, x1_ethNameRText}},
    {x1_ethNameReserveText, {x1_ethNameJpText, x1_ethNameRText}},
    {x1_ethNameReserveText, {x1_ethNameJpText, x1_ethNameRText}},
    {x1_ethNameReserveText, {x1_ethNameJpText, x1_ethNameRText}},
    {x1_ethNameReserveText, {x1_ethNameJpText, x1_ethNameRText}},
    {x1_ethNameRK200Text, {x1_ethNameJrBulletsForROOK505PhysAtkText2, x1_ethNameRText}},
    {x1_ethNameMAKAROVBulletsText, {x1_ethNameJrValuableBulletsForMAKAROVGunText, x1_ethNameMText}},
    {x1_ethNameRK280Text, {x1_ethNameJrBulletsForROOK505PhysAtkText, x1_ethNameRText}},
    {x1_ethNameReserveText, {x1_ethNameJpText, x1_ethNameRText}},
    {x1_ethNameSR500Text, {x1_ethNameJrBulletsForSAIFARPhysAtkText, x1_ethNameSText}},
    {x1_ethNameReserveText, {x1_ethNameJpText, x1_ethNameRText}},
    {x1_ethNameCS700Text, {x1_ethNameJrBulletsForCROSSPhysAtkText2, x1_ethNameCText}},
    {x1_ethNameBD900Text, {x1_ethNameJrBulletsForBLOOD9PhysAtkText, x1_ethNameBText}},
    {x1_ethNameCS700SLWText, {x1_ethNameJrBulletsForCROSSSlowAgainstText, x1_ethNameCText}},
    {x1_ethNameCS700PWDText, {x1_ethNameJrBulletsForCROSSPhysAtkText, x1_ethNameCText}},
    {x1_ethNameCS700DFDText, {x1_ethNameJrBulletsForCROSSPhysDefText, x1_ethNameCText}},
    {x1_ethNameCS700UVLText, {x1_ethNameJrBulletsForCROSSEtherAtkText, x1_ethNameCText}},
    {x1_ethNameReserveText, {x1_ethNameJpText, x1_ethNameRText}},
    {x1_ethNameReserveText, {x1_ethNameJpText, x1_ethNameRText}},
    {x1_ethNameReserveText, {x1_ethNameJpText, x1_ethNameRText}},
    {x1_ethNameReserveText, {x1_ethNameJpText, x1_ethNameRText}},
    {x1_ethNameReserveText, {x1_ethNameJpText, x1_ethNameRText}},
    {x1_ethNameReserveText, {x1_ethNameJpText, x1_ethNameRText}},
    {x1_ethNameReserveText, {x1_ethNameJpText, x1_ethNameRText}},
    {x1_ethNameReserveText, {x1_ethNameJpText, x1_ethNameRText}},
    {x1_ethNameReserveText, {x1_ethNameJpText, x1_ethNameRText}},
    {x1_ethNameReserveText, {x1_ethNameJpText, x1_ethNameRText}},
    {x1_ethNameReserveText, {x1_ethNameJpText, x1_ethNameRText}},
    {x1_ethNameHG45B1Text, {x1_ethNameHG45VXHandgunBulletsText, x1_ethNameHText}},
    {x1_ethNameReserveText, {x1_ethNameJpText, x1_ethNameRText}},
    {x1_ethNameReserveText, {x1_ethNameJpText, x1_ethNameRText}},
    {x1_ethNameReserveText, {x1_ethNameJpText, x1_ethNameRText}},
    {x1_ethNameReserveText, {x1_ethNameJpText, x1_ethNameRText}},
    {x1_ethNameLG10B1Text, {x1_ethNameLG10AGRifleBulletsText, x1_ethNameLText}},
    {x1_ethNameReserveText, {x1_ethNameJpText, x1_ethNameRText}},
    {x1_ethNameReserveText, {x1_ethNameJpText, x1_ethNameRText}},
    {x1_ethNameReserveText, {x1_ethNameJpText, x1_ethNameRText}},
    {x1_ethNameReserveText, {x1_ethNameJpText, x1_ethNameRText}},
    {x1_ethNameSMG99B1Text, {x1_ethNameSMG99AGSubmachineGunBulletsText, x1_ethNameSText}},
    {x1_ethNameReserveText, {x1_ethNameJpText, x1_ethNameRText}},
    {x1_ethNameReserveText, {x1_ethNameJpText, x1_ethNameRText}},
    {x1_ethNameReserveText, {x1_ethNameJpText, x1_ethNameRText}},
    {x1_ethNameReserveText, {x1_ethNameJpText, x1_ethNameRText}},
    {x1_ethNameGRD20B1Text, {x1_ethNameGRD20AGGrenadeAmmoText, x1_ethNameGText}},
    {x1_ethNameReserveText, {x1_ethNameJpText, x1_ethNameRText}},
    {x1_ethNameReserveText, {x1_ethNameJpText, x1_ethNameRText}},
    {x1_ethNameReserveText, {x1_ethNameJpText, x1_ethNameRText}},
    {x1_ethNameReserveText, {x1_ethNameJpText, x1_ethNameRText}},
    {x1_ethNameHMP33B1Text, {x1_ethNameHMP33HandMissilePodAmmoText, x1_ethNameHText}},
    {x1_ethNameReserveText, {x1_ethNameJpText, x1_ethNameRText}},
    {x1_ethNameReserveText, {x1_ethNameJpText, x1_ethNameRText}},
    {x1_ethNameReserveText, {x1_ethNameJpText, x1_ethNameRText}},
    {x1_ethNameReserveText, {x1_ethNameJpText, x1_ethNameRText}},
    {x1_ethNameLG100B1Text, {x1_ethNameNoBulletsText, x1_ethNameJpText}},
    {x1_ethNameReserveText, {x1_ethNameJpText, x1_ethNameRText}},
    {x1_ethNameReserveText, {x1_ethNameJpText, x1_ethNameRText}},
    {x1_ethNameReserveText, {x1_ethNameJpText, x1_ethNameRText}},
    {x1_ethNameReserveText, {x1_ethNameJpText, x1_ethNameRText}},
    {x1_ethNameCB85B1Text, {x1_ethNameCB85VXChaffBoxBulletsDexterityDownText, x1_ethNameCText}},
    {x1_ethNameCB85B2Text, {x1_ethNameCB85VXChaffBoxBulletsEtherAtkText, x1_ethNameCText}},
    {x1_ethNameCB85B3Text, {x1_ethNameCB85VXChaffBoxBulletsPhysAtkText, x1_ethNameCText}},
    {x1_ethNameCB85B4Text, {x1_ethNameCB85VXChaffBoxBulletsPhysDefText, x1_ethNameCText}},
    {x1_ethNameCB85B5Text, {x1_ethNameJpText, x1_ethNameCText}},
    {x1_ethNameECM1B1Text, {x1_ethNameECM1VXECMPodBulletsPowerText, x1_ethNameEText}},
    {x1_ethNameECM1B2Text, {x1_ethNameECM1VXECMPodBulletsArmorText, x1_ethNameEText}},
    {x1_ethNameECM1B3Text, {x1_ethNameECM1VXECMPodBulletsDexterityText, x1_ethNameEText}},
    {x1_ethNameECM1B4Text, {x1_ethNameECM1VXECMPodBulletsSlowText, x1_ethNameEText}},
    {x1_ethNameECM1B5Text, {x1_ethNameECM1VXECMPodBulletsWearText, x1_ethNameEText}},
    {x1_ethNameReserveText, {x1_ethNameJpText, x1_ethNameRText}},
    {x1_ethNameReserveText, {x1_ethNameJpText, x1_ethNameRText}},
    {x1_ethNameReserveText, {x1_ethNameJpText, x1_ethNameRText}},
    {x1_ethNameReserveText, {x1_ethNameJpText, x1_ethNameRText}},
    {x1_ethNameReserveText, {x1_ethNameJpText, x1_ethNameRText}},
    {x1_ethNameHG75B1Text, {x1_ethNameHG75VXHandgunBulletsText, x1_ethNameHText}},
    {x1_ethNameReserveText, {x1_ethNameJpText, x1_ethNameRText}},
    {x1_ethNameReserveText, {x1_ethNameJpText, x1_ethNameRText}},
    {x1_ethNameReserveText, {x1_ethNameJpText, x1_ethNameRText}},
    {x1_ethNameReserveText, {x1_ethNameJpText, x1_ethNameRText}},
    {x1_ethNameGLG76B1Text, {x1_ethNameGLG76AGGatlingGunBulletsText, x1_ethNameGText}},
    {x1_ethNameReserveText, {x1_ethNameJpText, x1_ethNameRText}},
    {x1_ethNameReserveText, {x1_ethNameJpText, x1_ethNameRText}},
    {x1_ethNameReserveText, {x1_ethNameJpText, x1_ethNameRText}},
    {x1_ethNameReserveText, {x1_ethNameJpText, x1_ethNameRText}},
    {x1_ethNameAXE11B1Text, {x1_ethNameNoBulletsText, x1_ethNameJpText}},
    {x1_ethNameReserveText, {x1_ethNameJpText, x1_ethNameRText}},
    {x1_ethNameReserveText, {x1_ethNameJpText, x1_ethNameRText}},
    {x1_ethNameReserveText, {x1_ethNameJpText, x1_ethNameRText}},
    {x1_ethNameReserveText, {x1_ethNameJpText, x1_ethNameRText}},
    {x1_ethNameSMP53B1Text, {x1_ethNameSMP53AGMissilePodAmmoText, x1_ethNameSText}},
    {x1_ethNameReserveText, {x1_ethNameJpText, x1_ethNameRText}},
    {x1_ethNameReserveText, {x1_ethNameJpText, x1_ethNameRText}},
    {x1_ethNameReserveText, {x1_ethNameJpText, x1_ethNameRText}},
    {x1_ethNameReserveText, {x1_ethNameJpText, x1_ethNameRText}},
    {x1_ethNameSMG32B1Text, {x1_ethNameSMG32VXSubmachineGunBulletsText, x1_ethNameSText}},
    {x1_ethNameReserveText, {x1_ethNameJpText, x1_ethNameRText}},
    {x1_ethNameReserveText, {x1_ethNameJpText, x1_ethNameRText}},
    {x1_ethNameReserveText, {x1_ethNameJpText, x1_ethNameRText}},
    {x1_ethNameReserveText, {x1_ethNameJpText, x1_ethNameRText}},
    {x1_ethNameECM2B1Text, {x1_ethNameECM2VXECMPodBulletsPhysText2, x1_ethNameEText}},
    {x1_ethNameECM2B2Text, {x1_ethNameECM2VXECMPodBulletsPhysText, x1_ethNameEText}},
    {x1_ethNameECM2B3Text, {x1_ethNameECM2VXECMPodBulletsDexterityText, x1_ethNameEText}},
    {x1_ethNameECM2B4Text, {x1_ethNameECM2VXECMPodBulletsSlowText, x1_ethNameEText}},
    {x1_ethNameECM2B5Text, {x1_ethNameECM2VXECMPodBulletsWearText, x1_ethNameEText}},
    {x1_ethNameReserveText, {x1_ethNameJpText, x1_ethNameRText}},
    {x1_ethNameReserveText, {x1_ethNameJpText, x1_ethNameRText}},
    {x1_ethNameReserveText, {x1_ethNameJpText, x1_ethNameRText}},
    {x1_ethNameReserveText, {x1_ethNameJpText, x1_ethNameRText}},
    {x1_ethNameReserveText, {x1_ethNameJpText, x1_ethNameRText}},
    {x1_ethNameBMPB1Text, {x1_ethNameNoBulletsText, x1_ethNameJpText}},
    {x1_ethNameReserveText, {x1_ethNameJpText, x1_ethNameRText}},
    {x1_ethNameReserveText, {x1_ethNameJpText, x1_ethNameRText}},
    {x1_ethNameReserveText, {x1_ethNameJpText, x1_ethNameRText}},
    {x1_ethNameReserveText, {x1_ethNameJpText, x1_ethNameRText}},
    {x1_ethNameHMPB1Text, {x1_ethNameHMPAG5HandMissilePodAmmoText, x1_ethNameHText}},
    {x1_ethNameReserveText, {x1_ethNameJpText, x1_ethNameRText}},
    {x1_ethNameReserveText, {x1_ethNameJpText, x1_ethNameRText}},
    {x1_ethNameReserveText, {x1_ethNameJpText, x1_ethNameRText}},
    {x1_ethNameReserveText, {x1_ethNameJpText, x1_ethNameRText}},
    {x1_ethNameHGGB1Text, {x1_ethNameHGGAG5GatlingGunBulletsText, x1_ethNameHText}},
    {x1_ethNameReserveText, {x1_ethNameJpText, x1_ethNameRText}},
    {x1_ethNameReserveText, {x1_ethNameJpText, x1_ethNameRText}},
    {x1_ethNameReserveText, {x1_ethNameJpText, x1_ethNameRText}},
    {x1_ethNameReserveText, {x1_ethNameJpText, x1_ethNameRText}},
    {x1_ethNameLCB1Text, {x1_ethNameLCAG5LongCannonAmmoText, x1_ethNameLText}},
    {x1_ethNameReserveText, {x1_ethNameJpText, x1_ethNameRText}},
    {x1_ethNameReserveText, {x1_ethNameJpText, x1_ethNameRText}},
    {x1_ethNameReserveText, {x1_ethNameJpText, x1_ethNameRText}},
    {x1_ethNameReserveText, {x1_ethNameJpText, x1_ethNameRText}},
    {x1_ethNameReserve1Text, {x1_ethNameJpText, x1_ethNameJpText}},
    {x1_ethNameReserve2Text, {x1_ethNameJpText, x1_ethNameJpText}},
    {x1_ethNameReserve3Text, {x1_ethNameJpText, x1_ethNameJpText}},
    {x1_ethNameReserve4Text, {x1_ethNameJpText, x1_ethNameJpText}},
    {x1_ethNameReserve5Text, {x1_ethNameJpText, x1_ethNameJpText}},
    {x1_ethNameReserve6Text, {x1_ethNameJpText, x1_ethNameJpText}},
    {x1_ethNameReserve7Text, {x1_ethNameJpText, x1_ethNameJpText}},
    {x1_ethNameReserve8Text, {x1_ethNameJpText, x1_ethNameJpText}},
    {x1_ethNameReserve9Text, {x1_ethNameJpText, x1_ethNameJpText}},
    {x1_ethNameReserve10Text, {x1_ethNameJpText, x1_ethNameJpText}}};

static EthName nrmNameTbl[44] = {{x1_ethNameTornadoSlashText, {x1_ethNameJpText, x1_ethNameJpText}},
                                 {x1_ethNameArrowText, {x1_ethNameJpText, x1_ethNameJpText}},
                                 {x1_ethNameSeraphimRushText, {x1_ethNameJpText, x1_ethNameJpText}},
                                 {x1_ethNameElectroUpperText, {x1_ethNameJpText, x1_ethNameJpText}},
                                 {x1_ethNameAngelShotText, {x1_ethNameJpText, x1_ethNameJpText}},
                                 {x1_ethNameStarThrustText, {x1_ethNameJpText, x1_ethNameJpText}},
                                 {x1_ethNamePUNCHText, {x1_ethNameJpText, x1_ethNameJpText}},
                                 {x1_ethNameBLASTERText, {x1_ethNameJpText, x1_ethNameJpText}},
                                 {x1_ethNameSSAULTText, {x1_ethNameJpText, x1_ethNameJpText}},
                                 {x1_ethNameSWORDText, {x1_ethNameJpText, x1_ethNameJpText}},
                                 {x1_ethNameBLASTERText, {x1_ethNameJpText, x1_ethNameJpText}},
                                 {x1_ethNameNEEDLEText, {x1_ethNameJpText, x1_ethNameJpText}},
                                 {x1_ethNameKnuckleText, {x1_ethNameJpText, x1_ethNameJpText}},
                                 {x1_ethNameFirecrackerText, {x1_ethNameJpText, x1_ethNameJpText}},
                                 {x1_ethNamePowerKickText, {x1_ethNameJpText, x1_ethNameJpText}},
                                 {x1_ethNameStunShockText, {x1_ethNameJpText, x1_ethNameJpText}},
                                 {x1_ethNameCherryBombText, {x1_ethNameJpText, x1_ethNameJpText}},
                                 {x1_ethNameSpinKickText, {x1_ethNameJpText, x1_ethNameJpText}},
                                 {x1_ethNameReserveText, {x1_ethNameJpText, x1_ethNameRText}},
                                 {x1_ethNameReserveText, {x1_ethNameJpText, x1_ethNameRText}},
                                 {x1_ethNameReserveText, {x1_ethNameJpText, x1_ethNameRText}},
                                 {x1_ethNameReserveText, {x1_ethNameJpText, x1_ethNameRText}},
                                 {x1_ethNameReserveText, {x1_ethNameJpText, x1_ethNameRText}},
                                 {x1_ethNameReserveText, {x1_ethNameJpText, x1_ethNameRText}},
                                 {x1_ethNameHighKickText, {x1_ethNameJpText, x1_ethNameJpText}},
                                 {x1_ethNameLaserBladeText, {x1_ethNameJpText, x1_ethNameJpText}},
                                 {x1_ethNameJackKnifeText, {x1_ethNameJpText, x1_ethNameJpText}},
                                 {x1_ethNameIgnitionText, {x1_ethNameJpText, x1_ethNameJpText}},
                                 {x1_ethNameLaserSwingText, {x1_ethNameJpText, x1_ethNameJpText}},
                                 {x1_ethNameJackBladeText, {x1_ethNameJpText, x1_ethNameJpText}},
                                 {x1_ethNameStardustText, {x1_ethNameJpText, x1_ethNameJpText}},
                                 {x1_ethNameMelodyRayText, {x1_ethNameJpText, x1_ethNameJpText}},
                                 {x1_ethNameTwinStarsText, {x1_ethNameJpText, x1_ethNameJpText}},
                                 {x1_ethNameDreamWhirlText, {x1_ethNameJpText, x1_ethNameJpText}},
                                 {x1_ethNameFlowerStormText, {x1_ethNameJpText, x1_ethNameJpText}},
                                 {x1_ethNameCosmicFlipText, {x1_ethNameJpText, x1_ethNameJpText}},
                                 {x1_ethNameCrossShotText, {x1_ethNameJpText, x1_ethNameJpText}},
                                 {x1_ethNameSouthpawText, {x1_ethNameJpText, x1_ethNameJpText}},
                                 {x1_ethNameTrickShotText, {x1_ethNameJpText, x1_ethNameJpText}},
                                 {x1_ethNameCoinSnapText, {x1_ethNameJpText, x1_ethNameJpText}},
                                 {x1_ethNameCrossfireText, {x1_ethNameJpText, x1_ethNameJpText}},
                                 {x1_ethNameHipShotText, {x1_ethNameJpText, x1_ethNameJpText}},
                                 {x1_ethNameRifleShotText, {x1_ethNameJpText, x1_ethNameJpText}},
                                 {x1_ethNameRushText, {x1_ethNameJpText, x1_ethNameJpText}}};

static EthName spcNameTbl[53] = {
    {x1_ethNameAngelWingsText, {x1_ethNameOneEnemyNearHitSpiritImpactText, x1_ethNameAText}},
    {x1_ethNameLunarSealText, {x1_ethNameOneEnemyLineSpiritAChiText, x1_ethNameLText}},
    {x1_ethNameHeavenSWrathText, {x1_ethNameOneEnemyNearSlashLightningSlashText, x1_ethNameHText}},
    {x1_ethNameAngelBlowText, {x1_ethNameAllEnemiesAirSpiritGiantChiText, x1_ethNameAText}},
    {x1_ethNameChainedBlastText, {x1_ethNameOneEnemyNearSpiritSPilotText, x1_ethNameCText}},
    {x1_ethNameDemonBanisherText, {x1_ethNameOneEnemyLineSCurseAgainstText, x1_ethNameDText}},
    {x1_ethNameArcticBlastText, {x1_ethNameAllEnemiesAirIceHurlDownText, x1_ethNameAText}},
    {x1_ethNameDivineSpearText, {x1_ethNameOneEnemyNearPierceSpiritOnlyText, x1_ethNameDText}},
    {x1_ethNameRBLADEText, {x1_ethNameOneEnemyNearSlashAttackWithText, x1_ethNameRText}},
    {x1_ethNameRCANNONText, {x1_ethNameOneEnemyLineBeamAttackWithText, x1_ethNameRText}},
    {x1_ethNameRDRILLText, {x1_ethNameOneEnemyNearPierceAttackWithText, x1_ethNameRText}},
    {x1_ethNameXBUSTERText, {x1_ethNameAllEnemiesLineBeamAbdominalSpreadText, x1_ethNameXText}},
    {x1_ethNameSCHAINText, {x1_ethNameOneEnemyLineSMultipleStatusText, x1_ethNameSText}},
    {x1_ethNameRHAMMERText, {x1_ethNameOneEnemyNearHitAttackWithText2, x1_ethNameRText}},
    {x1_ethNameRDRAGONText, {x1_ethNameOneEnemyNearHitAttackWithText, x1_ethNameRText}},
    {x1_ethNameLightningBlastText, {x1_ethNameOneEnemyNearHitLightningLightningText, x1_ethNameLText}},
    {x1_ethNameSpellRayText, {x1_ethNameOneEnemyLineBeamConcentratedEtherText, x1_ethNameSText}},
    {x1_ethNameShockBladeText, {x1_ethNameOneEnemyNearPierceSDifferentText, x1_ethNameSText}},
    {x1_ethNameThermalBlastText, {x1_ethNameOneEnemyNearHitFireViciousText, x1_ethNameTText}},
    {x1_ethNameEtherAmpText, {x1_ethNameOneEnemyNearS1TimeText, x1_ethNameEText}},
    {x1_ethNameGravityWellText, {x1_ethNameOneEnemyNearHitSSlowText, x1_ethNameGText}},
    {x1_ethNameLunarBladeText, {x1_ethNameOneEnemyNearSlashBeamSliceText, x1_ethNameLText}},
    {x1_ethNameRainBladeText, {x1_ethNameAllEnemiesAirBeamRainOfText, x1_ethNameRText}},
    {x1_ethNameReserveText, {x1_ethNameJpText, x1_ethNameRText}},
    {x1_ethNameReserveText, {x1_ethNameJpText, x1_ethNameRText}},
    {x1_ethNameReserveText, {x1_ethNameJpText, x1_ethNameRText}},
    {x1_ethNameReserveText, {x1_ethNameJpText, x1_ethNameRText}},
    {x1_ethNameReserveText, {x1_ethNameJpText, x1_ethNameRText}},
    {x1_ethNameReserveText, {x1_ethNameJpText, x1_ethNameRText}},
    {x1_ethNameReserveText, {x1_ethNameJpText, x1_ethNameRText}},
    {x1_ethNameReserveText, {x1_ethNameJpText, x1_ethNameRText}},
    {x1_ethNameCyberKickText, {x1_ethNameOneEnemyNearHitFireHundredText, x1_ethNameCText}},
    {x1_ethNameLightningFistText, {x1_ethNameOneEnemyLineLightningLightningAttackText, x1_ethNameLText}},
    {x1_ethNameMeteorShotText, {x1_ethNameAllEnemiesAirFireFireAttackText, x1_ethNameMText}},
    {x1_ethNameCycloneText, {x1_ethNameOneEnemyNearSlashATornadoText, x1_ethNameCText}},
    {x1_ethNameCrossLancerText, {x1_ethNameOneEnemyNearPierceACrossedText, x1_ethNameCText}},
    {x1_ethNameExecutionerText, {x1_ethNameAllEnemiesAirLightningLightningAttackText, x1_ethNameEText}},
    {x1_ethNameHellFireText, {x1_ethNameOneEnemyNearSlashFireFireText, x1_ethNameHText}},
    {x1_ethNameStarStrikeText, {x1_ethNameOneEnemyNearHitStrikeWithText, x1_ethNameSText}},
    {x1_ethNameFloralTempestText, {x1_ethNameOneEnemyNearSlashSlashWithText, x1_ethNameFText}},
    {x1_ethNameMeteorStormText, {x1_ethNameOneEnemyLineNoneAttackFromText, x1_ethNameMText}},
    {x1_ethNameStarCannonText, {x1_ethNameAllEnemiesAirHitStrikeWithText, x1_ethNameSText}},
    {x1_ethNameAngelArrowText, {x1_ethNameAllEnemiesAirPierceAttackWithText, x1_ethNameAText}},
    {x1_ethNameDarkScepterText, {x1_ethNameOneEnemyNearHitTurnGText, x1_ethNameDText}},
    {x1_ethNameMOMOSKissText, {x1_ethNameOneEnemyLineBeamCanBeText, x1_ethNameMText}},
    {x1_ethNameMagicCasterText, {x1_ethNameOneEnemyLineCanBeUsedText, x1_ethNameMText}},
    {x1_ethNamePreludeToBattleText, {x1_ethNameOneEnemyLinePierceCrossShotText, x1_ethNamePText}},
    {x1_ethNameMoonlitSerenadeText, {x1_ethNameOneEnemyLineSpiritAttackWithText, x1_ethNameMText}},
    {x1_ethNameStormWaltzText, {x1_ethNameAllEnemiesLinePierceCoinShotText, x1_ethNameSText}},
    {x1_ethNameLastSymphonyText, {x1_ethNameOneEnemyLinePierceConcentratedHeavyText, x1_ethNameLText}},
    {x1_ethNameMysticNocturneText, {x1_ethNameAllEnemiesAirSpiritAttackWithText, x1_ethNameMText}},
    {x1_ethNameAngelicRequiemText, {x1_ethNameAllEnemiesAirPierceSnipeFromText, x1_ethNameAText}},
    {x1_ethNameSoulRhapsodyText, {x1_ethNameOneEnemyLineSpiritAGunText, x1_ethNameSText}}};

static const char *enemyNameTbl[154] = {
    x1_ethNameDebugsterText,      x1_ethNameGoblinText,         x1_ethNameManticoreText,     x1_ethNameSkyFishText,
    x1_ethNameKoboldText,         x1_ethNameOgreText,           x1_ethNameTrollText,         x1_ethNameFairyText,
    x1_ethNameLarvaDollText,      x1_ethNameLarvaFaceText,      x1_ethNameCerberusText,      x1_ethNameGelFishText,
    x1_ethNameDemonText,          x1_ethNameHydraText,          x1_ethNameLizardmanText,     x1_ethNameUnicornText,
    x1_ethNameWyrmText,           x1_ethNameBugbearText,        x1_ethNameBasiliskText,      x1_ethNameDelphyneText,
    x1_ethNameAzazelText,         x1_ethNameArmarosText,        x1_ethNameBaraqijalText,     x1_ethNameDroneG1Text,
    x1_ethNameDroneG2Text,        x1_ethNameDroneG3Text,        x1_ethNameGoblinText,        x1_ethNameManticoreText,
    x1_ethNameSkyFishText,        x1_ethNameOudogogueText,      x1_ethNameAttackDroneText,   x1_ethNameGertzogFEText,
    x1_ethNameFEMA003Text,        x1_ethNameFEMA004Text,        x1_ethNameMeldGarethText,    x1_ethNameFEMA006Text,
    x1_ethNameCalxText,           x1_ethNameViveText,           x1_ethNameFERE003Text,       x1_ethNameDroneSPXText,
    x1_ethNameDroneMText,         x1_ethNameDroneFText,         x1_ethNameFedSoldierText,    x1_ethNameFedSoldierText,
    x1_ethNameDOMOAText,          x1_ethNameDOMOBText,          x1_ethNameCyberCrabText,     x1_ethNameShotCrabText,
    x1_ethNameGardisM1Text,       x1_ethNameGardisF10Text,      x1_ethNameWorkDroidText,     x1_ethNameCaptoMortumText,
    x1_ethNameGertzogUTText,      x1_ethNameUTMA010Text,        x1_ethNameKubelText,         x1_ethNameSchutzText,
    x1_ethNameDinGarethText,      x1_ethNameUTMA014Text,        x1_ethNameUTRE001Text,       x1_ethNameByproduct103Text,
    x1_ethNameByproduct145Text,   x1_ethNameByproduct172Text,   x1_ethNameAthra26SeriesText, x1_ethNameUTRE006Text,
    x1_ethNameMercurioText,       x1_ethNameZolfoText,          x1_ethNameMercurioText,      x1_ethNameZolfoText,
    x1_ethNameAmbixText,          x1_ethNameIosysText,          x1_ethNameXanthosisText,     x1_ethNameUTICSoldierText,
    x1_ethNameUTICSoldierText,    x1_ethNameDirlewangerText,    x1_ethNameUTICSoldierText,   x1_ethNameEinzatsText,
    x1_ethNameUTICSoldierXText,   x1_ethNameAcePilotText,       x1_ethNameDOMOText,          x1_ethNameDOMOText,
    x1_ethNameGardisF10Text,      x1_ethNameTrollText,          x1_ethNameAttackDroneText,   x1_ethNameDroneMText,
    x1_ethNameDroneFText,         x1_ethNameMONS008Text,        x1_ethNameMONS009Text,       x1_ethNameMONS010Text,
    x1_ethNameMONS011Text,        x1_ethNameMONS012Text,        x1_ethNameMONS013Text,       x1_ethNameMONS014Text,
    x1_ethNameMONS015Text,        x1_ethNameMONS016Text,        x1_ethNameMONS017Text,       x1_ethNameMONS018Text,
    x1_ethNameMONS019Text,        x1_ethNameMONS020Text,        x1_ethNameMONS021Text,       x1_ethNameMONS022Text,
    x1_ethNameMONS023Text,        x1_ethNameMONS024Text,        x1_ethNameMONS025Text,       x1_ethNameMONS026Text,
    x1_ethNameMONS027Text,        x1_ethNameMONS028Text,        x1_ethNameMONS029Text,       x1_ethNameMONS030Text,
    x1_ethNameMONS031Text,        x1_ethNameMONS032Text,        x1_ethNameMONS033Text,       x1_ethNameMONS034Text,
    x1_ethNameMONS035Text,        x1_ethNameMr100PointsText,    x1_ethNameMr1000PointsText,  x1_ethNameMr10000PointsText,
    x1_ethNameMr100000PointsText, x1_ethNameMr300000PointsText, x1_ethNameCyclopsText,       x1_ethNameMinotaurText,
    x1_ethNameGremlinText,        x1_ethNameGolemText,          x1_ethNameDOMOCarrierText,   x1_ethNameBOSS006Text,
    x1_ethNameDroneGXText,        x1_ethNameBOSS008Text,        x1_ethNameSvarozicText,      x1_ethNamePerunText,
    x1_ethNameStribogText,        x1_ethNameGargoyleText,       x1_ethNameTiamatText,        x1_ethNameEinRugelText,
    x1_ethNameDragonText,         x1_ethNameGigasText,          x1_ethNameRianonSeText,      x1_ethNameProtoDoraText,
    x1_ethNameDoppelwogelText,    x1_ethNameMargulisText,       x1_ethNameSimeonText,        x1_ethNameBOSS022Text,
    x1_ethNameBOSS023Text,        x1_ethNameJaldabaothText,     x1_ethNameRatatoskText,      x1_ethNameSophiePeithosText,
    x1_ethNameBOSS027Text,        x1_ethNameBOSS028Text,        x1_ethNameGreatJoeText,      x1_ethNameMintiaText,
    x1_ethNameBOSS031Text,        x1_ethNameBOSS032Text,        x1_ethNameAlbedoText,        x1_ethNameGremlinText,
    x1_ethNameGolemText,          x1_ethNameBOSS120Text};

static const char **statNameTbl[8] = {ba, ma, bb, mb, aa1, aa2, ab, 0};

static const char *playerNameTbl[PLAYER_NAME_COUNT] = {
    x1_ethNameChaosText, x1_ethNameKOSMOSText, x1_ethNameShionText, x1_ethNameJpText,     x1_ethNameZiggurat8Text, x1_ethNameMOMOText,
    x1_ethNameJrText,    x1_ethNameJpText,     x1_ethNameJpText,    x1_ethNameVirgilText, x1_ethNameMaryText,      x1_ethNameJpText,
    x1_ethNameJpText,    x1_ethNameJpText,     x1_ethNameJpText,    x1_ethNameJpText,     x1_ethNameVX01Text,      x1_ethNameVX02Text,
    x1_ethNameVX03Text,  x1_ethNameVX04Text,   x1_ethNameVX05Text,  x1_ethNameVX06Text,   x1_ethNameAG01Text,      x1_ethNameAG02Text,
    x1_ethNameAG03Text,  x1_ethNameAG04Text,   x1_ethNameAG05Text,  x1_ethNameAG06Text,   x1_ethNameBunnieText,    x1_ethNameJpText,
    x1_ethNameJpText,    x1_ethNameJpText};

static const char *ziggyName = x1_ethNameZiggyText;

static EthName engNameTbl[40] = {
    {x1_ethNameVX01G01Text, {x1_ethNameVX10000Text, x1_ethNameVText}}, {x1_ethNameVX01G02Text, {x1_ethNameVX10000Text, x1_ethNameVText}},
    {x1_ethNameVX01G03Text, {x1_ethNameVX10000Text, x1_ethNameVText}}, {x1_ethNameVX01G04Text, {x1_ethNameVX10000Text, x1_ethNameVText}},
    {x1_ethNameVX01G04Text, {x1_ethNameVX10000Text, x1_ethNameVText}}, {x1_ethNameVX01G05Text, {x1_ethNameVX10000Text, x1_ethNameVText}},
    {x1_ethNameVX01G06Text, {x1_ethNameVX10000Text, x1_ethNameVText}}, {x1_ethNameVX02G03Text, {x1_ethNameVX7000Text, x1_ethNameVText}},
    {x1_ethNameVX02G04Text, {x1_ethNameVX7000Text, x1_ethNameVText}},  {x1_ethNameVX02G04Text, {x1_ethNameVX7000Text, x1_ethNameVText}},
    {x1_ethNameVX02G05Text, {x1_ethNameVX7000Text, x1_ethNameVText}},  {x1_ethNameVX02G06Text, {x1_ethNameVX7000Text, x1_ethNameVText}},
    {x1_ethNameVX06G04Text, {x1_ethNameVX4000Text, x1_ethNameVText}},  {x1_ethNameVX06G04Text, {x1_ethNameVX4000Text, x1_ethNameVText}},
    {x1_ethNameVX06G05Text, {x1_ethNameVX4000Text, x1_ethNameVText}},  {x1_ethNameVX06G06Text, {x1_ethNameVX4000Text, x1_ethNameVText}},
    {x1_ethNameReserveText, {x1_ethNameJpText, x1_ethNameRText}},      {x1_ethNameReserveText, {x1_ethNameJpText, x1_ethNameRText}},
    {x1_ethNameReserveText, {x1_ethNameJpText, x1_ethNameRText}},      {x1_ethNameAGO2G02Text, {x1_ethNameAG02Text, x1_ethNameAText}},
    {x1_ethNameAG02G03Text, {x1_ethNameAG02Text, x1_ethNameAText}},    {x1_ethNameAG02G04Text, {x1_ethNameAG02Text, x1_ethNameAText}},
    {x1_ethNameAG02G04Text, {x1_ethNameAG02Text, x1_ethNameAText}},    {x1_ethNameAG02G05Text, {x1_ethNameAG02Text, x1_ethNameAText}},
    {x1_ethNameAG02G06Text, {x1_ethNameAG02Text, x1_ethNameAText}},    {x1_ethNameAG04G05Text, {x1_ethNameAG04Text, x1_ethNameAText}},
    {x1_ethNameAG04G06Text, {x1_ethNameAG04Text, x1_ethNameAText}},    {x1_ethNameAG05G06Text, {x1_ethNameAG05Text, x1_ethNameAText}},
    {x1_ethNameReserveText, {x1_ethNameJpText, x1_ethNameRText}},      {x1_ethNameReserveText, {x1_ethNameJpText, x1_ethNameRText}},
    {x1_ethNameReserveText, {x1_ethNameJpText, x1_ethNameRText}},      {x1_ethNameReserveText, {x1_ethNameJpText, x1_ethNameRText}},
    {x1_ethNameReserveText, {x1_ethNameJpText, x1_ethNameRText}},      {x1_ethNameReserveText, {x1_ethNameJpText, x1_ethNameRText}},
    {x1_ethNameReserveText, {x1_ethNameJpText, x1_ethNameRText}},      {x1_ethNameReserveText, {x1_ethNameJpText, x1_ethNameRText}},
    {x1_ethNameReserveText, {x1_ethNameJpText, x1_ethNameRText}},      {x1_ethNameReserveText, {x1_ethNameJpText, x1_ethNameRText}},
    {x1_ethNameReserveText, {x1_ethNameJpText, x1_ethNameRText}},      {x1_ethNameReserveText, {x1_ethNameJpText, x1_ethNameRText}}};

static EthName frmNameTbl[40] = {
    {x1_ethNameVX01F01Text, {x1_ethNameVX10000Text, x1_ethNameVText}}, {x1_ethNameVX01F02Text, {x1_ethNameVX10000Text, x1_ethNameVText}},
    {x1_ethNameVX01F03Text, {x1_ethNameVX10000Text, x1_ethNameVText}}, {x1_ethNameVX01F04Text, {x1_ethNameVX10000Text, x1_ethNameVText}},
    {x1_ethNameVX01F04Text, {x1_ethNameVX10000Text, x1_ethNameVText}}, {x1_ethNameVX01F05Text, {x1_ethNameVX10000Text, x1_ethNameVText}},
    {x1_ethNameVX01F06Text, {x1_ethNameVX10000Text, x1_ethNameVText}}, {x1_ethNameVX02F03Text, {x1_ethNameVX7000Text, x1_ethNameVText}},
    {x1_ethNameVX02F04Text, {x1_ethNameVX7000Text, x1_ethNameVText}},  {x1_ethNameVX02F04Text, {x1_ethNameVX7000Text, x1_ethNameVText}},
    {x1_ethNameVX02F05Text, {x1_ethNameVX7000Text, x1_ethNameVText}},  {x1_ethNameVX02F06Text, {x1_ethNameVX7000Text, x1_ethNameVText}},
    {x1_ethNameVX06F04Text, {x1_ethNameVX4000Text, x1_ethNameVText}},  {x1_ethNameVX06F04Text, {x1_ethNameVX4000Text, x1_ethNameVText}},
    {x1_ethNameVX06F05Text, {x1_ethNameVX4000Text, x1_ethNameVText}},  {x1_ethNameVX06F06Text, {x1_ethNameVX4000Text, x1_ethNameVText}},
    {x1_ethNameReserveText, {x1_ethNameJpText, x1_ethNameRText}},      {x1_ethNameReserveText, {x1_ethNameJpText, x1_ethNameRText}},
    {x1_ethNameReserveText, {x1_ethNameJpText, x1_ethNameRText}},      {x1_ethNameAG02F02Text, {x1_ethNameAG02Text, x1_ethNameVText}},
    {x1_ethNameAG02F03Text, {x1_ethNameAG02Text, x1_ethNameVText}},    {x1_ethNameAG02F04Text, {x1_ethNameAG02Text, x1_ethNameVText}},
    {x1_ethNameAG02F04Text, {x1_ethNameAG02Text, x1_ethNameVText}},    {x1_ethNameAG02F05Text, {x1_ethNameAG02Text, x1_ethNameVText}},
    {x1_ethNameAG02F06Text, {x1_ethNameAG02Text, x1_ethNameVText}},    {x1_ethNameAG04F05Text, {x1_ethNameAG04Text, x1_ethNameVText}},
    {x1_ethNameAG04F06Text, {x1_ethNameAG04Text, x1_ethNameVText}},    {x1_ethNameAG05F06Text, {x1_ethNameAG05Text, x1_ethNameVText}},
    {x1_ethNameReserveText, {x1_ethNameJpText, x1_ethNameRText}},      {x1_ethNameReserveText, {x1_ethNameJpText, x1_ethNameRText}},
    {x1_ethNameReserveText, {x1_ethNameJpText, x1_ethNameRText}},      {x1_ethNameReserveText, {x1_ethNameJpText, x1_ethNameRText}},
    {x1_ethNameReserveText, {x1_ethNameJpText, x1_ethNameRText}},      {x1_ethNameReserveText, {x1_ethNameJpText, x1_ethNameRText}},
    {x1_ethNameReserveText, {x1_ethNameJpText, x1_ethNameRText}},      {x1_ethNameReserveText, {x1_ethNameJpText, x1_ethNameRText}},
    {x1_ethNameReserveText, {x1_ethNameJpText, x1_ethNameRText}},      {x1_ethNameReserveText, {x1_ethNameJpText, x1_ethNameRText}},
    {x1_ethNameReserveText, {x1_ethNameJpText, x1_ethNameRText}},      {x1_ethNameReserveText, {x1_ethNameJpText, x1_ethNameRText}}};

/*
 * Returns the address of the name pointer for a 1-based ethId in ethNameTbl,
 * or 0 after printing an error when ethId <= 0.
 */
const char **x1_dataEthNameGet(int ethId) {
    if (ethId <= 0) {
        printf(x1_ethNameDataEthnameGetErrText, ethId);
        return 0;
    }
    return &ethNameTbl[ethId - 1].name;
}

const char x1_ethNameDataItmNameGetErrText[] = "** dataItmNameGet: err %d\n";

/*
 * Returns the address of the name pointer for a 1-based index in itmNameTbl,
 * or 0 after printing an error when index <= 0.
 */
const char **x1_dataItmNameGet(int index) {
    if (index <= 0) {
        printf(x1_ethNameDataItmNameGetErrText, index);
        return 0;
    }
    return &itmNameTbl[index - 1].name;
}

const char x1_ethNameDataSklNameGetErrText[] = "** dataSklNameGet: err %d\n";

/*
 * Returns the address of the name pointer for a 1-based index in sklNameTbl,
 * or 0 after printing an error when index <= 0.
 */
const char **x1_dataSklNameGet(int index) {
    if (index <= 0) {
        printf(x1_ethNameDataSklNameGetErrText, index);
        return 0;
    }
    return &sklNameTbl[index - 1].name;
}

const char x1_ethNameDataAccNameGetErrText[] = "** dataAccNameGet: err %d\n";

/*
 * Returns the address of the name pointer for a 1-based index in accNameTbl,
 * or 0 after printing an error when index <= 0.
 */
const char **x1_dataAccNameGet(int index) {
    if (index <= 0) {
        printf(x1_ethNameDataAccNameGetErrText, index);
        return 0;
    }
    return &accNameTbl[index - 1].name;
}

const char x1_ethNameDataWepNameGetErrText[] = "** dataWepNameGet: err %d\n";

/*
 * Returns the address of the name pointer for a 1-based index in wepNameTbl,
 * or 0 after printing an error when index <= 0.
 */
const char **x1_dataWepNameGet(int index) {
    if (index <= 0) {
        printf(x1_ethNameDataWepNameGetErrText, index);
        return 0;
    }
    return &wepNameTbl[index - 1].name;
}

const char x1_ethNameDataBltNameGetErrText[] = "** dataBltNameGet: err %d\n";

/*
 * Returns the address of the name pointer for a 1-based index in bltNameTbl,
 * or 0 after printing an error when index <= 0.
 */
const char **x1_dataBltNameGet(int index) {
    if (index <= 0) {
        printf(x1_ethNameDataBltNameGetErrText, index);
        return 0;
    }
    return &bltNameTbl[index - 1].name;
}

const char x1_ethNameDataNrmNameGetErrText[] = "** dataNrmNameGet: err %d\n";

/*
 * Returns the address of the name pointer for a 1-based index in nrmNameTbl,
 * or 0 after printing an error when index <= 0.
 */
const char **x1_dataNrmNameGet(int index) {
    if (index <= 0) {
        printf(x1_ethNameDataNrmNameGetErrText, index);
        return 0;
    }
    return &nrmNameTbl[index - 1].name;
}

const char x1_ethNameDataSpcNameGetErrText[] = "** dataSpcNameGet: err %d\n";
/*
 * Returns the name pointer slot for a special item id, or 0 after an error
 * message when index <= 0. Special ids continue after the normal item ids
 * (nrmNameTbl), so the table index is (index - SPC_NAME_FIRST_ID).
 */
const char **x1_dataSpcNameGet(int index) {
    if (index <= 0) {
        printf(x1_ethNameDataSpcNameGetErrText, index);
        return 0;
    }
    return &spcNameTbl[index - SPC_NAME_FIRST_ID].name;
}

const char x1_ethNameDataEnemyNameGetErrText[] = "** dataEnemyNameGet: err %d\n";
/*
 * Returns the address of the name pointer for an enemy id. enemyNameTbl holds
 * one pointer per enemy id, starting at ENEMY_NAME_FIRST_ID; ids below it print
 * an error and return 0.
 */
const char **x1_dataEnemyNameGet(int index) {
    if (index < ENEMY_NAME_FIRST_ID) {
        printf(x1_ethNameDataEnemyNameGetErrText, index);
        return 0;
    }
    return &enemyNameTbl[index - ENEMY_NAME_FIRST_ID];
}

/*
 * Returns the slot at `index` in the name table of statType, or 0 for a statType without a
 * table. The original tested statType < 9 although statNameTbl has eight entries, so 8 read
 * the word behind the table. The only caller (menuStatNamePut) never passes 8, and the port
 * returns 0 for it, as for the eighth entry, which has no table.
 */
const char **x1_dataStatNameGet(int statType, int index) {
    const char **name;

    name = 0;
    if (statType >= 0 && statType < (int)(sizeof(statNameTbl) / sizeof(statNameTbl[0])) &&
        statNameTbl[statType] != 0) {
        name = statNameTbl[statType] + index;
    }
    return name;
}

const char x1_ethNameDataPlayerNameGetErrText[] = "** dataPlayerNameGet: err %d\n";

/*
 * Returns the name pointer slot for a 1-based player id, or 0 after an error
 * message when id is above PLAYER_NAME_COUNT. Ziggurat 8 returns &ziggyName
 * instead once the scenario number reaches ZIGGURAT8_NAME_SCENARIO_FIRST.
 */
const char **x1_dataPlayerNameGet(int id) {
    int no;

    if (id > PLAYER_NAME_COUNT) {
        printf(x1_ethNameDataPlayerNameGetErrText, id);
        return 0;
    }
    if (id == PLAYER_ID_ZIGGURAT8) {
        no = x1_MenuScenarioNoGet();
        if (no >= ZIGGURAT8_NAME_SCENARIO_FIRST) {
            return &ziggyName;
        }
    }
    return &playerNameTbl[id - 1];
}

const char x1_ethNameDataEngNameGetErrText[] = "** dataEngNameGet: err %d\n";

/*
 * Returns the address of the name pointer for a 1-based index in engNameTbl,
 * or 0 after printing an error when index <= 0.
 */
const char **x1_dataEngNameGet(int index) {
    if (index <= 0) {
        printf(x1_ethNameDataEngNameGetErrText, index);
        return 0;
    }
    return &engNameTbl[index - 1].name;
}

const char x1_ethNameDataFrmNameGetErrText[40] = "** dataFrmNameGet: err %d\n";

/*
 * Returns the address of the name pointer for a 1-based index in frmNameTbl,
 * or 0 after printing an error when index <= 0.
 */
const char **x1_dataFrmNameGet(int index) {
    if (index <= 0) {
        printf(x1_ethNameDataFrmNameGetErrText, index);
        return 0;
    }
    return &frmNameTbl[index - 1].name;
}

static const char *ba[14] = {x1_ethNameStopText,           x1_ethNameSlowText,          x1_ethNamePoisonText,
                             x1_ethNameDexterityDownText,  x1_ethNameEvadeDownText,     x1_ethNamePhysAtkDownText,
                             x1_ethNamePhysDefDownText,    x1_ethNameAPHalfText,        x1_ethNameEtherBombText,
                             x1_ethNameReverseText,        x1_ethNameHPHalfText,        x1_ethNameAttackDisabledText,
                             x1_ethNameAttackDisabledText, x1_ethNameAttackDisabledText};

static const char *ma[11] = {x1_ethNameConfusionText,    x1_ethNameSleepText,        x1_ethNameLostText,
                             x1_ethNameEtherAtkDownText, x1_ethNameAttackPoisonText, x1_ethNameCurseText,
                             x1_ethNameEPHalfText,       x1_ethNameEtherPoisonText,  x1_ethNameEPOverconsumptionText,
                             x1_ethNameSTDoubleText,     x1_ethNameBlockBoostText};

static const char *bb[12] = {x1_ethNameAutoReviveText, x1_ethNameSTLockText,       x1_ethNamePhysAtkUpText,
                             x1_ethNamePhysDefUpText,  x1_ethNameFocusPhysAtkText, x1_ethNameFocusPhysDefText,
                             x1_ethNameSpeed25Text2,   x1_ethNameSpeed50Text,      x1_ethNameDexterityUpText,
                             x1_ethNameEvadeUpText,    x1_ethNameAPMAXText,        x1_ethNameSafetyText};

static const char *mb[8] = {x1_ethNameChivalryText, x1_ethNameMOMOGuardText,     x1_ethNameRecoveryX2Text,
                            x1_ethNameEPX2Text,     x1_ethNameFocusEtherAtkText, x1_ethNameFocusEtherDefText,
                            x1_ethNameVeilText,     x1_ethNameAntiVeilText};

static const char *aa1[13] = {x1_ethNameEngineStopText,    x1_ethNamePowerLossText,      x1_ethNameSlowText,
                              x1_ethNameArmorFailureText,  x1_ethNameDexterityDownText,  x1_ethNameEvadeDownText,
                              x1_ethNameEtherCrashText,    x1_ethNameWearText,           x1_ethNameAPHalfText,
                              x1_ethNameCRTCMarkText,      x1_ethNameAttackDisabledText, x1_ethNameAttackDisabledText,
                              x1_ethNameAttackDisabledText};

static const char *aa2[3] = {x1_ethNamePilotKOText, x1_ethNamePilotSleepText, x1_ethNamePilotConfusionText};

static const char *ab[4] = {x1_ethNameSpeed25Text2, x1_ethNameSpeed50Text, x1_ethNameAPMAXText, x1_ethNameEtherShieldText};

const char x1_ethNameSelfIncreaseSpeed50Format[24] = "Self\nIncrease Speed 50%";

const char x1_ethNameSpeedBoostText[16] = "Speed Boost";

const char x1_ethNameOneEnemy1xOnly80RiticalText[64] = "One Enemy/1x only\n80% Critical Hit rate against M enemies";

const char x1_ethNameRedMarkText[16] = "Red Mark";

const char x1_ethNameSelf1xOnlyHPEPRecoveryText[40] = "Self/1x only\nHP & EP recovery x2";

const char x1_ethNameChargeXText[16] = "Charge X";

const char x1_ethNameSelfFocusEtherAtkText[24] = "Self\nFocus Ether Atk";

const char x1_ethNameEtherShiftBText[16] = "Ether Shift B";

const char x1_ethNameSelfFocusEtherDefText[24] = "Self\nFocus Ether Def";

const char x1_ethNameEtherShiftAText[16] = "Ether Shift A";

const char x1_ethNameSelfHPRecoveryMidText[24] = "Self\nHP recovery/Mid";

const char x1_ethNameRechargeText[16] = "Recharge";

const char x1_ethNameSelfIncreaseStrDefWhenMOMOText[48] = "Self\nIncrease Str/Def when MOMO is behind";

const char x1_ethNameBodyguardText[16] = "Bodyguard";

const char x1_ethNameSelfFocusPhysDefText[24] = "Self\nFocus Phys Def";

const char x1_ethNameMyGuardText[16] = "My Guard";

const char x1_ethNameReserveText[8] = "Reserve";

const char x1_ethNameAllEnemies1xPerBattleSummonText[48] = "All enemies/1x per battle\nSummon Great Joe";

const char x1_ethNameBusterJoeText[16] = "Buster Joe";

const char x1_ethNameOneEnemy1xPerBattleSummonText[48] = "One enemy/1x per battle\nSummon Great Joe";

const char x1_ethNameMagnumJoeText[16] = "Magnum Joe";

const char x1_ethNameSpeedMachineText[16] = "Speed Machine";

const char x1_ethNameOneAllyBlockStatChangesSupportText[48] = "One ally\nBlock stat. changes & support effects";

const char x1_ethNameCoinLockText[16] = "Coin Lock";

const char x1_ethNameOneEnemyDisableBGEnemiesText[40] = "One enemy\nDisable B & G enemies' spells";

const char x1_ethNameMistyText[8] = "Misty";

const char x1_ethNameOneEnemyEvadeDownForBText[40] = "One enemy\nEvade down for B & G enemies";

const char x1_ethNameChainText[8] = "Chain";

const char x1_ethNameOneEnemyStealItemsText[24] = "One enemy\nSteal Items";

const char x1_ethNamePsychoPocketText[16] = "Psycho Pocket";

const char x1_ethNameSelf1xOnlyReviveWhenFemaleText[56] = "Self/1x only\nRevive when female character is behind";

const char x1_ethNameDandyismText[16] = "Dandyism";

const char x1_ethNameOneEnemyAllyIncreaseEtherEffectFormat[48] = "One enemy/ally\nIncrease Ether effect 25% ";

const char x1_ethNameEtherFlareText[16] = "Ether Flare";

const char x1_ethNameSelfIncreasePhysAtkText[24] = "Self\nIncrease Phys Atk";

const char x1_ethNamePsychoArmText[16] = "Psycho Arm";

const char x1_ethNameAllEnemies1xPerStarlightNonText[56] = "All enemies/1x per Starlight\nNon-elemental Ether Atk";

const char x1_ethNameStarBunnieText[16] = "Star Bunnie";

const char x1_ethNameOneEnemyOnlyDuringStarlightNonText[56] = "One enemy/Only during Starlight\nNon-elemental Ether Atk";

const char x1_ethNameStarBellText[16] = "Star Bell";

const char x1_ethNameSelf1xPerBattleUseStarlightText[56] = "Self/1x per battle\nUse starlight power to transform";

const char x1_ethNameStarlightText[16] = "Starlight";

const char x1_ethNameOneAlly1xPerStarWindText[40] = "One ally/1x per Star Wind\nMax AP";

const char x1_ethNameStarActionText[16] = "Star Action";

const char x1_ethNameAllAlliesOnlyDuringStarWindFormat[56] = "All allies/Only during Star Wind\nEther effect down 25%";

const char x1_ethNameStarVeilText[16] = "Star Veil";

const char x1_ethNameSelf1xPerBattleUseStarText[56] = "Self/1x per battle\nUse star wind power to transform";

const char x1_ethNameStarWindText[16] = "Star Wind";

const char x1_ethNameOneEnemyReduceMEnemyActionFormat[40] = "One enemy\nReduce M enemy action 50%";

const char x1_ethNameJunkBeamText[16] = "Junk Beam";

const char x1_ethNameOneAllyReviveHPRecoveryLowText[40] = "One ally\nRevive + HP recovery/Low";

const char x1_ethNameRefineText[8] = "Refine";

const char x1_ethNameSelfAHeavenlyGiftText[24] = "Self\nA heavenly gift";

const char x1_ethNamePrayerText[8] = "Prayer";

const char x1_ethNameOneEnemyPutMEnemyPilotsText[40] = "One enemy\nPut M enemy pilots to sleep";

const char x1_ethNameSheepBeamText[16] = "Sheep Beam";

const char x1_ethNameOneEnemyNonElementalEtherAtkText[40] = "One enemy\nNon-elemental Ether Atk";

const char x1_ethNameMiracleStarText[16] = "Miracle Star";

const char x1_ethNameOneEnemyAllyHPRecoveryMidText[32] = "One enemy/ally\nHP Recovery/Mid";

const char x1_ethNameLifeShotText[16] = "Life Shot";

const char x1_ethNameAllEnemiesAttackClearAllStText[48] = "All enemies\nAttack + clear all St changes";

const char x1_ethNameLightWingsText[16] = "Light & Wings";

const char x1_ethNameCText[8] = "C";

const char x1_ethNameAllEnemiesResetAttackWaitTimeText[40] = "All enemies\nReset attack & wait time";

const char x1_ethNameCataclysmText[16] = "Cataclysm";

const char x1_ethNameOneEnemyHPRecoveryDown1Text[40] = "One enemy\nHP recovery down (1/2)";

const char x1_ethNameSupremeJudgmentText[24] = "Supreme Judgment";

const char x1_ethNameAllAllies1xPerBattleReviveText[32] = "All allies/1x per battle\nRevive";

const char x1_ethNameBestAllyText[16] = "Best Ally";

const char x1_ethNameLText[8] = "L";

const char x1_ethNameOneEnemyLightningLightningEtherAtkText[40] = "One enemy/Lightning\nLightning Ether Atk";

const char x1_ethNameLightningWingsText[16] = "Lightning Wings";

const char x1_ethNameFText[8] = "F";

const char x1_ethNameOneEnemyFireFireEtherAtkText[32] = "One enemy/Fire\nFire Ether Atk";

const char x1_ethNameFlameWingsText[16] = "Flame Wings";

const char x1_ethNameAllAlliesClearAllStatusChangesText[40] = "All allies\nClear all status changes";

const char x1_ethNamePurifyingStormText[16] = "Purifying Storm";

const char x1_ethNameIText[8] = "I";

const char x1_ethNameOneEnemyIceIceEtherAtkText[32] = "One enemy/Ice\nIce Ether Atk";

const char x1_ethNameIceWingsText[16] = "Ice Wings";

const char x1_ethNameHText[8] = "H";

const char x1_ethNameAllAlliesHPRecoveryLowText[32] = "All allies\nHP recovery/Low";

const char x1_ethNameHealingDewText[16] = "Healing Dew";

const char x1_ethNamePText[8] = "P";

const char x1_ethNameOneEnemyAllyEtherEffectDownFormat[40] = "One enemy/ally\nEther effect down 25%";

const char x1_ethNameProtectiveWearText[16] = "Protective Wear";

const char x1_ethNameAllEnemiesLightningLightningEtherAtkText[48] = "All enemies/Lightning\nLightning Ether Atk";

const char x1_ethNameDexEtherLeText[16] = "Dex Ether Le";

const char x1_ethNameAllEnemiesFireFireEtherAtkText[32] = "All enemies/Fire\nFire Ether Atk";

const char x1_ethNameDexEtherFaText[16] = "Dex Ether Fa";

const char x1_ethNameAllEnemiesIceIceEtherAtkText[32] = "All enemies/Ice\nIce Ether Atk";

const char x1_ethNameDexEtherRaText[16] = "Dex Ether Ra";

const char x1_ethNameAllEnemiesBeam1xPerBattleText[56] = "All enemies/Beam/1x per battle\nSatellite beam weapon";

const char x1_ethNameSatelliteText[16] = "Satellite";

const char x1_ethNameSelfEtherAtkDamageAndCostText[40] = "Self\nEther Atk damage and cost x2";

const char x1_ethNameEtherLimitText[16] = "Ether Limit";

const char x1_ethNameOneEnemyOccasionallyInstantKOHPText[72] =
    "One enemy/Occasionally \"Instant KO\"\nHP/4 damage on B & G enemies";

const char x1_ethNameGateText[8] = "Gate";

const char x1_ethNameOneEnemyEtherDownForBText[40] = "One enemy\nEther down for B & G enemies";

const char x1_ethNameDownEtherText[16] = "Down Ether";

const char x1_ethNameOneEnemyPhysAtkDownForText[48] = "One enemy\nPhys Atk down for B & G enemies";

const char x1_ethNameDownForceText[16] = "Down Force";

const char x1_ethNameOneEnemyDexterityDownForBText[48] = "One enemy\nDexterity down for B & G enemies";

const char x1_ethNameDownDexText[16] = "Down Dex";

const char x1_ethNameSelfFocusPhysAtkText[24] = "Self\nFocus Phys Atk";

const char x1_ethNameModeA7Text[8] = "Mode A7";

const char x1_ethNameEText[8] = "E";

const char x1_ethNameAllEnemiesSlash1xPerBattleText[72] =
    "All enemies/Slash/1x per battle\nUltimate attack using combined form";

const char x1_ethNameErdeKaiserText[16] = "Erde Kaiser";

const char x1_ethNameDText[8] = "D";

const char x1_ethNameAllEnemiesHit1xPerBattleText[56] = "All enemies/Hit/1x per battle\nUltra heavy weight attack";

const char x1_ethNameDominionTankText[16] = "Dominion Tank";

const char x1_ethNameTText[8] = "T";

const char x1_ethNameAllEnemiesSlash1xPerBattleText2[56] = "All enemies/Slash/1x per battle\nGiant top attack";

const char x1_ethNameThroniBladeText[16] = "Throni Blade";

const char x1_ethNameAllEnemiesBeam1xPerBattleText2[56] = "All enemies/Beam/1x per battle\nSpread beam attack";

const char x1_ethNameSeraphimBirdText[16] = "Seraphim Bird";

const char x1_ethNameOneEnemyOccasionallyInstantKOStealText[48] = "One enemy/Occasionally \"Instant KO\"\nSteal items";

const char x1_ethNameQueenSKissText[16] = "Queen's Kiss";

const char x1_ethNameQText[8] = "Q";

const char x1_ethNameOneAllyIncreaseSpeed25Format[32] = "One ally\nIncrease speed 25%";

const char x1_ethNameQuickText[8] = "Quick";

const char x1_ethNameSText[8] = "S";

const char x1_ethName1xPerAllySurviveWith1Text[32] = "1x per ally\nSurvive with 1 HP";

const char x1_ethNameSafetyLevelText[16] = "Safety Level";

const char x1_ethNameOneAllyReviveHPRecoveryMidText[40] = "One ally\nRevive & HP recovery/Mid";

const char x1_ethNameRevertText[8] = "Revert";

const char x1_ethNameOneEnemyAllyHPRecoveryMaxText[32] = "One enemy/ally\nHP recovery/Max";

const char x1_ethNameMedicaRestText[16] = "Medica Rest";

const char x1_ethNameJText[8] = "J";

const char x1_ethNameOneEnemyDexterityDownForMText[40] = "One enemy\nDexterity down for M enemies";

const char x1_ethNameJammingText[8] = "Jamming";

const char x1_ethNameBText[8] = "B";

const char x1_ethNameOneAllyIncreaseBoostBy1Text[32] = "One ally\nIncrease Boost by 1";

const char x1_ethNameBoost1Text[8] = "Boost 1";

const char x1_ethNameRText[8] = "R";

const char x1_ethNameOneAllyClearAllStatusChangesText[40] = "One ally\nClear all status changes";

const char x1_ethNameRefreshText[8] = "Refresh";

const char x1_ethNameAllAlliesHPRecoveryMidText[32] = "All allies\nHP recovery/Mid";

const char x1_ethNameMedicaAllText[16] = "Medica All";

const char x1_ethNameGText[8] = "G";

const char x1_ethNameAllyEscapeFromBattleText[24] = "Ally\nEscape from battle";

const char x1_ethNameGoodbyeText[8] = "Goodbye";

const char x1_ethNameAText[8] = "A";

const char x1_ethNameOneEnemyAnalyzeItemsAndHPText[32] = "One enemy\nAnalyze items and HP";

const char x1_ethNameAnalyzeText[8] = "Analyze";

const char x1_ethNameMText[8] = "M";

const char x1_ethNameOneEnemyAllyHPRecoveryLowText[32] = "One enemy/ally\nHP recovery/Low";

const char x1_ethNameMedicaText[8] = "Medica";

const char x1_ethNameDiamondText[8] = "Diamond";

const char x1_ethNameEmeraldText[8] = "Emerald";

const char x1_ethNameRubyText[8] = "Ruby";

const char x1_ethNameSapphireText[16] = "Sapphire";

const char x1_ethNameGarnetText[8] = "Garnet";

const char x1_ethNameJunkedCircuitBText[24] = "Junked Circuit B";

const char x1_ethNamePreciousStoneText[16] = "Precious Stone";

const char x1_ethNameKText[8] = "K";

const char x1_ethNameKoboldBladeText[16] = "Kobold Blade";

const char x1_ethNameUText[8] = "U";

const char x1_ethNameUnicornHornText[16] = "Unicorn Horn";

const char x1_ethNameOneAllySPts100Text[24] = "One ally\nS.Pts +100";

const char x1_ethNameSkillUpgradeZText[16] = "Skill Upgrade Z";

const char x1_ethNameOneAllySPts50Text[24] = "One ally\nS.Pts +50";

const char x1_ethNameSkillUpgradeSText[16] = "Skill Upgrade S";

const char x1_ethNameOneAllySPts10Text[24] = "One ally\nS.Pts +10";

const char x1_ethNameSkillUpgradeAText[16] = "Skill Upgrade A";

const char x1_ethNameOneAllyEPts100Text[24] = "One ally\nE.Pts +100";

const char x1_ethNameEtherUpgradeZText[16] = "Ether Upgrade Z";

const char x1_ethNameOneAllyEPts50Text[24] = "One ally\nE.Pts +50";

const char x1_ethNameEtherUpgradeSText[16] = "Ether Upgrade S";

const char x1_ethNameOneAllyEPts10Text[24] = "One ally\nE.Pts +10";

const char x1_ethNameEtherUpgradeAText[16] = "Ether Upgrade A";

const char x1_ethNameOneAllyTPts100Text[24] = "One ally\nT.Pts +100";

const char x1_ethNameTechUpgradeZText[16] = "Tech Upgrade Z";

const char x1_ethNameOneAllyTPts50Text[24] = "One ally\nT.Pts +50";

const char x1_ethNameTechUpgradeSText[16] = "Tech Upgrade S";

const char x1_ethNameOneAllyTPts10Text[24] = "One ally\nT.Pts +10";

const char x1_ethNameTechUpgradeAText[16] = "Tech Upgrade A";

const char x1_ethNameOneAllySkillLevel1Text[24] = "One ally\nSkill level +1";

const char x1_ethNameSkillUpgradeText[16] = "Skill Upgrade";

const char x1_ethNameJunkedCircuitAText[24] = "Junked Circuit A";

const char x1_ethNameBarterItemText[16] = "Barter item";

const char x1_ethNameScrapIronText[16] = "Scrap Iron";

const char x1_ethNameAGWSFHPRecoveryText[40] = "A.G.W.S.\nFHP recovery/50% recovery";

const char x1_ethNameFrameRepairZText[16] = "Frame Repair Z";

const char x1_ethNameAGWSFHPRecoveryText2[40] = "A.G.W.S.\nFHP recovery/25% recovery";

const char x1_ethNameFrameRepairAText[16] = "Frame Repair A";

const char x1_ethNameAllAlliesSavePointsOnlyHPText[56] = "All allies/Save Points only\nHP & EP full recovery";

const char x1_ethNameBioSphereText[16] = "Bio Sphere";

const char x1_ethNameAntiVeilText[16] = "Anti-Veil";

const char x1_ethNameVText[8] = "V";

const char x1_ethNameOneEnemyAllyWPressAtFormat[64] = "One enemy/ally/W (Press \242\244 at AP6) \nEther effects down 25%";

const char x1_ethNameVeilText[8] = "Veil";

const char x1_ethNameOneAllyWPressAtAP6Format[56] = "One ally/W (Press \242\244 at AP6) \nIncreases speed 50%";

const char x1_ethNameSpeedStimDXText[16] = "Speed Stim DX";

const char x1_ethNameOneAllyWPressAtAP6Text[56] = "One ally/W (Press \242\244 at AP6) \nIncreases Phys Def";

const char x1_ethNameDefenseShieldText[16] = "Defense Shield";

const char x1_ethNameOneAllyIncreasesSpeed50Format[32] = "One ally\nIncreases speed 50%";

const char x1_ethNameSpeedStimSXText[16] = "Speed Stim SX";

const char x1_ethNameOneAllyWPressAtAP6Format2[56] = "One ally/W (Press \242\244 at AP6) \nIncreases speed 25%";

const char x1_ethNameSpeedStimText[16] = "Speed Stim";

const char x1_ethNameOneAllyHP1Text[16] = "One ally\nHP=1";

const char x1_ethNameHemlockText[8] = "Hemlock";

const char x1_ethNameOneAllyWPressAtAP6Format3[56] = "One ally/W (Press \242\244 at AP6) \nIncreases Phys Atk 50%";

const char x1_ethNameStimDXText[8] = "Stim DX";

const char x1_ethNameOneAllyWPressAtAP6Format4[56] = "One ally/W (Press \242\244 at AP6) \nIncreases Phys Atk 25%";

const char x1_ethNameStimText[8] = "Stim";

const char x1_ethNameOneAllyEscapeFromBattleText[32] = "One ally\nEscape from battle";

const char x1_ethNameEscapePackText[16] = "Escape Pack";

const char x1_ethNameOneAllyBoost1Text[24] = "One ally\nBoost+1";

const char x1_ethNameBoosterPackText[16] = "Booster Pack";

const char x1_ethNameNText[8] = "N";

const char x1_ethNameOneAllyWPressAtAP6Text2[56] = "One ally/W (Press \242\244 at AP6) \nPsych Status Clear";

const char x1_ethNameNeuroStimText[16] = "Neuro Stim";

const char x1_ethNameOneAllyWPressAtAP6Text3[48] = "One ally/W (Press \242\244 at AP6) \nPhys Status Clear";

const char x1_ethNameAntidoteText[16] = "Antidote";

const char x1_ethNameOneAllyWPressAtAP6Text4[48] = "One ally/W (Press \242\244 at AP6) \nAll Status Clear";

const char x1_ethNameCureAllText[16] = "Cure-All";

const char x1_ethNameOneAllyWPressAtAP6Text5[72] =
    "One ally/W (Press \242\244 at AP6) \nRevives a KO'd ally & HP recovery/Max";

const char x1_ethNameReviveDXText[16] = "Revive DX";

const char x1_ethNameOneAllyWPressAtAP6Text6[72] =
    "One ally/W (Press \242\244 at AP6) \nRevives a KO'd ally & HP recovery/Low";

const char x1_ethNameReviveText[8] = "Revive";

const char x1_ethNameOneAllyWPressAtAP6Text7[56] = "One ally/W (Press \242\244 at AP6) \nHP & EP recovery/Max";

const char x1_ethNameRejuvenatorText[16] = "Rejuvenator";

const char x1_ethNameOneAllyWPressAtAP6Text8[48] = "One ally/W (Press \242\244 at AP6) \nEP recovery/Max";

const char x1_ethNameEtherPackMAXText[16] = "Ether Pack MAX";

const char x1_ethNameOneAllyWPressAtAP6Text9[48] = "One ally/W (Press \242\244 at AP6) \nEP recovery/High";

const char x1_ethNameEtherPackDXText[16] = "Ether Pack DX";

const char x1_ethNameOneAllyWPressAtAP6Text10[48] = "One ally/W (Press \242\244 at AP6) \nEP recovery/Mid";

const char x1_ethNameEtherPackSText[16] = "Ether Pack S";

const char x1_ethNameOneAllyWPressAtAP6Text11[48] = "One ally/W (Press \242\244 at AP6) \nEP recovery/Low";

const char x1_ethNameEtherPackText[16] = "Ether Pack";

const char x1_ethNameOneEnemyAllyWPressAtText[56] = "One enemy/ally/W (Press \242\244 at AP6) \nHP recovery/Max";

const char x1_ethNameMedKitMAXText[16] = "Med Kit MAX";

const char x1_ethNameOneEnemyAllyWPressAtText2[56] = "One enemy/ally/W (Press \242\244 at AP6) \nHP recovery/High";

const char x1_ethNameMedKitDXText[16] = "Med Kit DX";

const char x1_ethNameOneEnemyAllyWPressAtText3[56] = "One enemy/ally/W (Press \242\244 at AP6) \nHP recovery/Mid";

const char x1_ethNameMedKitSText[16] = "Med Kit S";

const char x1_ethNameOneEnemyAllyWPressAtText4[56] = "One enemy/ally/W (Press \242\244 at AP6) \nHP recovery/Low";

const char x1_ethNameMedKitText[8] = "Med Kit";

const char x1_ethNamePreventsStopText[16] = "Prevents \"Stop\"";

const char x1_ethNameStopGuardText[16] = "Stop Guard";

const char x1_ethNamePreventsConfusionText[24] = "Prevents \"Confusion\"";

const char x1_ethNameConfusionGuardText[16] = "Confusion Guard";

const char x1_ethNameDisplaysEnemyHPInformationText[32] = "Displays enemy HP information";

const char x1_ethNameSearchEyesText[16] = "Search Eyes";

const char x1_ethNameAutoBoostWhenAttackedCounter10Text[56] = "Auto-Boost when attacked \n\"Counter+10\" skill necessary";

const char x1_ethNameCBOnText[8] = "CB On";

const char x1_ethNameIncreasesEtherDefAsAlliesAreText[40] = "Increases Ether Def as allies are KO'd";

const char x1_ethNameLonelyEDUPText[16] = "Lonely EDUP";

const char x1_ethNameIncreasesPhysDefAsAlliesAreText[40] = "Increases Phys Def as allies are KO'd";

const char x1_ethNameLonelyPDUPText[16] = "Lonely PDUP";

const char x1_ethNameEtherDef42xEffectWhenText[56] = "Ether Def +4\n2x effect when combined with an accessory";

const char x1_ethNameEDEF4Text[8] = "EDEF+4";

const char x1_ethNamePhysDef42xEffectWhenText[56] = "Phys Def +4\n2x effect when combined with an accessory";

const char x1_ethNamePDEF4Text[8] = "PDEF+4";

const char x1_ethNameReducesSlshPrceTypeDamage20Format[80] =
    "Reduces Slsh/Prce-type damage 20%\n2x effect when combined with an accessory";

const char x1_ethNameSword20Text[16] = "Sword-20";

const char x1_ethNameReducesBTypeDamage202xFormat[72] =
    "Reduces B-type damage 20%\n2x effect when combined with an accessory";

const char x1_ethNameBeam20Text[8] = "Beam-20";

const char x1_ethNameReducesITypeDamage202xFormat[72] =
    "Reduces I-type damage 20%\n2x effect when combined with an accessory";

const char x1_ethNameIce20Text[8] = "Ice-20";

const char x1_ethNameReducesLTypeDamage202xFormat[72] =
    "Reduces L-type damage 20%\n2x effect when combined with an accessory";

const char x1_ethNameLightning20Text[16] = "Lightning-20";

const char x1_ethNameReducesFTypeDamage202xFormat[72] =
    "Reduces F-type damage 20%\n2x effect when combined with an accessory";

const char x1_ethNameFire20Text[8] = "Fire-20";

const char x1_ethNameBoost1AtStartOfBattleText[32] = "Boost +1 at start of battle";

const char x1_ethNameBattleBC1Text[16] = "Battle BC+1";

const char x1_ethNameStrIncreasesAsHPDecreasesText[32] = "Str increases as HP decreases";

const char x1_ethNameHPStrongText[16] = "HP Strong";

const char x1_ethNameIncreaseSPtsEarned252xFormat[72] =
    "Increase S.Pts earned 25%\n2x effect when combined with an accessory";

const char x1_ethNameSkillP25Text[16] = "Skill P+25";

const char x1_ethNameIncreasesEPtsEarned252xFormat[72] =
    "Increases E.Pts earned 25%\n2x effect when combined with an accessory";

const char x1_ethNameEtherP25Text[16] = "Ether P+25";

const char x1_ethNameIncreasesTPtsEarned252xFormat[72] =
    "Increases T.Pts earned 25%\n2x effect when combined with an accessory";

const char x1_ethNameTechP25Text[16] = "Tech P+25";

const char x1_ethNameIncreasesExperiencePoints252xEffectFormat[80] =
    "Increases experience points 25%\n2x effect when combined with an accessory";

const char x1_ethNameExperienceP25Text[16] = "Experience P+25";

const char x1_ethNameHISlotTechAttackIncreasesInText[56] = "HI Slot Tech Attack increases in Critical Hit rate";

const char x1_ethNameTechAttackACText[16] = "Tech Attack AC";

const char x1_ethNameHISlotTechAttackEP0Text[32] = "HI Slot Tech Attack EP=0";

const char x1_ethNameTechAttackAEText[16] = "Tech Attack AE";

const char x1_ethNameWText[8] = "W";

const char x1_ethName2xTechAttackPossibleText[40] =
    "\242\242\241\373\241\373, \242\244\241\373\241\373 2x Tech Attack possible";

const char x1_ethNameWSpecialText[16] = "W Special";

const char x1_ethNameFluctuatingDamageDependingOnHPText[40] = "Fluctuating damage depending on HP";

const char x1_ethNameDamageUDText[16] = "Damage UD";

const char x1_ethNameEachTurnAP1CharacterOnlyText[40] = "Each turn AP +1\n (Character only) ";

const char x1_ethNameAP1Text[8] = "AP+1";

const char x1_ethNameIncreasesRareItemAcquisitionRate30Format[88] =
    "Increases rare item acquisition rate 30%\n2x effect when combined with an accessory";

const char x1_ethNameRare30Text[8] = "Rare+30";

const char x1_ethNameIncreasesRareItemAcquisitionRate10Format[88] =
    "Increases rare item acquisition rate 10%\n2x effect when combined with an accessory";

const char x1_ethNameRare10Text[8] = "Rare+10";

const char x1_ethNameIncreasesMaxEP152xEffectFormat[64] =
    "Increases Max EP 15%\n2x effect when combined with an accessory";

const char x1_ethNameEPMAX15Text[16] = "EPMAX+15";

const char x1_ethNameIncreasesMaxHP152xEffectFormat[64] =
    "Increases Max HP 15%\n2x effect when combined with an accessory";

const char x1_ethNameHPMAX15Text[16] = "HPMAX+15";

const char x1_ethNameReducesDamage102xEffectWhenFormat[64] =
    "Reduces damage 10%\n2x effect when combined with an accessory";

const char x1_ethNameDamage10Text[16] = "Damage-10";

const char x1_ethNameIncreasesCounterRate102xEffectFormat[72] =
    "Increases counter rate 10%\n2x effect when combined with an accessory";

const char x1_ethNameCounter10Text[16] = "Counter+10";

const char x1_ethNameIncreasesCriticalHitRate52xFormat[80] =
    "Increases Critical Hit rate 5%\n2x effect when combined with an accessory";

const char x1_ethNameCRTC5Text[8] = "CRTC+5";

const char x1_ethNameAgility12xEffectWhenCombinedText[56] = "Agility +1\n2x effect when combined with an accessory";

const char x1_ethNameAGL1Text[8] = "AGL+1";

const char x1_ethNameEtherDef22xEffectWhenText[56] = "Ether Def +2\n2x effect when combined with an accessory";

const char x1_ethNameEDEF2Text[8] = "EDEF+2";

const char x1_ethNameEtherAtk22xEffectWhenText[56] = "Ether Atk +2\n2x effect when combined with an accessory";

const char x1_ethNameEATK2Text[8] = "EATK+2";

const char x1_ethNameEvade22xEffectWhenCombinedText[56] = "Evade +2\n2x effect when combined with an accessory";

const char x1_ethNameEVA2Text[8] = "EVA+2";

const char x1_ethNameDexterity22xEffectWhenCombinedText[56] = "Dexterity +2\n2x effect when combined with an accessory";

const char x1_ethNameDEX2Text[8] = "DEX+2";

const char x1_ethNamePhysDef22xEffectWhenText[56] = "Phys Def +2\n2x effect when combined with an accessory";

const char x1_ethNamePDEF2Text[8] = "PDEF+2";

const char x1_ethNamePhysAtk22xEffectWhenText[56] = "Phys Atk +2\n2x effect when combined with an accessory";

const char x1_ethNamePATK2Text[8] = "PATK+2";

const char x1_ethNameAntiVeilSupportEffectText[32] = "\"Anti-Veil\" support effect";

const char x1_ethNameEtherPowerUText[16] = "Ether Power U";

const char x1_ethNameVeilSupportEffectText[24] = "\"Veil\" support effect";

const char x1_ethNameEtherPowerDText[16] = "Ether Power D";

const char x1_ethNameRecoveryAmountX2Text[24] = "Recovery amount x2";

const char x1_ethNameRecoveryDoubleText[16] = "Recovery Double";

const char x1_ethNameStatusEffectTimeX2Text[24] = "Status effect time x2";

const char x1_ethNameSTDoubleText[16] = "ST Double";

const char x1_ethNameEPConsumption12Text[24] = "EP consumption 1/2";

const char x1_ethNameEPHalfText[8] = "EP Half";

const char x1_ethNameIncreasesSpeed252xEffectWhenFormat[64] =
    "Increases speed 25%\n2x effect when combined with an accessory";

const char x1_ethNameSpeed25Text[16] = "Speed +25";

const char x1_ethNamePreventsEPDamageText[24] = "Prevents EP damage";

const char x1_ethNameEPGuardText[16] = "EP Guard";

const char x1_ethNamePreventsAllStatusAbnormalitiesSupportEffectsText[56] =
    "Prevents all status abnormalities & support effects";

const char x1_ethNameAllGuardText[16] = "All Guard";

const char x1_ethNamePreventsAttackDisableText[32] = "Prevents \"Attack Disable\"";

const char x1_ethNameSpecialGuardText[16] = "Special Guard";

const char x1_ethNamePreventsInstantKOText[24] = "Prevents \"Instant KO\"";

const char x1_ethNameKOGuardText[16] = "KO Guard";

const char x1_ethNamePreventsPoisonText[24] = "Prevents \"Poison\"";

const char x1_ethNamePoisonGuardText[16] = "Poison Guard";

const char x1_ethNamePreventsSlowText[16] = "Prevents \"Slow\"";

const char x1_ethNameSlowGuardText[16] = "Slow Guard";

const char x1_ethNamePreventsAPHalfText[24] = "Prevents \"AP Half\"";

const char x1_ethNameAPGuardText[16] = "AP Guard";

const char x1_ethNamePreventsEtherAtkDownText[32] = "Prevents \"Ether Atk Down\"";

const char x1_ethNameEATKGuardText[16] = "EATK Guard";

const char x1_ethNamePreventsLostText[16] = "Prevents \"Lost\"";

const char x1_ethNameLostGuardText[16] = "Lost Guard";

const char x1_ethNamePreventsSleepText[24] = "Prevents \"Sleep\"";

const char x1_ethNameSleepGuardText[16] = "Sleep Guard";

const char x1_ethNamePreventsPhysDefDownText[32] = "Prevents \"Phys Def Down\"";

const char x1_ethNamePDEFGuardText[16] = "PDEF Guard";

const char x1_ethNamePreventsPhysAtkDownText[32] = "Prevents \"Phys Atk Down\"";

const char x1_ethNamePATKGuardText[16] = "PATK Guard";

const char x1_ethNamePreventsEvadeDownText[24] = "Prevents \"Evade Down\"";

const char x1_ethNameEVAGuardText[16] = "EVA Guard";

const char x1_ethNamePreventsDexterityDownText[32] = "Prevents \"Dexterity Down\"";

const char x1_ethNameDEXGuardText[16] = "DEX Guard";

const char x1_ethNamePreventsEPOverconsumptionText[32] = "Prevents \"EP Overconsumption\"";

const char x1_ethNameEPDoubleGuardText[16] = "EP Double Guard";

const char x1_ethNamePreventsBindText[16] = "Prevents \"Bind\"";

const char x1_ethNameBindGuardText[16] = "Bind Guard";

const char x1_ethNamePreventsAttackPoisonText[32] = "Prevents \"Attack Poison\"";

const char x1_ethNameAPoisonGuardText[16] = "A-Poison Guard";

const char x1_ethNamePreventsCriticalHitText[24] = "Prevents \"Critical Hit\"";

const char x1_ethNameCRTCGuardText[16] = "CRTC Guard";

const char x1_ethNameReducesBTypeDamage25Format[32] = "Reduces B-type damage 25%";

const char x1_ethNameAntiBeamArmorText[16] = "Anti-Beam Armor";

const char x1_ethNameReducesLTypeDamage25Format[32] = "Reduces L-type damage 25%";

const char x1_ethNameAntiLightningArmorText[24] = "Anti-Lightning Armor";

const char x1_ethNameReducesITypeDamage25Format[32] = "Reduces I-type damage 25%";

const char x1_ethNameAntiIceArmorText[16] = "Anti-Ice Armor";

const char x1_ethNameReducesFTypeDamage25Format[32] = "Reduces F-type damage 25%";

const char x1_ethNameAntiFireArmorText[16] = "Anti-Fire Armor";

const char x1_ethNameEtherDef6Text[16] = "Ether Def +6";

const char x1_ethNameEFCircuitCText[16] = "EF Circuit C";

const char x1_ethNameEFCircuitBText[16] = "EF Circuit B";

const char x1_ethNameEFCircuitAText[16] = "EF Circuit A";

const char x1_ethNameArmor6Text[16] = "Armor +6";

const char x1_ethNameAuxiliaryArmorCText[24] = "Auxiliary Armor C";

const char x1_ethNameArmor4Text[16] = "Armor +4";

const char x1_ethNameAuxiliaryArmorBText[24] = "Auxiliary Armor B";

const char x1_ethNameArmor2Text[16] = "Armor +2";

const char x1_ethNameAuxiliaryArmorAText[24] = "Auxiliary Armor A";

const char x1_ethNameRecovers10FMaxFHPWhenText[40] = "Recovers 10% of Max FHP when guarding";

const char x1_ethNameGuardRecoveryText[16] = "Guard Recovery";

const char x1_ethNameClearsStatusAbnormalitiesWhenGuardingText[48] = "Clears status abnormalities when guarding";

const char x1_ethNameGuardCleanerText[16] = "Guard Cleaner";

const char x1_ethNameTunedCircuitText[16] = "Tuned Circuit";

const char x1_ethNamePreventsPilotConfusionSleepText[40] = "Prevents \"Pilot Confusion & Sleep\"";

const char x1_ethNameCockpitGuardText[16] = "Cockpit Guard";

const char x1_ethNameWCircuitShieldText[24] = "W Circuit Shield";

const char x1_ethNameAPShieldText[16] = "AP Shield";

const char x1_ethNamePreventsWearText[16] = "Prevents \"Wear\"";

const char x1_ethNameMChipGuardText[16] = "M Chip Guard";

const char x1_ethNamePreventsEtherCrashText[24] = "Prevents \"Ether Crash\"";

const char x1_ethNameECircuitShieldText[24] = "E Circuit Shield";

const char x1_ethNameGearShieldText[16] = "Gear Shield";

const char x1_ethNamePreventsEngineStopText[24] = "Prevents \"Engine Stop\"";

const char x1_ethNameEngineShieldText[16] = "Engine Shield";

const char x1_ethNamePreventsPowerLossText[24] = "Prevents \"Power Loss\"";

const char x1_ethNamePowerShieldText[16] = "Power Shield";

const char x1_ethNamePreventsDexterityDownEvadeDownText[40] = "Prevents \"Dexterity Down\" \"Evade Down\"";

const char x1_ethNameScopeShieldText[16] = "Scope Shield";

const char x1_ethNamePreventsArmorFailureText[32] = "Prevents \"Armor Failure\"";

const char x1_ethNameArmorProtectUnitText[24] = "Armor Protect Unit";

const char x1_ethNameEnablesUseOfBoostText[24] = "Enables use of Boost";

const char x1_ethNameBMAXCircuitText[16] = "B-MAX Circuit";

const char x1_ethNameIncreasesSpeed50Format[24] = "Increases speed 50%";

const char x1_ethNameFastCircuit50Text[16] = "Fast Circuit 50";

const char x1_ethNameFastCircuit25Text[16] = "Fast Circuit 25";

const char x1_ethNameBoostPackText[16] = "Boost Pack";

const char x1_ethNameAutoBoostWhenAttackedCounter10Text2[56] = "Auto-Boost when attacked\n\"Counter+10\" skill necessary";

const char x1_ethNameRevengePowerText[16] = "Revenge Power";

const char x1_ethNameFieldRingText[16] = "Field Ring";

const char x1_ethNameBladeSoulText[16] = "Blade Soul";

const char x1_ethNameScopeText[8] = "Scope";

const char x1_ethNameEtherDef4Text[16] = "Ether Def +4";

const char x1_ethNameOrangeRingSText[16] = "Orange Ring S";

const char x1_ethNameEtherAtk4Text[16] = "Ether Atk +4";

const char x1_ethNamePurpleRingSText[16] = "Purple Ring S";

const char x1_ethNameEvade4Text[16] = "Evade +4";

const char x1_ethNameCobaltRingSText[16] = "Cobalt Ring S";

const char x1_ethNameDexterity4Text[16] = "Dexterity +4";

const char x1_ethNameBlueRingSText[16] = "Blue Ring S";

const char x1_ethNamePhysDef4Text[16] = "Phys Def +4";

const char x1_ethNameGreenRingSText[16] = "Green Ring S";

const char x1_ethNamePhysAtk4Text[16] = "Phys Atk +4";

const char x1_ethNameRedRingSText[16] = "Red Ring S";

const char x1_ethNameAntiVeilSupportEffectText2[32] = " \"Anti-Veil\" support effect";

const char x1_ethNameRedTopazText[16] = "Red Topaz";

const char x1_ethNameBlueTopazText[16] = "Blue Topaz";

const char x1_ethNameIncreasesStrAsHPDecreasesText[32] = "Increases Str as HP decreases";

const char x1_ethNameBravesoulText[16] = "Bravesoul";

const char x1_ethNameIncreasesExperiencePoints25Format[32] = "Increases experience points 25%";

const char x1_ethNameMasterSPendantText[24] = "Master's Pendant";

const char x1_ethNameLifeStoneText[16] = "Life Stone";

const char x1_ethNameGeminiClockText[16] = "Gemini Clock";

const char x1_ethNameAngelRingText[16] = "Angel Ring";

const char x1_ethNameIncreasesHISlotTechAttackCriticalText[48] = "Increases HI Slot Tech Attack Critical Hit rate";

const char x1_ethNameBattleMaskText[16] = "Battle Mask";

const char x1_ethNameDoubleBusterText[16] = "Double Buster";

const char x1_ethNameIncreasesSpeed25Format[24] = "Increases speed 25%";

const char x1_ethNameSpeedShoesText[16] = "Speed Shoes";

const char x1_ethNameGoldenDiceText[16] = "Golden Dice";

const char x1_ethNameEachTurnAP1CharactersOnlyText[40] = "Each turn AP +1\n(characters only) ";

const char x1_ethNameCommanderSCrestText[24] = "Commander's Crest";

const char x1_ethNameIncreasesRareItemAcquisitionRate30Format2[48] = "Increases rare item acquisition rate 30%";

const char x1_ethNameCatBurglarGlovesText[24] = "Cat Burglar Gloves";

const char x1_ethNameIncreasesRareItemAcquisitionRate10Format2[48] = "Increases rare item acquisition rate 10%";

const char x1_ethNameThiefRingText[16] = "Thief Ring";

const char x1_ethNameIncreasesMaxEP15Format[24] = "Increases Max EP 15%";

const char x1_ethNameSilverCrownText[16] = "Silver Crown";

const char x1_ethNameYText[8] = "Y";

const char x1_ethNameIncreasesMaxHP15Format[24] = "Increases Max HP 15%";

const char x1_ethNameYamatoBeltText[16] = "Yamato Belt";

const char x1_ethNameDamageDown10Format[16] = "Damage down 10%";

const char x1_ethNameCrossText[8] = "Cross";

const char x1_ethNameIncreasesCounterRate1012Format[64] = "Increases counter rate 10%\n1/2 BG accumulation during counter";

const char x1_ethNameSamuraiHeartText[16] = "Samurai Heart";

const char x1_ethNameIncreasesCriticalHitRate5Format[32] = "Increases Critical Hit rate 5%";

const char x1_ethNameHunterGoggleText[16] = "Hunter Goggle";

const char x1_ethNameAgility1Text[16] = "Agility +1";

const char x1_ethNameWhiteRingText[16] = "White Ring";

const char x1_ethNameOText[8] = "O";

const char x1_ethNameEtherDef2Text[16] = "Ether Def +2";

const char x1_ethNameOrangeRingText[16] = "Orange Ring";

const char x1_ethNameEtherAtk2Text[16] = "Ether Atk +2";

const char x1_ethNamePurpleRingText[16] = "Purple Ring";

const char x1_ethNameEvade2Text[16] = "Evade +2";

const char x1_ethNameKoboldRingText[16] = "Kobold Ring";

const char x1_ethNameDexterity2Text[16] = "Dexterity +2";

const char x1_ethNameBlueRingText[16] = "Blue Ring";

const char x1_ethNamePhysDef2Text[16] = "Phys Def +2";

const char x1_ethNameGreenRingText[16] = "Green Ring";

const char x1_ethNamePhysAtk2Text[16] = "Phys Atk +2";

const char x1_ethNameRedRingText[16] = "Red Ring";

const char x1_ethNameChakraShieldText[16] = "Chakra Shield";

const char x1_ethNamePreventsAttackDisableText2[32] = "Prevents \"Attack Disable\" ";

const char x1_ethNameSoldierSHonorText[16] = "Soldier's Honor";

const char x1_ethNamePreventsInstantKOText2[24] = "Prevents \"Instant KO\" ";

const char x1_ethNameDefibrillatorVestText[24] = "Defibrillator Vest";

const char x1_ethNamePreventsPoisonText2[24] = "Prevents \"Poison\" ";

const char x1_ethNameSnakeHunterText[16] = "Snake Hunter";

const char x1_ethNamePreventsSlowText2[24] = "Prevents \"Slow\" ";

const char x1_ethNameClockShieldText[16] = "Clock Shield";

const char x1_ethNamePreventsAPHalfText2[24] = "Prevents \"AP Half\" ";

const char x1_ethNameJadeMaskText[16] = "Jade Mask";

const char x1_ethNamePreventsEtherAtkDownText2[32] = "Prevents \"Ether Atk Down\" ";

const char x1_ethNameSpiritPendantText[16] = "Spirit Pendant";

const char x1_ethNamePreventsPhysDefDownText2[32] = "Prevents \"Phys Def Down\" ";

const char x1_ethNameGuardPendantText[16] = "Guard Pendant";

const char x1_ethNamePreventsPhysAtkDownText2[32] = "Prevents \"Phys Atk Down\" ";

const char x1_ethNamePowerBraceText[16] = "Power Brace";

const char x1_ethNamePreventsEvadeDownText2[24] = "Prevents \"Evade Down\" ";

const char x1_ethNameHyperShoesText[16] = "Hyper Shoes";

const char x1_ethNamePreventsDexterityDownText2[32] = "Prevents \"Dexterity Down\" ";

const char x1_ethNameSniperGogglesText[16] = "Sniper Goggles";

const char x1_ethNamePreventsEPOverconsumptionText2[32] = "Prevents \"EP Overconsumption\" ";

const char x1_ethNameRuneCrystalText[16] = "Rune Crystal";

const char x1_ethNamePreventsCurseText[24] = "Prevents \"Curse\" ";

const char x1_ethNameWoodenIdolText[16] = "Wooden Idol";

const char x1_ethNameVenomBlockText[16] = "Venom Block";

const char x1_ethNamePreventsCriticalHitsText[32] = "Prevents \"Critical Hits\"";

const char x1_ethNameTraumaPlateText[16] = "Trauma Plate";

const char x1_ethNameAuxiliaryArmorForArmsPhysDefText[40] = "Auxiliary armor for arms\nPhys Def +2";

const char x1_ethNameProtectorText[16] = "Protector";

const char x1_ethNameIncreasesEPtsEarned25PhysFormat[40] = "Increases E.Pts earned 25%\nPhys Def +4";

const char x1_ethNameStarHatText[16] = "Star Hat";

const char x1_ethNamePreventsLostPhysDef4Text[32] = "Prevents \"Lost\" \nPhys Def +4";

const char x1_ethNameMagicalHatText[16] = "Magical Hat";

const char x1_ethNamePreventsSleepPhysDef4Text[32] = "Prevents \"Sleep\"\nPhys Def +4";

const char x1_ethNameNightwalkerText[16] = "Nightwalker";

const char x1_ethNameHatReserveText[16] = "Hat Reserve";

const char x1_ethNameMatchesTechtronClothesOutfitPhysDefText[48] = "Matches Techtron Clothes outfit\nPhys Def +8";

const char x1_ethNameTechtronHelmetText[16] = "Techtron Helmet";

const char x1_ethNameMatchesRubySuitOutfitPhysDefText[40] = "Matches Ruby Suit outfit\nPhys Def +6";

const char x1_ethNameRubyHelmetText[16] = "Ruby Helmet";

const char x1_ethNameSpaceUseHelmetPhysDef4Text[32] = "Space-use helmet\nPhys Def +4";

const char x1_ethNameSpaceHelmetText[16] = "Space Helmet";

const char x1_ethNameMatchesSurvivalWearOutfitPhysDefText[48] = "Matches Survival Wear outfit\nPhys Def +2";

const char x1_ethNameCowboyHatText[16] = "Cowboy Hat";

const char x1_ethNameMatchesMetalWearOutfitPhysDefText[40] = "Matches Metal Wear outfit\nPhys Def +2";

const char x1_ethNameMetalHelmetText[16] = "Metal Helmet";

const char x1_ethNameIncreasesTPtsEarned25PhysFormat[40] = "Increases T.Pts earned 25%\nPhys Def +1";

const char x1_ethNameSwimsuitText[16] = "Swimsuit";

const char x1_ethNameSpecialClothingReserveText[32] = "Special Clothing Reserve";

const char x1_ethNameIncreasesEtherDefAsAlliesAreText2[56] = "Increases Ether Def as allies are KO'd\nPhys Def +20";

const char x1_ethNameSpiritText[8] = "Spirit";

const char x1_ethNameIncreasesPhysDefAsAlliesAreText2[56] = "Increases Phys Def as allies are KO'd\nPhys Def +20";

const char x1_ethNameSoulText[8] = "Soul";

const char x1_ethNameReducesSlshPrceTypeDamage20Format2[48] = "Reduces Slsh/Prce-type damage 20%\nPhys Def +2";

const char x1_ethNameCoatSwordText[16] = "Coat\241\246Sword";

const char x1_ethNameReducesBTypeDamage20PhysFormat[40] = "Reduces B-type damage 20%\nPhys Def +2";

const char x1_ethNameCoatBeamText[16] = "Coat\241\246Beam";

const char x1_ethNameReducesITypeDamage20PhysFormat[40] = "Reduces I-type damage 20%\nPhys Def +2";

const char x1_ethNameCoatIceText[16] = "Coat\241\246Ice";

const char x1_ethNameReducesLTypeDamage20PhysFormat[40] = "Reduces L-type damage 20%\nPhys Def +2";

const char x1_ethNameCoatLightningText[16] = "Coat\241\246Lightning";

const char x1_ethNameReducesFTypeDamage20PhysFormat[40] = "Reduces F-type damage 20%\nPhys Def +2";

const char x1_ethNameCoatFireText[16] = "Coat\241\246Fire";

const char x1_ethNameIncreasesSPtsEarned25PhysFormat[40] = "Increases S.Pts earned 25%\nPhys Def +2";

const char x1_ethNameCraftApronText[16] = "Craft Apron";

const char x1_ethNamePreventsAllStatusEffectsAbnormalitiesPhysText[56] =
    "Prevents all status effects/abnormalities\nPhys Def +36";

const char x1_ethNameShieldArmorText[16] = "Shield Armor";

const char x1_ethNameCyborgArmorUnitPhysDef44Text[32] = "Cyborg Armor Unit\nPhys Def +44";

const char x1_ethNameVOLG50Text[8] = "VOLG50";

const char x1_ethNameCyborgArmorUnitPhysDef36Text[32] = "Cyborg Armor Unit\nPhys Def +36";

const char x1_ethNameVOLG40Text[8] = "VOLG40";

const char x1_ethNameCyborgArmorUnitPhysDef28Text[32] = "Cyborg Armor Unit\nPhys Def +28";

const char x1_ethNameVOLG30Text[8] = "VOLG30";

const char x1_ethNameCyborgArmorUnitPhysDef16Text[32] = "Cyborg Armor Unit\nPhys Def +16";

const char x1_ethNameVOLG20Text[8] = "VOLG20";

const char x1_ethNameCyborgArmorUnitPhysDef3Text[32] = "Cyborg Armor Unit\nPhys Def +3";

const char x1_ethNameVOLG10Text[8] = "VOLG10";

const char x1_ethNameClothingMadeForAdventureEnthusiastsPhysText[56] =
    "Clothing made for adventure enthusiasts\nPhys Def +12";

const char x1_ethNameSurvivalWearText[16] = "Survival Wear";

const char x1_ethNameRegularClothingReserveText[32] = "Regular Clothing Reserve";

const char x1_ethNameKOSMOSArmorUnitPhysDefText[32] = "KOS-MOS Armor Unit\nPhys Def +48";

const char x1_ethNameDUnitV6Text[16] = "D Unit V6";

const char x1_ethNameKOSMOSArmorUnitPhysDefText2[32] = "KOS-MOS Armor Unit\nPhys Def +38";

const char x1_ethNameDUnitV5Text[16] = "D Unit V5";

const char x1_ethNameKOSMOSArmorUnitPhysDefText3[32] = "KOS-MOS Armor Unit\nPhys Def +30";

const char x1_ethNameDUnitV4Text[16] = "D Unit V4";

const char x1_ethNameKOSMOSArmorUnitPhysDefText4[32] = "KOS-MOS Armor Unit\nPhys Def +20";

const char x1_ethNameDUnitV3Text[16] = "D Unit V3";

const char x1_ethNameKOSMOSArmorUnitPhysDefText5[32] = "KOS-MOS Armor Unit\nPhys Def +14";

const char x1_ethNameDUnitV2Text[16] = "D Unit V2";

const char x1_ethNameKOSMOSArmorUnitPhysDefText6[32] = "KOS-MOS Armor Unit\nPhys Def +4";

const char x1_ethNameDUnitV1Text[16] = "D Unit V1";

const char x1_ethNameTheLatestTopOfTheLineText[56] = "The latest top-of-the-line combat wear\nPhys Def +38";

const char x1_ethNameTechtronClothesText[24] = "Techtron Clothes";

const char x1_ethNameReinforcedClothingThatGeneratesADefensiveText[72] =
    "Reinforced clothing that generates a defensive force-field\nPhys Def +30";

const char x1_ethNameRubySuitText[16] = "Ruby Suit";

const char x1_ethNameHasEDEF4SkillPhysDefText[32] = "Has \"EDEF+4\" skill\nPhys Def +30";

const char x1_ethNameNeoArmorText[16] = "Neo Armor \246\302";

const char x1_ethNameHasPDEF4SkillPhysDefText[32] = "Has \"PDEF+4\" skill\nPhys Def +30";

const char x1_ethNameNeoArmorText2[16] = "Neo Armor \246\301";

const char x1_ethNameReinforcedClothingMadeForBattlesInText[64] =
    "Reinforced clothing made for battles in the arctic\nPhys Def +24";

const char x1_ethNameBattleGearText[16] = "Battle Gear";

const char x1_ethNameReinforcedClothingThatAutoAdjustsToText[80] =
    "Reinforced clothing that auto-adjusts to people's body shape\nPhys Def +18";

const char x1_ethNameStylishArmorText[16] = "Stylish Armor";

const char x1_ethNameClothingWovenOutOfHighStrengthText[56] = "Clothing woven out of high-strength fibers\nPhys Def +12";

const char x1_ethNameFiberSuitText[16] = "Fiber Suit";

const char x1_ethNameClothingWovenWithSpecialAlloyThreadsText[56] =
    "Clothing woven with special alloy threads\nPhys Def +8";

const char x1_ethNameMetalWearText[16] = "Metal Wear";

const char x1_ethNameUniformForFemaleVectorEmployeesPhysText[48] = "Uniform for female Vector employees\nPhys Def +3";

const char x1_ethNameUniformText[8] = "Uniform";

const char x1_ethNameAllAirPierceFederationArmyHandText[48] = "All/Air/Pierce\nFederation Army hand missile pod";

const char x1_ethNameAllAlliesEtherShieldDefensiveShieldText[64] =
    "All Allies/Ether Shield\nDefensive shield manufactured by Vector";

const char x1_ethNameDEFVXText[8] = "DEF-VX";

const char x1_ethNameAllAirBeamEA300LanceManufacturedFormat[56] = "All/Air/Beam EA300%\nLance manufactured by Vector";

const char x1_ethNameLWVX2Text[8] = "LW-VX2";

const char x1_ethNameSingleNearSlashWACTElectroText[64] =
    "Single/Near/Slash/W-ACT\nElectro shooter manufactured by Vector";

const char x1_ethNameERVXText[8] = "ER-VX";

const char x1_ethNameAllAirHitFederationArmyMissileText[40] = "All/Air/Hit\nFederation Army missile pod";

const char x1_ethNameSMP53AGText[8] = "SMP53AG";

const char x1_ethNameAllAirSECMPodManufacturedText[48] = "All/Air/S\nECM pod manufactured by Vector";

const char x1_ethNameECM2VXText[8] = "ECM2-VX";

const char x1_ethNameSingleLineSECMPodManufacturedText[48] = "Single/Line/S\nECM pod manufactured by Vector";

const char x1_ethNameECM1VXText[8] = "ECM1-VX";

const char x1_ethNameAllAirBeamEA250FederationArmyFormat[48] = "All/Air/Beam EA250%\nFederation Army aerials";

const char x1_ethNameAIRDAG2Text[16] = "AIRD-AG2";

const char x1_ethNameSingleLineBeamEA600FederationArmyFormat[64] =
    "Single/Line/Beam EA600%\nFederation Army large beam cannon";

const char x1_ethNameBBCAG5Text[8] = "BBC-AG5";

const char x1_ethNameDefenseShieldManufacturedByVectorText[40] = "Defense\nShield manufactured by Vector";

const char x1_ethNameSHD12VXText[8] = "SHD12VX";

const char x1_ethNameDefenseFederationArmyShieldText[32] = "Defense\nFederation Army shield";

const char x1_ethNameSHD02AGText[8] = "SHD02AG";

const char x1_ethNameSingleAirBeamEA130DefenseFederationFormat[72] =
    "Single/Air/Beam EA130%/Defense\nFederation Army shield beam rifle";

const char x1_ethNameSHB67AGText[8] = "SHB67AG";

const char x1_ethNameAllAirHitFederationArmyLargeText[48] = "All/Air/Hit\nFederation Army large missile pod";

const char x1_ethNameBMPAG5Text[8] = "BMP-AG5";

const char x1_ethNameSingleLinePierceFederationArmyLongText[48] = "Single/Line/Pierce\nFederation Army long cannon";

const char x1_ethNameLCAG5Text[8] = "LC-AG5";

const char x1_ethNameAllAirBeamEA130WideBeamFormat[64] = "All/Air/Beam EA130%\nWide beam pod manufactured by Vector";

const char x1_ethNameBMP45VXText[8] = "BMP45VX";

const char x1_ethNameAIRCAG2Text[16] = "AIRC-AG2";

const char x1_ethNameEnemiesAllAlliesAirSChaffText[64] = "Enemies & All Allies/Air/S\nChaff box manufactured by Vector";

const char x1_ethNameCB85VXText[8] = "CB85VX";

const char x1_ethNameSingleLineBeamEA200FederationArmyFormat[56] =
    "Single/Line/Beam EA200%\nFederation Army beam launcher";

const char x1_ethNameBL24AGText[8] = "BL24AG";

const char x1_ethNameHMPAG5Text[8] = "HMP-AG5";

const char x1_ethNameAllAirHitFederationArmyHandText[48] = "All/Air/Hit\nFederation Army hand missile pod";

const char x1_ethNameHMP33AGText[8] = "HMP33AG";

const char x1_ethNameHGGAG5Text[8] = "HGG-AG5";

const char x1_ethNameSingleLinePierceWACTFederationText[56] = "Single/Line/Pierce/W-ACT\nFederation Army gatling gun";

const char x1_ethNameGLG76AGText[8] = "GLG76AG";

const char x1_ethNameSingleLineFireWACTFederationText[56] = "Single/Line/Fire/W-ACT\nFederation Army grenade launcher";

const char x1_ethNameGRD20AGText[8] = "GRD20AG";

const char x1_ethNameSingleLineFireEA150WACTFormat[64] = "Single/Line/Fire EA150%/W-ACT\nFederation Army flame launcher";

const char x1_ethNameFLM64AGText[8] = "FLM64AG";

const char x1_ethNameSingleNearPierceFederationArmyBunkerText[56] = "Single/Near/Pierce\nFederation Army bunker buster";

const char x1_ethNamePB55AGText[8] = "PB55AG";

const char x1_ethNameSingleNearSlashWACTLancerText[64] = "Single/Near/Slash/W-ACT\nLancer arm manufactured by Vector";

const char x1_ethNameLM11VXText[8] = "LM11VX";

const char x1_ethNameSingleNearSlashBeamWACTText[56] = "Single/Near/Slash/Beam/W-ACT\nFederation Army beam sword";

const char x1_ethNameBSW13AGText[8] = "BSW13AG";

const char x1_ethNameSingleLineBeamEA185WACTFormat[64] = "Single/Line/Beam EA185%/W-ACT\nBeam arm manufactured by Vector";

const char x1_ethNameBA15VXText[8] = "BA15VX";

const char x1_ethNameSingleLineBeamEA300LongBeamFormat[64] =
    "Single/Line/Beam EA300%\nLong beam rifle manufactured by Vector";

const char x1_ethNameLG100VXText[8] = "LG100VX";

const char x1_ethNameSingleLineBeamEA120WACTFormat[64] =
    "Single/Line/Beam EA120%/W-ACT\nBeam rifle manufactured by Vector";

const char x1_ethNameLG24VXText[8] = "LG24VX";

const char x1_ethNameSingleLinePierceWACTFederationText2[48] = "Single/Line/Pierce/W-ACT\nFederation Army rifle";

const char x1_ethNameLG10AGText[8] = "LG10AG";

const char x1_ethNameSingleLinePierceWACTSubmachineText[64] =
    "Single/Line/Pierce/W-ACT\nSubmachine gun manufactured by Vector";

const char x1_ethNameSMG32VXText[8] = "SMG32VX";

const char x1_ethNameSingleLinePierceWACTFederationText3[56] = "Single/Line/Pierce/W-ACT\nFederation Army submachine gun";

const char x1_ethNameSMG99AGText[8] = "SMG99AG";

const char x1_ethNameSingleNearHitFederationArmyHeavyText[48] = "Single/Near/Hit\nFederation Army heavy hammer";

const char x1_ethNameHMRAG5Text[8] = "HMR-AG5";

const char x1_ethNameSingleNearSlashWACTFederationText[56] = "Single/Near/Slash/W-ACT\nFederation Army gyro saucer";

const char x1_ethNameWCT02AG4Text[16] = "WCT02AG4";

const char x1_ethNameSingleNearHitWACTFederationText[48] = "Single/Near/Hit/W-ACT\nFederation Army hammer";

const char x1_ethNameHMR55AGText[8] = "HMR55AG";

const char x1_ethNameHG75VXText[8] = "HG75VX";

const char x1_ethNameSingleLinePierceWACTHandgunText[56] = "Single/Line/Pierce/W-ACT\nHandgun manufactured by Vector";

const char x1_ethNameHG45VXText[8] = "HG45VX";

const char x1_ethNameSingleNearPierceWACTFederationText[56] = "Single/Near/Pierce/W-ACT\nFederation Army drill claw";

const char x1_ethNameDLCO2AG4Text[16] = "DLCO2AG4";

const char x1_ethNameSingleNearSlashWACTVectorText[40] = "Single/Near/Slash/W-ACT\nVector Sword";

const char x1_ethNameSWD34VXText[8] = "SWD34VX";

const char x1_ethNameSingleNearSlashWACTFederationText2[48] = "Single/Near/Slash/W-ACT\nFederation Army sword";

const char x1_ethNameSWD21AGText[8] = "SWD21AG";

const char x1_ethNameSingleNearSlashWACTFederationText3[48] = "Single/Near/Slash/W-ACT\nFederation Army axe";

const char x1_ethNameAXE11AGText[8] = "AXE11AG";

const char x1_ethNameSingleNearHitText[16] = "Single/Near/Hit";

const char x1_ethNameHANDText[8] = "HAND";

const char x1_ethNameShionSpecialWeaponManufacturedByVectorText[48] = "Shion: Special Weapon manufactured by Vector";

const char x1_ethNameMWSText[8] = "M.W.S.";

const char x1_ethNameJrLegendaryGunHailedAsTheText[56] = "Jr.: Legendary gun hailed as the ultimate firearm";

const char x1_ethNameBLOOD9Text[8] = "BLOOD9";

const char x1_ethNameJrAnOriginalGunMadeByText[48] = "Jr.: An original gun made by a private gunsmith";

const char x1_ethNameCROSSText[8] = "CROSS";

const char x1_ethNameJrSecondGenerationGunBySaifarText[48] = "Jr.: Second generation gun by Saifar Co.";

const char x1_ethNameSAIFAR45Text[16] = "SAIFAR45";

const char x1_ethNameJrAnHeirloomQualityAntiqueGunText[40] = "Jr.: An heirloom-quality antique gun";

const char x1_ethNameMAKAROVText[8] = "MAKAROV";

const char x1_ethNameJrStandardRookCoGunText[32] = "Jr.: Standard Rook Co. gun";

const char x1_ethNameROOK505Text[8] = "ROOK505";

const char x1_ethNameAllLineHitZiggySMissileText[40] = "All/Line/Hit\nZiggy's missile pod";

const char x1_ethNameMSP89SXText[8] = "MSP89SX";

const char x1_ethNameAllLineBeamEA135ZiggySFormat[40] = "All/Line/Beam EA135%\nZiggy's beam pod";

const char x1_ethNameBMP55SXText[8] = "BMP55SX";

const char x1_ethNameMOMOSlowAgainstBGTypesText[48] = "MOMO: \"Slow\" against B, G types\nPhys Atk +7";

const char x1_ethNamePenguinRodText[16] = "Penguin Rod";

const char x1_ethNameMOMOScepterWithConcentratedEnergyWithinText[64] =
    "MOMO: Scepter with concentrated energy within\nPhys Atk +20";

const char x1_ethNameDragonRodText[16] = "Dragon Rod";

const char x1_ethNameMOMOAHeroSScepterMadeText[56] = "MOMO: A hero's scepter made to combat evil\nPhys Atk +12";

const char x1_ethNameSaintRodText[16] = "Saint Rod";

const char x1_ethNameMOMOConfusionAgainstBGTypesText[56] = "MOMO: \"Confusion\" against B, G types\nPhys Atk +10";

const char x1_ethNameWHammerRodText[16] = "W Hammer Rod";

const char x1_ethNameMOMOScepterMadeFromRareMaterialsText[56] = "MOMO: Scepter made from rare materials\nPhys Atk +9";

const char x1_ethNameMithrilRodText[16] = "Mithril Rod";

const char x1_ethNameMOMOLightPowerfulScepterPhysAtkText[48] = "MOMO: Light, powerful scepter\nPhys Atk +7";

const char x1_ethNamePlatinumRodText[16] = "Platinum Rod";

const char x1_ethNameMOMOHardAndHeavyBattleScepterText[48] = "MOMO: Hard and heavy battle scepter\nPhys Atk +5";

const char x1_ethNameMetalRodText[16] = "Metal Rod";

const char x1_ethNameMOMOTypicalSelfDefenseScepterPhysText[48] = "MOMO: Typical self-defense scepter\nPhys Atk +3";

const char x1_ethNameBattleRodText[16] = "Battle Rod";

const char x1_ethNameAllLineNoneEA300ScytheThatFormat[56] = "All/Line/None EA300%\nScythe that emits an Ether field";

const char x1_ethNameFSCYTHEText[16] = "F\241\246SCYTHE";

const char x1_ethNameSingleLinePierceShortRailCannonText[40] = "Single/Line/Pierce\nShort Rail Cannon";

const char x1_ethNameFRSHOTText[16] = "F\241\246RSHOT";

const char x1_ethNameSingleLineBeamEA120DragonSkullFormat[40] = "Single/Line/Beam EA120%\nDragon Skull";

const char x1_ethNameFBSHOTText[16] = "F\241\246BSHOT";

const char x1_ethNameAllAirHitArmMissilePodText[32] = "All/Air/Hit\nArm missile pod";

const char x1_ethNameFMSHOTText[16] = "F\241\246MSHOT";

const char x1_ethNameSingleLinePierceTripleGatlingGunText[40] = "Single/Line/Pierce\nTriple gatling gun";

const char x1_ethNameFGSHOTText[16] = "F\241\246GSHOT";

const char x1_ethNameChaosWornOutGlovesWithHolesText[56] = "chaos: Worn-out gloves (with holes)\nPhys Atk +16";

const char x1_ethNameHoleyGlovesText[16] = "Holey Gloves";

const char x1_ethNameChaosGlovesForDoItYourselfersText[48] = "chaos: Gloves for do-it-yourselfers\nPhys Atk +9";

const char x1_ethNameWorkGlovesText[16] = "Work Gloves";

const char x1_ethNameChaosTypicalRidingGlovesForWinterText[64] =
    "chaos: Typical riding gloves (for winter use)\nPhys Atk +7";

const char x1_ethNameRiderGlovesText[16] = "Rider Gloves";

const char x1_ethNameChaosMilitaryIssueGlovesMadeOfText[72] =
    "chaos: Military-issue gloves made of special materials\nPhys Atk +5";

const char x1_ethNameNavyGlovesText[16] = "Navy Gloves";

const char x1_ethNameChaosGlovesUsedWhenWorkingInText[56] = "chaos: Gloves used when working in space\nPhys Atk +3";

const char x1_ethNameSpaceGlovesText[16] = "Space Gloves";

const char x1_ethNameReserve10Text[16] = "Reserve10";

const char x1_ethNameReserve9Text[16] = "Reserve9";

const char x1_ethNameReserve8Text[16] = "Reserve8";

const char x1_ethNameReserve7Text[16] = "Reserve7";

const char x1_ethNameReserve6Text[16] = "Reserve6";

const char x1_ethNameReserve5Text[16] = "Reserve5";

const char x1_ethNameReserve4Text[16] = "Reserve4";

const char x1_ethNameReserve3Text[16] = "Reserve3";

const char x1_ethNameReserve2Text[16] = "Reserve2";

const char x1_ethNameReserve1Text[16] = "Reserve1";

const char x1_ethNameLCAG5LongCannonAmmoText[24] = "LC-AG5/Long cannon ammo";

const char x1_ethNameLCB1Text[8] = "LCB1";

const char x1_ethNameHGGAG5GatlingGunBulletsText[32] = "HGG-AG5/Gatling gun bullets";

const char x1_ethNameHGGB1Text[8] = "HGGB1";

const char x1_ethNameHMPAG5HandMissilePodAmmoText[32] = "HMP-AG5/Hand missile pod ammo";

const char x1_ethNameHMPB1Text[8] = "HMPB1";

const char x1_ethNameBMPB1Text[8] = "BMPB1";

const char x1_ethNameECM2VXECMPodBulletsWearText[48] = "ECM2-VX/ECM pod bullets\n\"Wear\" against M types";

const char x1_ethNameECM2B5Text[8] = "ECM2B5";

const char x1_ethNameECM2VXECMPodBulletsSlowText[48] = "ECM2-VX/ECM pod bullets\n\"Slow\" against M types";

const char x1_ethNameECM2B4Text[8] = "ECM2B4";

const char x1_ethNameECM2VXECMPodBulletsDexterityText[64] = "ECM2-VX/ECM pod bullets\n\"Dexterity Down\" against M types";

const char x1_ethNameECM2B3Text[8] = "ECM2B3";

const char x1_ethNameECM2VXECMPodBulletsPhysText[56] = "ECM2-VX/ECM pod bullets\n\"Phys Def Down\" against M types";

const char x1_ethNameECM2B2Text[8] = "ECM2B2";

const char x1_ethNameECM2VXECMPodBulletsPhysText2[56] = "ECM2-VX/ECM pod bullets\n\"Phys Atk Down\" against M types";

const char x1_ethNameECM2B1Text[8] = "ECM2B1";

const char x1_ethNameSMG32VXSubmachineGunBulletsText[32] = "SMG32VX/Submachine gun bullets";

const char x1_ethNameSMG32B1Text[8] = "SMG32B1";

const char x1_ethNameSMP53AGMissilePodAmmoText[32] = "SMP53AG/Missile pod ammo";

const char x1_ethNameSMP53B1Text[8] = "SMP53B1";

const char x1_ethNameAXE11B1Text[8] = "AXE11B1";

const char x1_ethNameGLG76AGGatlingGunBulletsText[32] = "GLG76AG/Gatling gun bullets";

const char x1_ethNameGLG76B1Text[8] = "GLG76B1";

const char x1_ethNameHG75VXHandgunBulletsText[24] = "HG75VX/Handgun bullets";

const char x1_ethNameHG75B1Text[8] = "HG75B1";

const char x1_ethNameECM1VXECMPodBulletsWearText[48] = "ECM1-VX/ECM pod bullets\n\"Wear\" against M types";

const char x1_ethNameECM1B5Text[8] = "ECM1B5";

const char x1_ethNameECM1VXECMPodBulletsSlowText[48] = "ECM1-VX/ECM pod bullets\n\"Slow\" against M types";

const char x1_ethNameECM1B4Text[8] = "ECM1B4";

const char x1_ethNameECM1VXECMPodBulletsDexterityText[64] = "ECM1-VX/ECM pod bullets\n\"Dexterity Down\" against M types";

const char x1_ethNameECM1B3Text[8] = "ECM1B3";

const char x1_ethNameECM1VXECMPodBulletsArmorText[56] = "ECM1-VX/ECM pod bullets\n\"Armor Failure\" against M types";

const char x1_ethNameECM1B2Text[8] = "ECM1B2";

const char x1_ethNameECM1VXECMPodBulletsPowerText[56] = "ECM1-VX/ECM pod bullets\n\"Power Loss\" against M types";

const char x1_ethNameECM1B1Text[8] = "ECM1B1";

const char x1_ethNameCB85B5Text[8] = "CB85B5";

const char x1_ethNameCB85VXChaffBoxBulletsPhysDefText[64] =
    "CB85VX/Chaff box bullets\n\"Phys Def Down\" against B, G types";

const char x1_ethNameCB85B4Text[8] = "CB85B4";

const char x1_ethNameCB85VXChaffBoxBulletsPhysAtkText[64] =
    "CB85VX/Chaff box bullets\n\"Phys Atk Down\" against B, G types";

const char x1_ethNameCB85B3Text[8] = "CB85B3";

const char x1_ethNameCB85VXChaffBoxBulletsEtherAtkText[64] =
    "CB85VX/Chaff box bullets\n\"Ether Atk Down\" against B, G types";

const char x1_ethNameCB85B2Text[8] = "CB85B2";

const char x1_ethNameCB85VXChaffBoxBulletsDexterityDownText[64] =
    "CB85VX/Chaff box bullets\n\"Dexterity Down\" against M types";

const char x1_ethNameCB85B1Text[8] = "CB85B1";

const char x1_ethNameNoBulletsText[16] = "No bullets";

const char x1_ethNameLG100B1Text[8] = "LG100B1";

const char x1_ethNameHMP33HandMissilePodAmmoText[32] = "HMP33/Hand missile pod ammo";

const char x1_ethNameHMP33B1Text[8] = "HMP33B1";

const char x1_ethNameGRD20AGGrenadeAmmoText[24] = "GRD20AG/Grenade ammo";

const char x1_ethNameGRD20B1Text[8] = "GRD20B1";

const char x1_ethNameSMG99AGSubmachineGunBulletsText[32] = "SMG99AG/Submachine gun bullets";

const char x1_ethNameSMG99B1Text[8] = "SMG99B1";

const char x1_ethNameLG10AGRifleBulletsText[24] = "LG10AG/Rifle bullets";

const char x1_ethNameLG10B1Text[8] = "LG10B1";

const char x1_ethNameHG45VXHandgunBulletsText[24] = "HG45VX/Handgun bullets";

const char x1_ethNameHG45B1Text[8] = "HG45B1";

const char x1_ethNameJrBulletsForCROSSEtherAtkText[64] =
    "Jr.: Bullets for \"CROSS\"\n\"Ether Atk Down\" against B, G types";

const char x1_ethNameCS700UVLText[16] = "CS700UVL";

const char x1_ethNameJrBulletsForCROSSPhysDefText[64] = "Jr.: Bullets for \"CROSS\"\n\"Phys Def Down\" against B, G types";

const char x1_ethNameCS700DFDText[16] = "CS700DFD";

const char x1_ethNameJrBulletsForCROSSPhysAtkText[64] = "Jr.: Bullets for \"CROSS\"\n\"Phys Atk Down\" against B, G types";

const char x1_ethNameCS700PWDText[16] = "CS700PWD";

const char x1_ethNameJrBulletsForCROSSSlowAgainstText[56] = "Jr.: Bullets for \"CROSS\"\n\"Slow\" against B, G types";

const char x1_ethNameCS700SLWText[16] = "CS700SLW";

const char x1_ethNameJrBulletsForBLOOD9PhysAtkText[40] = "Jr.: Bullets for \"BLOOD9\"\nPhys Atk +16";

const char x1_ethNameBD900Text[8] = "BD900";

const char x1_ethNameJrBulletsForCROSSPhysAtkText2[40] = "Jr.: Bullets for \"CROSS\"\nPhys Atk +10";

const char x1_ethNameCS700Text[8] = "CS700";

const char x1_ethNameJrBulletsForSAIFARPhysAtkText[40] = "Jr.: Bullets for \"SAIFAR\"\nPhys Atk +8";

const char x1_ethNameSR500Text[8] = "SR500";

const char x1_ethNameJrBulletsForROOK505PhysAtkText[40] = "Jr.: Bullets for \"ROOK505\"\nPhys Atk +6";

const char x1_ethNameRK280Text[8] = "RK280";

const char x1_ethNameJrValuableBulletsForMAKAROVGunText[56] = "Jr.: Valuable bullets for MAKAROV gun\nPhys Atk +5";

const char x1_ethNameMAKAROVBulletsText[16] = "MAKAROV Bullets";

const char x1_ethNameJrBulletsForROOK505PhysAtkText2[40] = "Jr.: Bullets for \"ROOK505\"\nPhys Atk +4";

const char x1_ethNameRK200Text[8] = "RK200";

const char x1_ethNameMSS580Text[8] = "MSS580";

const char x1_ethNameMSS560Text[8] = "MSS560";

const char x1_ethNameZiggyMissilesForMSP89SXPhysAtkText[48] = "Ziggy: Missiles for \"MSP89SX\"\nPhys Atk +12";

const char x1_ethNameMSS540Text[8] = "MSS540";

const char x1_ethNameMSS520Text[8] = "MSS520";

const char x1_ethNameZiggyMissilesForMSP89SXPhysAtkText2[48] = "Ziggy: Missiles for \"MSP89SX\"\nPhys Atk +4";

const char x1_ethNameMSS500Text[8] = "MSS500";

const char x1_ethNameKRS54VText[8] = "KRS54V";

const char x1_ethNameKMS38VText[8] = "KMS38V";

const char x1_ethNameKGS16VText[8] = "KGS16V";

const char x1_ethNameKMS36VText[8] = "KMS36V";

const char x1_ethNameKRS52VText[8] = "KRS52V";

const char x1_ethNameKMS34VText[8] = "KMS34V";

const char x1_ethNameKGS14VText[8] = "KGS14V";

const char x1_ethNameKOSMOSBulletsForFRSHOTText[48] = "KOS-MOS: Bullets for \"F\241\246RSHOT\"\nPhys Atk +20";

const char x1_ethNameKRS50VText[8] = "KRS50V";

const char x1_ethNameKMS32VText[8] = "KMS32V";

const char x1_ethNameKGS12VText[8] = "KGS12V";

const char x1_ethNameKOSMOSBulletsForFMSHOTText[48] = "KOS-MOS: Bullets for \"F\241\246MSHOT\"\nPhys Atk +4";

const char x1_ethNameKMS30VText[8] = "KMS30V";

const char x1_ethNameKOSMOSBulletsForFGSHOTText[48] = "KOS-MOS: Bullets for \"F\241\246GSHOT\"\nPhys Atk +12";

const char x1_ethNameKGS10VText[8] = "KGS10V";

const char x1_ethNameBXS015VText[8] = "BXS015V";

const char x1_ethNameBXS014VText[8] = "BXS014V";

const char x1_ethNameBXS013VText[8] = "BXS013V";

const char x1_ethNameBXS012VText[8] = "BXS012V";

const char x1_ethNameBXS011VText[8] = "BXS011V";

const char x1_ethNameBXS010VText[8] = "BXS010V";

const char x1_ethNameBXS009VText[8] = "BXS009V";

const char x1_ethNameBXS008VText[8] = "BXS008V";

const char x1_ethNameBXS007VText[8] = "BXS007V";

const char x1_ethNameBXS006VText[8] = "BXS006V";

const char x1_ethNameShionTechAttackShockBladePhysText[72] =
    "Shion: Tech Attack \"Shock Blade\"\n\"Phys Def Down\" against B, G types";

const char x1_ethNameBXS005VText[8] = "BXS005V";

const char x1_ethNameShionTechAttackShockBladePhysText2[72] =
    "Shion: Tech Attack \"Shock Blade\"\n\"Phys Atk Down\" against B, G types";

const char x1_ethNameBXS004VText[8] = "BXS004V";

const char x1_ethNameShionTechAttackShockBladeArmorText[72] =
    "Shion: Tech Attack \"Shock Blade\"\n\"Armor Failure\" against M types";

const char x1_ethNameBXS003VText[8] = "BXS003V";

const char x1_ethNameShionTechAttackShockBladePowerText[64] =
    "Shion: Tech Attack \"Shock Blade\"\n\"Power Loss\" against M types";

const char x1_ethNameBXS002VText[8] = "BXS002V";

const char x1_ethNameShionTechAttackShockBladeSlowText[56] =
    "Shion: Tech Attack \"Shock Blade\"\n\"Slow\" against M types";

const char x1_ethNameBXS001VText[8] = "BXS001V";

const char x1_ethNameRushText[8] = "Rush";

const char x1_ethNameRifleShotText[16] = "Rifle Shot";

const char x1_ethNameHipShotText[16] = "Hip Shot";

const char x1_ethNameCrossfireText[16] = "Crossfire";

const char x1_ethNameCoinSnapText[16] = "Coin Snap";

const char x1_ethNameTrickShotText[16] = "Trick Shot";

const char x1_ethNameSouthpawText[16] = "Southpaw";

const char x1_ethNameCrossShotText[16] = "Cross Shot";

const char x1_ethNameCosmicFlipText[16] = "Cosmic Flip";

const char x1_ethNameFlowerStormText[16] = "Flower Storm";

const char x1_ethNameDreamWhirlText[16] = "Dream Whirl";

const char x1_ethNameTwinStarsText[16] = "Twin Stars";

const char x1_ethNameMelodyRayText[16] = "Melody Ray";

const char x1_ethNameStardustText[16] = "Stardust";

const char x1_ethNameJackBladeText[16] = "Jack Blade";

const char x1_ethNameLaserSwingText[16] = "Laser Swing";

const char x1_ethNameIgnitionText[16] = "Ignition";

const char x1_ethNameJackKnifeText[16] = "Jack Knife";

const char x1_ethNameLaserBladeText[16] = "Laser Blade";

const char x1_ethNameHighKickText[16] = "High Kick";

const char x1_ethNameSpinKickText[16] = "Spin Kick";

const char x1_ethNameCherryBombText[16] = "Cherry Bomb";

const char x1_ethNameStunShockText[16] = "Stun Shock";

const char x1_ethNamePowerKickText[16] = "Power Kick";

const char x1_ethNameFirecrackerText[16] = "Firecracker";

const char x1_ethNameKnuckleText[8] = "Knuckle";

const char x1_ethNameNEEDLEText[8] = "NEEDLE";

const char x1_ethNameSWORDText[8] = "SWORD";

const char x1_ethNameSSAULTText[8] = "S-SAULT";

const char x1_ethNameBLASTERText[8] = "BLASTER";

const char x1_ethNamePUNCHText[8] = "PUNCH";

const char x1_ethNameStarThrustText[16] = "Star Thrust";

const char x1_ethNameAngelShotText[16] = "Angel Shot";

const char x1_ethNameElectroUpperText[16] = "Electro Upper";

const char x1_ethNameSeraphimRushText[16] = "Seraphim Rush";

const char x1_ethNameArrowText[8] = "Arrow";

const char x1_ethNameTornadoSlashText[16] = "Tornado Slash";

const char x1_ethNameOneEnemyLineSpiritAGunText[56] = "One enemy/Line/Spirit\nA gun that absorbs G-types";

const char x1_ethNameSoulRhapsodyText[16] = "Soul Rhapsody";

const char x1_ethNameAllEnemiesAirPierceSnipeFromText[72] =
    "All enemies/Air/Pierce\nSnipe from above surrounded by angel wings";

const char x1_ethNameAngelicRequiemText[16] = "Angelic Requiem";

const char x1_ethNameAllEnemiesAirSpiritAttackWithText[64] = "All enemies/Air/Spirit\nAttack with a spirit gun from above";

const char x1_ethNameMysticNocturneText[16] = "Mystic Nocturne";

const char x1_ethNameOneEnemyLinePierceConcentratedHeavyText[48] = "One enemy/Line/Pierce\nConcentrated heavy fire";

const char x1_ethNameLastSymphonyText[16] = "Last Symphony";

const char x1_ethNameAllEnemiesLinePierceCoinShotText[48] = "All enemies/Line/Pierce\nCoin shot attack";

const char x1_ethNameStormWaltzText[16] = "Storm Waltz";

const char x1_ethNameOneEnemyLineSpiritAttackWithText[48] = "One enemy/Line/Spirit\nAttack with a spirit gun";

const char x1_ethNameMoonlitSerenadeText[24] = "Moonlit Serenade";

const char x1_ethNameOneEnemyLinePierceCrossShotText[40] = "One enemy/Line/Pierce\nCross shot";

const char x1_ethNamePreludeToBattleText[24] = "Prelude to Battle";

const char x1_ethNameOneEnemyLineCanBeUsedText[72] =
    "One enemy/Line   Can be used only when transformed\nSteal rare items";

const char x1_ethNameMagicCasterText[16] = "Magic Caster";

const char x1_ethNameOneEnemyLineBeamCanBeText[72] = "One enemy/Line/Beam   Can be used only when transformed\nMOMO Beam";

const char x1_ethNameMOMOSKissText[16] = "MOMO's Kiss";

const char x1_ethNameOneEnemyNearHitTurnGText[72] = "One enemy/Near/Hit\nTurn G-types into items if used to defeat them";

const char x1_ethNameDarkScepterText[16] = "Dark Scepter";

const char x1_ethNameAllEnemiesAirPierceAttackWithText[56] = "All enemies/Air/Pierce\nAttack with arrow of light";

const char x1_ethNameAngelArrowText[16] = "Angel Arrow";

const char x1_ethNameAllEnemiesAirHitStrikeWithText[48] = "All enemies/Air/Hit\nStrike with a large star";

const char x1_ethNameStarCannonText[16] = "Star Cannon";

const char x1_ethNameOneEnemyLineNoneAttackFromText[56] = "One enemy/Line/None\nAttack from another dimension";

const char x1_ethNameMeteorStormText[16] = "Meteor Storm";

const char x1_ethNameOneEnemyNearSlashSlashWithText[48] = "One enemy/Near/Slash\nSlash with knife-like wind";

const char x1_ethNameFloralTempestText[16] = "Floral Tempest";

const char x1_ethNameOneEnemyNearHitStrikeWithText[48] = "One enemy/Near/Hit\nStrike with a small star";

const char x1_ethNameStarStrikeText[16] = "Star Strike";

const char x1_ethNameOneEnemyNearSlashFireFireText[64] = "One enemy/Near/Slash/Fire\nFire slash attack from the air";

const char x1_ethNameHellFireText[16] = "Hell Fire";

const char x1_ethNameAllEnemiesAirLightningLightningAttackText[56] =
    "All enemies/Air/Lightning\nLightning attack from the sky";

const char x1_ethNameExecutionerText[16] = "Executioner";

const char x1_ethNameOneEnemyNearPierceACrossedText[56] = "One enemy/Near/Pierce\nA crossed-blade slash attack";

const char x1_ethNameCrossLancerText[16] = "Cross Lancer";

const char x1_ethNameOneEnemyNearSlashATornadoText[56] = "One enemy/Near/Slash\nA tornado-like slash attack";

const char x1_ethNameCycloneText[8] = "Cyclone";

const char x1_ethNameAllEnemiesAirFireFireAttackText[48] = "All enemies/Air/Fire\nFire attack from the air";

const char x1_ethNameMeteorShotText[16] = "Meteor Shot";

const char x1_ethNameOneEnemyLineLightningLightningAttackText[64] =
    "One enemy/Line/Lightning\nLightning attack from the ground";

const char x1_ethNameLightningFistText[16] = "Lightning Fist";

const char x1_ethNameOneEnemyNearHitFireHundredText[48] = "One enemy/Near/Hit/Fire\nHundred kicks of fire";

const char x1_ethNameCyberKickText[16] = "Cyber Kick";

const char x1_ethNameAllEnemiesAirBeamRainOfText[40] = "All enemies/Air/Beam\nRain of beams";

const char x1_ethNameRainBladeText[16] = "Rain Blade";

const char x1_ethNameOneEnemyNearSlashBeamSliceText[56] = "One enemy/Near/Slash/Beam\nSlice with a beam blade";

const char x1_ethNameLunarBladeText[16] = "Lunar Blade";

const char x1_ethNameOneEnemyNearHitSSlowText[56] = "One enemy/Near/Hit/S\n\"Slow\" against B and G-types";

const char x1_ethNameGravityWellText[16] = "Gravity Well";

const char x1_ethNameOneEnemyNearS1TimeText[80] =
    "One enemy/Near/S/1 time effect\nSets Ether damage 2x bombs against B and G-types";

const char x1_ethNameEtherAmpText[16] = "Ether Amp";

const char x1_ethNameOneEnemyNearHitFireViciousText[48] = "One enemy/Near/Hit/Fire\nVicious fire attack";

const char x1_ethNameThermalBlastText[16] = "Thermal Blast";

const char x1_ethNameOneEnemyNearPierceSDifferentText[72] =
    "One enemy/Near/Pierce/S\nDifferent ST effects by equipping Cartridges";

const char x1_ethNameShockBladeText[16] = "Shock Blade";

const char x1_ethNameOneEnemyLineBeamConcentratedEtherText[48] = "One enemy/Line/Beam\nConcentrated Ether beam";

const char x1_ethNameSpellRayText[16] = "Spell Ray";

const char x1_ethNameOneEnemyNearHitLightningLightningText[48] = "One enemy/Near/Hit/Lightning\nLightning attack";

const char x1_ethNameLightningBlastText[16] = "Lightning Blast";

const char x1_ethNameOneEnemyNearHitAttackWithText[48] = "One enemy/Near/Hit\nAttack with a dragon arm";

const char x1_ethNameRDRAGONText[16] = "R\241\246DRAGON";

const char x1_ethNameOneEnemyNearHitAttackWithText2[48] = "One enemy/Near/Hit\nAttack with a hammer arm";

const char x1_ethNameRHAMMERText[16] = "R\241\246HAMMER";

const char x1_ethNameOneEnemyLineSMultipleStatusText[64] =
    "One enemy/Line/S\nMultiple status effects on B, G, and M-types";

const char x1_ethNameSCHAINText[16] = "S\241\246CHAIN";

const char x1_ethNameXText[8] = "X";

const char x1_ethNameAllEnemiesLineBeamAbdominalSpreadText[56] = "All enemies/Line/Beam\nAbdominal spread beam weapon";

const char x1_ethNameXBUSTERText[16] = "X\241\246BUSTER";

const char x1_ethNameOneEnemyNearPierceAttackWithText[48] = "One enemy/Near/Pierce\nAttack with a drill arm";

const char x1_ethNameRDRILLText[16] = "R\241\246DRILL";

const char x1_ethNameOneEnemyLineBeamAttackWithText[48] = "One enemy/Line/Beam\nAttack with a beam arm";

const char x1_ethNameRCANNONText[16] = "R\241\246CANNON";

const char x1_ethNameOneEnemyNearSlashAttackWithText[48] = "One enemy/Near/Slash\nAttack with a sword arm";

const char x1_ethNameRBLADEText[16] = "R\241\246BLADE";

const char x1_ethNameOneEnemyNearPierceSpiritOnlyText[64] =
    "One enemy/Near/Pierce/Spirit\nOnly available when ally is KO'd";

const char x1_ethNameDivineSpearText[16] = "Divine Spear";

const char x1_ethNameAllEnemiesAirIceHurlDownText[56] = "All enemies/Air/Ice\nHurl down ice boulders from the air";

const char x1_ethNameArcticBlastText[16] = "Arctic Blast";

const char x1_ethNameOneEnemyLineSCurseAgainstText[48] = "One enemy/Line/S\n\"Curse\" against G-types";

const char x1_ethNameDemonBanisherText[16] = "Demon Banisher";

const char x1_ethNameOneEnemyNearSpiritSPilotText[56] = "One enemy/Near/Spirit/S\n\"Pilot KO\" against M-types";

const char x1_ethNameChainedBlastText[16] = "Chained Blast";

const char x1_ethNameAllEnemiesAirSpiritGiantChiText[48] = "All enemies/Air/Spirit\nGiant chi impact attack";

const char x1_ethNameAngelBlowText[16] = "Angel Blow";

const char x1_ethNameOneEnemyNearSlashLightningSlashText[80] =
    "One enemy/Near/Slash/Lightning\nSlash enemies by changing chi into lightning";

const char x1_ethNameHeavenSWrathText[16] = "Heaven's Wrath";

const char x1_ethNameOneEnemyLineSpiritAChiText[40] = "One enemy/Line/Spirit\nA chi wave attack";

const char x1_ethNameLunarSealText[16] = "Lunar Seal";

const char x1_ethNameOneEnemyNearHitSpiritImpactText[80] =
    "One enemy/Near/Hit/Spirit\nImpact created by focusing chi into one's fist";

const char x1_ethNameAngelWingsText[16] = "Angel Wings";

const char x1_ethNameBOSS120Text[16] = "BOSS-120";

const char x1_ethNameAlbedoText[8] = "Albedo";

const char x1_ethNameBOSS032Text[16] = "BOSS-032";

const char x1_ethNameBOSS031Text[16] = "BOSS-031";

const char x1_ethNameMintiaText[8] = "Mintia";

const char x1_ethNameGreatJoeText[16] = "Great Joe";

const char x1_ethNameBOSS028Text[16] = "BOSS-028";

const char x1_ethNameBOSS027Text[16] = "BOSS-027";

const char x1_ethNameSophiePeithosText[16] = "Sophie Peithos";

const char x1_ethNameRatatoskText[16] = "Ratatosk";

const char x1_ethNameJaldabaothText[16] = "Jaldabaoth";

const char x1_ethNameBOSS023Text[16] = "BOSS-023";

const char x1_ethNameBOSS022Text[16] = "BOSS-022";

const char x1_ethNameSimeonText[8] = "Simeon";

const char x1_ethNameMargulisText[16] = "Margulis";

const char x1_ethNameDoppelwogelText[16] = "Doppelwogel";

const char x1_ethNameProtoDoraText[16] = "Proto Dora";

const char x1_ethNameRianonSeText[16] = "Rianon Se";

const char x1_ethNameGigasText[8] = "Gigas";

const char x1_ethNameDragonText[8] = "Dragon";

const char x1_ethNameEinRugelText[16] = "Ein Rugel";

const char x1_ethNameTiamatText[8] = "Tiamat";

const char x1_ethNameGargoyleText[16] = "Gargoyle";

const char x1_ethNameStribogText[8] = "Stribog";

const char x1_ethNamePerunText[8] = "Perun";

const char x1_ethNameSvarozicText[16] = "Svarozic";

const char x1_ethNameBOSS008Text[16] = "BOSS-008";

const char x1_ethNameDroneGXText[16] = "Drone GX";

const char x1_ethNameBOSS006Text[16] = "BOSS-006";

const char x1_ethNameDOMOCarrierText[16] = "DOMO Carrier";

const char x1_ethNameGolemText[8] = "Golem";

const char x1_ethNameGremlinText[8] = "Gremlin";

const char x1_ethNameMinotaurText[16] = "Minotaur";

const char x1_ethNameCyclopsText[8] = "Cyclops";

const char x1_ethNameMr300000PointsText[24] = "Mr. 300000 Points";

const char x1_ethNameMr100000PointsText[24] = "Mr. 100000 Points";

const char x1_ethNameMr10000PointsText[24] = "Mr. 10000 Points";

const char x1_ethNameMr1000PointsText[16] = "Mr. 1000 Points";

const char x1_ethNameMr100PointsText[16] = "Mr. 100 Points";

const char x1_ethNameMONS035Text[16] = "MONS-035";

const char x1_ethNameMONS034Text[16] = "MONS-034";

const char x1_ethNameMONS033Text[16] = "MONS-033";

const char x1_ethNameMONS032Text[16] = "MONS-032";

const char x1_ethNameMONS031Text[16] = "MONS-031";

const char x1_ethNameMONS030Text[16] = "MONS-030";

const char x1_ethNameMONS029Text[16] = "MONS-029";

const char x1_ethNameMONS028Text[16] = "MONS-028";

const char x1_ethNameMONS027Text[16] = "MONS-027";

const char x1_ethNameMONS026Text[16] = "MONS-026";

const char x1_ethNameMONS025Text[16] = "MONS-025";

const char x1_ethNameMONS024Text[16] = "MONS-024";

const char x1_ethNameMONS023Text[16] = "MONS-023";

const char x1_ethNameMONS022Text[16] = "MONS-022";

const char x1_ethNameMONS021Text[16] = "MONS-021";

const char x1_ethNameMONS020Text[16] = "MONS-020";

const char x1_ethNameMONS019Text[16] = "MONS-019";

const char x1_ethNameMONS018Text[16] = "MONS-018";

const char x1_ethNameMONS017Text[16] = "MONS-017";

const char x1_ethNameMONS016Text[16] = "MONS-016";

const char x1_ethNameMONS015Text[16] = "MONS-015";

const char x1_ethNameMONS014Text[16] = "MONS-014";

const char x1_ethNameMONS013Text[16] = "MONS-013";

const char x1_ethNameMONS012Text[16] = "MONS-012";

const char x1_ethNameMONS011Text[16] = "MONS-011";

const char x1_ethNameMONS010Text[16] = "MONS-010";

const char x1_ethNameMONS009Text[16] = "MONS-009";

const char x1_ethNameMONS008Text[16] = "MONS-008";

const char x1_ethNameDOMOText[8] = "DOMO-\246\302";

const char x1_ethNameAcePilotText[16] = "Ace Pilot";

const char x1_ethNameUTICSoldierXText[16] = "U-TIC Soldier X";

const char x1_ethNameEinzatsText[8] = "Einzats";

const char x1_ethNameDirlewangerText[16] = "Dirlewanger";

const char x1_ethNameUTICSoldierText[16] = "U-TIC Soldier";

const char x1_ethNameXanthosisText[16] = "Xanthosis";

const char x1_ethNameIosysText[8] = "Iosys";

const char x1_ethNameAmbixText[8] = "Ambix";

const char x1_ethNameZolfoText[8] = "Zolfo";

const char x1_ethNameMercurioText[16] = "Mercurio";

const char x1_ethNameUTRE006Text[16] = "UTRE-006";

const char x1_ethNameAthra26SeriesText[16] = "Athra 26 Series";

const char x1_ethNameByproduct172Text[16] = "Byproduct 172";

const char x1_ethNameByproduct145Text[16] = "Byproduct 145";

const char x1_ethNameByproduct103Text[16] = "Byproduct 103";

const char x1_ethNameUTRE001Text[16] = "UTRE-001";

const char x1_ethNameUTMA014Text[16] = "UTMA-014";

const char x1_ethNameDinGarethText[16] = "Din Gareth";

const char x1_ethNameSchutzText[8] = "Schutz";

const char x1_ethNameKubelText[8] = "Kubel";

const char x1_ethNameUTMA010Text[16] = "UTMA-010";

const char x1_ethNameGertzogUTText[16] = "Gertzog UT";

const char x1_ethNameCaptoMortumText[16] = "Capto Mortum";

const char x1_ethNameWorkDroidText[16] = "Work Droid";

const char x1_ethNameGardisF10Text[16] = "Gardis F10";

const char x1_ethNameGardisM1Text[16] = "Gardis M1";

const char x1_ethNameShotCrabText[16] = "Shot Crab";

const char x1_ethNameCyberCrabText[16] = "Cyber Crab";

const char x1_ethNameDOMOBText[8] = "DOMO-B";

const char x1_ethNameDOMOAText[8] = "DOMO-A";

const char x1_ethNameFedSoldierText[16] = "Fed. Soldier";

const char x1_ethNameDroneFText[8] = "Drone F";

const char x1_ethNameDroneMText[8] = "Drone M";

const char x1_ethNameDroneSPXText[16] = "Drone SPX";

const char x1_ethNameFERE003Text[16] = "FERE-003";

const char x1_ethNameViveText[8] = "Vive";

const char x1_ethNameCalxText[8] = "Calx";

const char x1_ethNameFEMA006Text[16] = "FEMA-006";

const char x1_ethNameMeldGarethText[16] = "Meld Gareth";

const char x1_ethNameFEMA004Text[16] = "FEMA-004";

const char x1_ethNameFEMA003Text[16] = "FEMA-003";

const char x1_ethNameGertzogFEText[16] = "Gertzog FE";

const char x1_ethNameAttackDroneText[16] = "Attack Drone";

const char x1_ethNameOudogogueText[16] = "Oudogogue";

const char x1_ethNameDroneG3Text[16] = "Drone G3";

const char x1_ethNameDroneG2Text[16] = "Drone G2";

const char x1_ethNameDroneG1Text[16] = "Drone G1";

const char x1_ethNameBaraqijalText[16] = "Baraqijal";

const char x1_ethNameArmarosText[8] = "Armaros";

const char x1_ethNameAzazelText[8] = "Azazel";

const char x1_ethNameDelphyneText[16] = "Delphyne";

const char x1_ethNameBasiliskText[16] = "Basilisk";

const char x1_ethNameBugbearText[8] = "Bugbear";

const char x1_ethNameWyrmText[8] = "Wyrm";

const char x1_ethNameUnicornText[8] = "Unicorn";

const char x1_ethNameLizardmanText[16] = "Lizardman";

const char x1_ethNameHydraText[8] = "Hydra";

const char x1_ethNameDemonText[8] = "Demon";

const char x1_ethNameGelFishText[16] = "Gel Fish";

const char x1_ethNameCerberusText[16] = "Cerberus";

const char x1_ethNameLarvaFaceText[16] = "Larva Face";

const char x1_ethNameLarvaDollText[16] = "Larva Doll";

const char x1_ethNameFairyText[8] = "Fairy";

const char x1_ethNameTrollText[8] = "Troll";

const char x1_ethNameOgreText[8] = "Ogre";

const char x1_ethNameKoboldText[8] = "Kobold";

const char x1_ethNameSkyFishText[16] = "Sky Fish";

const char x1_ethNameManticoreText[16] = "Manticore";

const char x1_ethNameGoblinText[8] = "Goblin";

const char x1_ethNameDebugsterText[16] = "Debugster";

const char x1_ethNameAttackDisabledText[16] = "Attack Disabled";

const char x1_ethNameHPHalfText[8] = "HP Half";

const char x1_ethNameReverseText[8] = "Reverse";

const char x1_ethNameEtherBombText[16] = "Ether Bomb";

const char x1_ethNameAPHalfText[8] = "AP Half";

const char x1_ethNamePhysDefDownText[16] = "Phys Def Down";

const char x1_ethNamePhysAtkDownText[16] = "Phys Atk Down";

const char x1_ethNameEvadeDownText[16] = "Evade Down";

const char x1_ethNameDexterityDownText[16] = "Dexterity Down";

const char x1_ethNamePoisonText[8] = "Poison";

const char x1_ethNameSlowText[8] = "Slow";

const char x1_ethNameStopText[8] = "Stop";

const char x1_ethNameBlockBoostText[16] = "Block Boost";

const char x1_ethNameEPOverconsumptionText[24] = "EP Overconsumption";

const char x1_ethNameEtherPoisonText[16] = "Ether Poison";

const char x1_ethNameCurseText[8] = "Curse";

const char x1_ethNameAttackPoisonText[16] = "Attack Poison";

const char x1_ethNameEtherAtkDownText[16] = "Ether Atk Down";

const char x1_ethNameLostText[8] = "Lost";

const char x1_ethNameSleepText[8] = "Sleep";

const char x1_ethNameConfusionText[16] = "Confusion";

const char x1_ethNameSafetyText[8] = "Safety";

const char x1_ethNameAPMAXText[8] = "AP MAX";

const char x1_ethNameEvadeUpText[16] = "Evade Up";

const char x1_ethNameDexterityUpText[16] = "Dexterity Up";

const char x1_ethNameSpeed50Text[16] = "Speed 50";

const char x1_ethNameSpeed25Text2[16] = "Speed 25";

const char x1_ethNameFocusPhysDefText[16] = "Focus Phys Def";

const char x1_ethNameFocusPhysAtkText[16] = "Focus Phys Atk";

const char x1_ethNamePhysDefUpText[16] = "Phys Def Up";

const char x1_ethNamePhysAtkUpText[16] = "Phys Atk Up";

const char x1_ethNameSTLockText[8] = "ST Lock";

const char x1_ethNameAutoReviveText[16] = "Auto Revive";

const char x1_ethNameFocusEtherDefText[16] = "Focus Ether Def";

const char x1_ethNameFocusEtherAtkText[16] = "Focus Ether Atk";

const char x1_ethNameEPX2Text[8] = "EP x2";

const char x1_ethNameRecoveryX2Text[16] = "Recovery x2";

const char x1_ethNameMOMOGuardText[16] = "MOMO Guard";

const char x1_ethNameChivalryText[16] = "Chivalry";

const char x1_ethNameCRTCMarkText[16] = "CRTC Mark";

const char x1_ethNameWearText[8] = "Wear";

const char x1_ethNameEtherCrashText[16] = "Ether Crash";

const char x1_ethNameArmorFailureText[16] = "Armor Failure";

const char x1_ethNamePowerLossText[16] = "Power Loss";

const char x1_ethNameEngineStopText[16] = "Engine Stop";

const char x1_ethNamePilotConfusionText[16] = "Pilot Confusion";

const char x1_ethNamePilotSleepText[16] = "Pilot Sleep";

const char x1_ethNamePilotKOText[16] = "Pilot KO";

const char x1_ethNameEtherShieldText[16] = "Ether Shield";

const char x1_ethNameBunnieText[8] = "Bunnie";

const char x1_ethNameAG06Text[8] = "AG-06";

const char x1_ethNameAG05Text[8] = "AG-05";

const char x1_ethNameAG04Text[8] = "AG-04";

const char x1_ethNameAG03Text[8] = "AG-03";

const char x1_ethNameAG02Text[8] = "AG-02";

const char x1_ethNameAG01Text[8] = "AG-01";

const char x1_ethNameVX06Text[8] = "VX-06";

const char x1_ethNameVX05Text[8] = "VX-05";

const char x1_ethNameVX04Text[8] = "VX-04";

const char x1_ethNameVX03Text[8] = "VX-03";

const char x1_ethNameVX02Text[8] = "VX-02";

const char x1_ethNameVX01Text[8] = "VX-01";

const char x1_ethNameMaryText[8] = "Mary";

const char x1_ethNameVirgilText[8] = "Virgil";

const char x1_ethNameJrText[8] = "Jr.";

const char x1_ethNameMOMOText[8] = "MOMO";

const char x1_ethNameZiggurat8Text[16] = "Ziggurat 8";

const char x1_ethNameShionText[8] = "Shion";

const char x1_ethNameKOSMOSText[8] = "KOS-MOS";

const char x1_ethNameChaosText[8] = "chaos";

const char x1_ethNameZiggyText[8] = "Ziggy";

const char x1_ethNameAG05G06Text[16] = "AG05-G06";

const char x1_ethNameAG04G06Text[16] = "AG04-G06";

const char x1_ethNameAG04G05Text[16] = "AG04-G05";

const char x1_ethNameAG02G06Text[16] = "AG02-G06";

const char x1_ethNameAG02G05Text[16] = "AG02-G05";

const char x1_ethNameAG02G04Text[16] = "AG02-G04";

const char x1_ethNameAG02G03Text[16] = "AG02-G03";

const char x1_ethNameAGO2G02Text[16] = "AGO2-G02";

const char x1_ethNameVX06G06Text[16] = "VX06-G06";

const char x1_ethNameVX06G05Text[16] = "VX06-G05";

const char x1_ethNameVX4000Text[8] = "VX-4000";

const char x1_ethNameVX06G04Text[16] = "VX06-G04";

const char x1_ethNameVX02G06Text[16] = "VX02-G06";

const char x1_ethNameVX02G05Text[16] = "VX02-G05";

const char x1_ethNameVX02G04Text[16] = "VX02-G04";

const char x1_ethNameVX7000Text[8] = "VX-7000";

const char x1_ethNameVX02G03Text[16] = "VX02-G03";

const char x1_ethNameVX01G06Text[16] = "VX01-G06";

const char x1_ethNameVX01G05Text[16] = "VX01-G05";

const char x1_ethNameVX01G04Text[16] = "VX01-G04";

const char x1_ethNameVX01G03Text[16] = "VX01-G03";

const char x1_ethNameVX01G02Text[16] = "VX01-G02";

const char x1_ethNameVX10000Text[16] = "VX-10000";

const char x1_ethNameVX01G01Text[16] = "VX01-G01";

const char x1_ethNameAG05F06Text[16] = "AG05-F06";

const char x1_ethNameAG04F06Text[16] = "AG04-F06";

const char x1_ethNameAG04F05Text[16] = "AG04-F05";

const char x1_ethNameAG02F06Text[16] = "AG02-F06";

const char x1_ethNameAG02F05Text[16] = "AG02-F05";

const char x1_ethNameAG02F04Text[16] = "AG02-F04";

const char x1_ethNameAG02F03Text[16] = "AG02-F03";

const char x1_ethNameAG02F02Text[16] = "AG02-F02";

const char x1_ethNameVX06F06Text[16] = "VX06-F06";

const char x1_ethNameVX06F05Text[16] = "VX06-F05";

const char x1_ethNameVX06F04Text[16] = "VX06-F04";

const char x1_ethNameVX02F06Text[16] = "VX02-F06";

const char x1_ethNameVX02F05Text[16] = "VX02-F05";

const char x1_ethNameVX02F04Text[16] = "VX02-F04";

const char x1_ethNameVX02F03Text[16] = "VX02-F03";

const char x1_ethNameVX01F06Text[16] = "VX01-F06";

const char x1_ethNameVX01F05Text[16] = "VX01-F05";

const char x1_ethNameVX01F04Text[16] = "VX01-F04";

const char x1_ethNameVX01F03Text[16] = "VX01-F03";

const char x1_ethNameVX01F02Text[16] = "VX01-F02";

const char x1_ethNameVX01F01Text[16] = "VX01-F01";

const char x1_ethNameJpText[8] = "";
