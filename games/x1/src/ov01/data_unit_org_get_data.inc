/*
 * OV01 TU 5 .data and const tables: the name tables, the think and map
 * tables, the position and the stat-file tables. Definitions stay in their
 * original order. The types XtxFileEntry, PosTblEntry, ThinkMapTable and
 * SpecTable are the TU-local declarations in the main file.
 */
extern char x1_unitOrgDataYamamotoMotText[];
extern char x1_unitOrgBinText[];
extern char x1_unitOrgDataYamamotoMapText[];
extern char x1_unitOrgMapText[];
extern char x1_unitOrgDataYamamotoThinkText[];
extern char x1_unitOrgThinkText[];
extern char x1_unitOrgDataYamamotoStatStatXtxText[];
extern char x1_unitOrgDataYamamotoStatManuXtxText[];
extern char x1_unitOrgDataYamamotoStatCurXtxText[];
static const char *motNameBase = x1_unitOrgDataYamamotoMotText;
static const char *motNameExt = x1_unitOrgBinText;
static const char *mapNameBase = x1_unitOrgDataYamamotoMapText;
static const char *mapNameExt = x1_unitOrgBinText;
static const char *mapName = x1_unitOrgMapText;
static const char *thinkNameBase = x1_unitOrgDataYamamotoThinkText;
static const char *thinkNameExt = x1_unitOrgBinText;
static const char *thinkName = x1_unitOrgThinkText;
/* Destination addresses dataFileLoadNB reads the stat XTX files into (main RAM,
 * not CD sectors). */
#define YAMAMOTO_STAT_STAT_XTX_ADDRESS 0x01B13800
#define YAMAMOTO_STAT_MANU_XTX_ADDRESS 0x01B09800
#define YAMAMOTO_STAT_CUR_XTX_ADDRESS 0x01B04000
static XtxFileEntry xtxFile[4] = {
    { x1_unitOrgDataYamamotoStatStatXtxText, YAMAMOTO_STAT_STAT_XTX_ADDRESS },
    { x1_unitOrgDataYamamotoStatManuXtxText, YAMAMOTO_STAT_MANU_XTX_ADDRESS },
    { x1_unitOrgDataYamamotoStatCurXtxText, YAMAMOTO_STAT_CUR_XTX_ADDRESS },
    { 0, 0 }
};

static unsigned short xtxAdr[0x13] = {
    0x3800, 0x3AE0, 0x3908, 0x3AE4, 0x38C0, 0x3AF4, 0x38D0,
    0x3AE4, 0x3840, 0x3AF0, 0x3AD4, 0x3880, 0x3AD0, 0x3800,
    0x3840, 0x3800, 0x3820, 0x3840, 0x3828
};

