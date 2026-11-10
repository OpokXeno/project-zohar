#ifndef INCLUDE_OV12_XRG_CDREAD_H
#define INCLUDE_OV12_XRG_CDREAD_H

/* Sectors on the disc are 2048 bytes; file buffers round up to whole sectors. */
#define XRG_CD_SECTOR_SIZE 0x800

/* Functions and data used by other translation units. */
int x1_XrgCdFileSize(const char *pszName);
int x1_XrgCdFileRead(const char *pszName, void *pBuf);
int x1_XrgCdFileAlignmentSize(int uSize);
char *x1__GetLocalPath(void);

#endif /* INCLUDE_OV12_XRG_CDREAD_H */
