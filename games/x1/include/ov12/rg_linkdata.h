#ifndef INCLUDE_OV12_RG_LINKDATA_H
#define INCLUDE_OV12_RG_LINKDATA_H

/* A link-data archive reader; it holds only the archive buffer InitRgLinkData is given. */
typedef struct RgLinkData RgLinkData;
struct RgLinkData {
    void *buf; /* +0x00 */
};

/* Functions and data used by other translation units. */
void x1_InitRgLinkData(RgLinkData *pAna, void *pBuf);
int x1_RgLinkDataMatchDataName(RgLinkData *pAna, const char *name);
unsigned int x1_RgLinkDataVersion(RgLinkData *pAna);
unsigned int x1_RgLinkDataTime(RgLinkData *pAna);
unsigned int x1_RgLinkDataNumOfData(RgLinkData *pAna);
char *x1_RgLinkDataGetName(RgLinkData *pAna, unsigned int nIndex);
unsigned int x1_RgLinkDataGetSize(RgLinkData *pAna, const char *name);
void *x1_RgLinkDataGet(RgLinkData *pAna, const char *name);
void *x1_RgLinkDataFindExt(RgLinkData *pAna, const char *ext);
void *x1_RgLinkDataGetIndex(RgLinkData *pAna, int index);

#endif /* INCLUDE_OV12_RG_LINKDATA_H */