/* The position table's Vector4 and line fields are consumed by the TU and unit_cmd. */
static PosTblEntry posTbl[36] = {
    { {0.0f, 0.0f, 0.0f, 1.0f}, 0 },
    { {2.0f, 0.0f, 2.0f, 1.0f}, 1 },
    { {2.0f, 0.0f, 0.0f, 1.0f}, 1 },
    { {2.0f, 0.0f, -2.0f, 1.0f}, 1 },
    { {4.0f, 0.0f, 2.0f, 1.0f}, 2 },
    { {4.0f, 0.0f, 0.0f, 1.0f}, 2 },
    { {4.0f, 0.0f, -2.0f, 1.0f}, 2 },
    { {5.0f, 0.0f, -4.0f, 1.0f}, 0 },
    { {6.0f, 0.0f, 0.0f, 1.0f}, 0 },
    { {5.0f, 0.0f, 4.0f, 1.0f}, 0 },
    { {2.0f, 0.0f, -3.0f, 1.0f}, 1 },
    { {2.0f, 0.0f, -2.0f, 1.0f}, 1 },
    { {2.0f, 0.0f, -1.0f, 1.0f}, 1 },
    { {2.0f, 0.0f, 0.0f, 1.0f}, 1 },
    { {2.0f, 0.0f, 1.0f, 1.0f}, 1 },
    { {2.0f, 0.0f, 2.0f, 1.0f}, 1 },
    { {2.0f, 0.0f, 3.0f, 1.0f}, 1 },
    { {3.0f, 0.0f, -4.0f, 1.0f}, 2 },
    { {3.0f, 0.0f, 4.0f, 1.0f}, 2 },
    { {4.0f, 0.0f, -2.0f, 1.0f}, 2 },
    { {4.0f, 0.0f, 0.0f, 1.0f}, 2 },
    { {4.0f, 0.0f, 2.0f, 1.0f}, 2 },
    { {5.0f, 0.0f, -5.0f, 1.0f}, 3 },
    { {5.0f, 0.0f, 5.0f, 1.0f}, 3 },
    { {6.0f, 0.0f, 0.0f, 1.0f}, 3 },
    { {8.0f, 0.0f, -3.0f, 1.0f}, 4 },
    { {8.0f, 0.0f, 0.0f, 1.0f}, 4 },
    { {8.0f, 0.0f, 3.0f, 1.0f}, 4 },
    { {14.0f, 0.0f, 0.0f, 1.0f}, 5 },
    { {7.0f, 0.0f, -5.0f, 1.0f}, 4 },
    { {7.0f, 0.0f, 5.0f, 1.0f}, 4 },
    { {13.0f, 0.0f, -9.0f, 1.0f}, 5 },
    { {13.0f, 0.0f, 9.0f, 1.0f}, 5 },
    { {9.0f, 0.0f, -9.0f, 1.0f}, 4 },
    { {9.0f, 0.0f, 9.0f, 1.0f}, 4 },
    { {18.0f, 0.0f, 0.0f, 1.0f}, 5 }
};

/* These lookup arrays translate game character, width and think-file ids. */
static short widChgTbl[116] = {
     0x3000, 0x3000, 0x3000, 0x3000, 0x3000, 0x3000, 0x3000, 0x3000, 0x3000, 0x3000, 0x3000, 0x3801,
     0x3001, 0x3002, 0x3003, 0x3004, 0x3005, 0x3006, 0x3007, 0x3000, 0x3008, 0x3009, 0x300A, 0x3000,
     0x3101, 0x3102, 0x3103, 0x3104, 0x3105, 0x3106, 0x3107, 0x3108, 0x3109, 0x310A, 0x310B, 0x310C,
     0x310D, 0x310E, 0x310F, 0x3110, 0x3111, 0x3201, 0x3202, 0x3203, 0x3204, 0x3205, 0x3301, 0x3302,
     0x3303, 0x3304, 0x3305, 0x3306, 0x3307, 0x3308, 0x3000, 0x3000, 0x3000, 0x3401, 0x3402, 0x3403,
     0x3404, 0x3405, 0x3000, 0x3000, 0x3000, 0x3000, 0x3000, 0x3000, 0x3000, 0x3501, 0x3000, 0x3601,
     0x3602, 0x3603, 0x3608, 0x3605, 0x3606, 0x3607, 0x3604, 0x3609, 0x360A, 0x360B, 0x360C, 0x360D,
     0x360E, 0x360F, 0x3610, 0x3613, 0x3614, 0x3615, 0x3616, 0x3617, 0x3618, 0x3619, 0x361A, 0x361B,
     0x361C, 0x361D, 0x361E, 0x361F, 0x3620, 0x3623, 0x3624, 0x3625, 0x3626, 0x3628, 0x3629, 0x362A,
     0x362B, 0x362C, 0x362D, 0x362E, 0x362F, 0x3630, 0x3631, 0x3701
 };
 
static short cidChgTbl[196] = {
     0x0000, 0x0003, 0x0002, 0x0001, 0x0007, 0x0006, 0x0004, 0x0005, 0x0000, 0x0000, 0x0110, 0x0000,
     0x0000, 0x0000, 0x0000, 0x0000, 0x0000, 0x2001, 0x2002, 0x2003, 0x2004, 0x2005, 0x2006, 0x2101,
     0x2102, 0x2103, 0x2104, 0x2105, 0x0000, 0x2201, 0x0000, 0x0000, 0x0000, 0x020E, 0x4001, 0x4002,
     0x4003, 0x4004, 0x4005, 0x4006, 0x4007, 0x4008, 0x4009, 0x400A, 0x400B, 0x400C, 0x400D, 0x400E,
     0x400F, 0x4010, 0x4011, 0x4012, 0x4013, 0x4014, 0x4015, 0x4016, 0x4017, 0x4018, 0x4019, 0x4001,
     0x4002, 0x4003, 0x4037, 0x4501, 0x4502, 0x4503, 0x4504, 0x4505, 0x4506, 0x4801, 0x4802, 0x4803,
     0x4601, 0x4701, 0x4702, 0x4703, 0x4704, 0x4101, 0x4102, 0x4103, 0x4104, 0x4105, 0x4106, 0x4107,
     0x4108, 0x4109, 0x410A, 0x410B, 0x410C, 0x410D, 0x410E, 0x4201, 0x4202, 0x4203, 0x4204, 0x4205,
     0x4206, 0x4401, 0x4402, 0x4403, 0x4404, 0x4405, 0x4406, 0x4407, 0x4301, 0x4302, 0x4303, 0x4304,
     0x4305, 0x4306, 0x4307, 0x4102, 0x4102, 0x4106, 0x4006, 0x4501, 0x4701, 0x4702, 0x0000, 0x0000,
     0x0000, 0x0000, 0x0000, 0x0000, 0x0000, 0x0000, 0x0000, 0x0000, 0x0000, 0x0000, 0x0000, 0x0000,
     0x0000, 0x0000, 0x0000, 0x0000, 0x0000, 0x0000, 0x0000, 0x0000, 0x0000, 0x0000, 0x0000, 0x0000,
     0x0000, 0x0000, 0x4701, 0x4701, 0x4701, 0x4701, 0x4701, 0x4F01, 0x4F02, 0x4F03, 0x4F04, 0x4F05,
     0x4F06, 0x4F07, 0x4F08, 0x4F09, 0x4F0A, 0x4F0B, 0x4F0C, 0x4F0D, 0x4F0E, 0x4F0F, 0x4F10, 0x4F11,
     0x4F12, 0x4F13, 0x4F14, 0x4F15, 0x4F16, 0x4F17, 0x4F18, 0x4F19, 0x4F1A, 0x4F1B, 0x4F1C, 0x4F1D,
     0x4F1E, 0x4F1F, 0x4F20, 0x4F21, 0x4F03, 0x4F04, 0x4F14, 0x4F22, 0x4F23, 0x4F24, 0x4F25, 0x4F26,
     0x4F27, 0x4F28, 0x4F29, 0x0000
 };

static const char *motFile[303] = { x1_unitOrgChaoText, x1_unitOrgKosmText, x1_unitOrgShioText, x1_unitOrgShitText, x1_unitOrgZiggText, x1_unitOrgMomoText, x1_unitOrgJrText, x1_unitOrgCeciText, x1_unitOrgCathText, x1_unitOrgVirgText, x1_unitOrgChaoText, x1_unitOrgChaoText, 0, 0, 0, 0, x1_unitOrgVx01Text, x1_unitOrgVx02Text, x1_unitOrgVx03Text, x1_unitOrgVx04Text, x1_unitOrgVx05Text, x1_unitOrgVx06Text, x1_unitOrgAg01Text, x1_unitOrgAg02Text, x1_unitOrgAg03Text, x1_unitOrgAg04Text, x1_unitOrgAg05Text, x1_unitOrgAg05Text, x1_unitOrgUknText, 0, 0, 0, x1_unitOrgSldText, x1_unitOrgGuno001Text, x1_unitOrgGuno002Text, x1_unitOrgGuno003Text, x1_unitOrgGuno004Text, x1_unitOrgGuno005Text, x1_unitOrgGuno006Text, x1_unitOrgGuno007Text, x1_unitOrgGuno008Text, x1_unitOrgGuno009Text, x1_unitOrgGuno010Text, x1_unitOrgGuno011Text, x1_unitOrgGuno012Text, x1_unitOrgGuno013Text, x1_unitOrgGuno014Text, x1_unitOrgGuno015Text, x1_unitOrgGuno016Text, x1_unitOrgGuno017Text, x1_unitOrgGuno018Text, x1_unitOrgGuno019Text, x1_unitOrgGuno020Text, x1_unitOrgGuno021Text, x1_unitOrgGuno022Text, x1_unitOrgGuno023Text, x1_unitOrgGuno024Text, x1_unitOrgGuno025Text, x1_unitOrgGuno001Text, x1_unitOrgGuno002Text, x1_unitOrgGuno003Text, x1_unitOrgGuno114Text, x1_unitOrgFema001Text, x1_unitOrgFema002Text, x1_unitOrgFema003Text, x1_unitOrgFema004Text, x1_unitOrgFema005Text, x1_unitOrgFema006Text, x1_unitOrgFere001Text, x1_unitOrgFere002Text, x1_unitOrgFere003Text, x1_unitOrgFero001Text, x1_unitOrgFeso001Text, x1_unitOrgFeso002Text, x1_unitOrgFeso003Text, x1_unitOrgFeso004Text, x1_unitOrgUtma001Text, x1_unitOrgUtma002Text, x1_unitOrgUtma003Text, x1_unitOrgUtma004Text, x1_unitOrgUtma005Text, x1_unitOrgUtma006Text, x1_unitOrgUtma007Text, x1_unitOrgUtma008Text, x1_unitOrgUtma009Text, x1_unitOrgUtma010Text, x1_unitOrgUtma011Text, x1_unitOrgUtma012Text, x1_unitOrgUtma013Text, x1_unitOrgUtma014Text, x1_unitOrgUtre001Text, x1_unitOrgUtre002Text, x1_unitOrgUtre003Text, x1_unitOrgUtre004Text, x1_unitOrgUtre005Text, x1_unitOrgUtre006Text, x1_unitOrgUtro001Text, x1_unitOrgUtro002Text, x1_unitOrgUtro003Text, x1_unitOrgUtro004Text, x1_unitOrgUtro005Text, x1_unitOrgUtro006Text, x1_unitOrgUtro007Text, x1_unitOrgUtso001Text, x1_unitOrgUtso002Text, x1_unitOrgUtso003Text, x1_unitOrgUtso004Text, x1_unitOrgUtso005Text, x1_unitOrgUtso006Text, x1_unitOrgUtso007Text, x1_unitOrgUtma002Text, x1_unitOrgUtma002Text, x1_unitOrgUtma006Text, x1_unitOrgGuno006Text, x1_unitOrgFema001Text, x1_unitOrgFeso001Text, x1_unitOrgFeso002Text, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, x1_unitOrgFeso001Text, x1_unitOrgFeso001Text, x1_unitOrgFeso001Text, x1_unitOrgFeso001Text, x1_unitOrgFeso001Text, x1_unitOrgBoss001Text, x1_unitOrgBoss002Text, x1_unitOrgBoss003Text, x1_unitOrgBoss004Text, x1_unitOrgBoss005Text, x1_unitOrgBoss006Text, x1_unitOrgBoss007Text, x1_unitOrgBoss008Text, x1_unitOrgBoss009Text, x1_unitOrgBoss010Text, x1_unitOrgBoss011Text, x1_unitOrgBoss012Text, x1_unitOrgBoss013Text, x1_unitOrgBoss014Text, x1_unitOrgBoss015Text, x1_unitOrgBoss016Text, x1_unitOrgBoss017Text, x1_unitOrgBoss018Text, x1_unitOrgBoss019Text, x1_unitOrgBoss020Text, x1_unitOrgBoss021Text, x1_unitOrgBoss022Text, x1_unitOrgBoss023Text, x1_unitOrgBoss024Text, x1_unitOrgBoss025Text, x1_unitOrgBoss026Text, x1_unitOrgBoss027Text, x1_unitOrgBoss028Text, x1_unitOrgBoss029Text, x1_unitOrgBoss030Text, x1_unitOrgBoss031Text, x1_unitOrgBoss032Text, x1_unitOrgBoss033Text, x1_unitOrgBoss003Text, x1_unitOrgBoss004Text, x1_unitOrgBoss020Text, x1_unitOrgSkjJr1Text, x1_unitOrgSkjJr2Text, x1_unitOrgSkjMomo1Text, x1_unitOrgSkjShion1Text, x1_unitOrgSkjShion2Text, x1_unitOrgSkjShion3Text, x1_unitOrgSkjShion4Text, x1_unitOrgSkjKosmos1Text, x1_unitOrgChaoSp1Text, x1_unitOrgChaoSp2Text, x1_unitOrgChaoSp3Text, x1_unitOrgChaoSp4Text, x1_unitOrgChaoSp5Text, x1_unitOrgChaoSp6Text, x1_unitOrgChaoSp7Text, x1_unitOrgChaoSp8Text, x1_unitOrgKosmSp1Text, x1_unitOrgKosmSp2Text, x1_unitOrgKosmSp3Text, x1_unitOrgKosmSp4Text, x1_unitOrgKosmSp5Text, x1_unitOrgKosmSp6Text, x1_unitOrgKosmSp7Text, x1_unitOrgShioSp1Text, x1_unitOrgShioSp2Text, x1_unitOrgShioSp3Text, x1_unitOrgShioSp4Text, x1_unitOrgShioSp5Text, x1_unitOrgShioSp6Text, x1_unitOrgShioSp7Text, x1_unitOrgShioSp8Text, x1_unitOrgShitSp1Text, x1_unitOrgShitSp2Text, x1_unitOrgShitSp3Text, x1_unitOrgShitSp4Text, x1_unitOrgShitSp5Text, x1_unitOrgShitSp6Text, x1_unitOrgShitSp7Text, x1_unitOrgShitSp8Text, x1_unitOrgZiggSp1Text, x1_unitOrgZiggSp2Text, x1_unitOrgZiggSp3Text, x1_unitOrgZiggSp4Text, x1_unitOrgZiggSp5Text, x1_unitOrgZiggSp6Text, x1_unitOrgZiggSp7Text, x1_unitOrgMomoSp1Text, x1_unitOrgMomoSp2Text, x1_unitOrgMomoSp3Text, x1_unitOrgMomoSp4Text, x1_unitOrgMomoSp5Text, x1_unitOrgMomoSp6Text, x1_unitOrgMomoSp7Text, x1_unitOrgMomoSp8Text, x1_unitOrgJrSp1Text, x1_unitOrgJrSp2Text, x1_unitOrgJrSp3Text, x1_unitOrgJrSp4Text, x1_unitOrgJrSp5Text, x1_unitOrgJrSp6Text, x1_unitOrgJrSp7Text, x1_unitOrgJrSp8Text, x1_unitOrgKosmWp1Text, x1_unitOrgKosmWp2Text, x1_unitOrgKosmWp3Text, x1_unitOrgKosmWp4Text, x1_unitOrgKosmWp5Text, x1_unitOrgKosmWp6Text, x1_unitOrgZiggWp1Text, x1_unitOrgZiggWp2Text, x1_unitOrgZiggWp3Text, x1_unitOrgZiggWp4Text, x1_unitOrgSut0Text, x1_unitOrgAx0Text, x1_unitOrgBd0Text, x1_unitOrgBd1Text, x1_unitOrgBdf0Text, x1_unitOrgHg0Text, x1_unitOrgHg1Text, x1_unitOrgHmr0Text, x1_unitOrgHmr1Text, x1_unitOrgHmr2Text, x1_unitOrgMg0Text, x1_unitOrgMg1Text, x1_unitOrgRf0Text, x1_unitOrgRf1Text, x1_unitOrgRf2Text, x1_unitOrgBam0Text, x1_unitOrgBs0Text, x1_unitOrgLsr0Text, x1_unitOrgPbk0Text, x1_unitOrgFl0Text, x1_unitOrgGnd0Text, x1_unitOrgGlg0Text, x1_unitOrgHb0Text, x1_unitOrgMsp0Text, x1_unitOrgMsp2Text, x1_unitOrgBl0Text, x1_unitOrgCb0Text, x1_unitOrgEac0Text, x1_unitOrgBp0Text, x1_unitOrgLgc0Text, x1_unitOrgAmp2Text, x1_unitOrgShb0Text, x1_unitOrgFsd0Text, x1_unitOrgVsd0Text, x1_unitOrgBbc0Text, x1_unitOrgEad0Text, x1_unitOrgEcm1Text, x1_unitOrgEcm2Text, x1_unitOrgSmp1Text, x1_unitOrgWir0Text, x1_unitOrgSol0Text, x1_unitOrgDef0Text, x1_unitOrgGlg0Text, x1_unitOrgHb0Text, x1_unitOrgMsp2Text };
 
/* The indexed special-base fields continue at the next original data symbol. */
static ThinkMapTable thinkMapTbl = {
    { 0x00000000, 0x00000024, 0x00000026, 0x00000027, 0x00000028, 0x00000029, 0x0000002F, 0x00000030, 0x00000032, 0x00000036, 0x00000039, 0x0000044C, 0x0000044D, 0x0000044F, 0x00000450, 0x00000451, 0x00000075, 0x00000076, 0x00000077, 0x0000007A, 0x0000007B, 0x000005DE, 0x000005DF, 0x000005E0, 0x000005E1, 0x000005E4, 0x000006A4, 0x000006A5, 0x000006A6, 0x000006A7, 0x000006A8, 0x000006A9, 0x000006AA, 0x000006AB, 0x000006AD, 0x000006AE, 0x000006AF, 0x000004B2, 0x000004B3, 0x000004B7, 0x000004BB, 0x000004BC, 0x000004BD, 0x000004BE, 0x000004BF, 0x000004C0, 0x000004C2, 0x000004C3, 0x000004CE, 0x00000523, 0x00000524, 0x00000525, 0x00000526, 0x00000527, 0x00000528, 0x00000529, 0x0000052A, 0x00000384, 0x00000385, 0x00000386, 0x00000387, 0x00000388, 0x00000389, 0x0000038A, 0x0000038B, 0x0000038C, 0x0000038D, 0x00000390, 0x00000324, 0x00000329, 0x0000032B, 0x0000032C, 0x0000032D, 0x0000032E, 0x0000032F, 0x00000579, 0x0000057B, 0x00000580, 0x00000581, 0x00000582, 0x00000583, 0x00000584, 0x00000585, 0x00000589, 0x0000058A, 0x0000058B, 0x0000058D, 0x0000058F, 0x00000331, 0x00000517, 0x00000037, 0x00000327, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000 },
};

static SpecTable specTbl = {
    { 0x0000002D, 0x00000035, 0x0000003C, 0x00000044, 0x0000004C, 0x00000053, 0x0000005B, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000 },
    { 0x00000000 }
};
 
/* Error and file-name messages from this TU's original rodata. */
static const char unitOrgDataSpecLearnSetErrText[] = "** dataSpecLearnSet: err %d\n";
static const char unitOrgDataSpecLearnGetErrText[] = "** dataSpecLearnGet: err %d\n";
static const unsigned char unitOrgDataCidGetErrText[] = "** dataCidGet: err %d\n";
static const unsigned char unitOrgDataWidGetErrText[] = "** dataWidGet: err %d";
static const char unitOrgNBreadErrText[] = "** NBread: err %d\n";
static const char unitOrgNBreadEndText[] = "** NBread: end %d *\n";
static const char unitOrgDataUnitFileLoadErrText[] = "** dataUnitFileLoad: err\n";
static const char unitOrgDataChildActorCreateErrText[] = "** dataChildActorCreate: err\n";
static const char unitOrgDataXtxAdrGetErrText[] = "** dataXtxAdrGet: err %d\n";
static const char unitOrgDataYamamotoBatdatBinText[] = "data\\yamamoto\\batdat.bin";
static const char unitOrgJpText[] = "%03d";
static const char unitOrgDataMapLoadErrText[] = "** dataMapLoad: err -> %d\n";
