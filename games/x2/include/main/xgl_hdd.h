#ifndef INCLUDE_MAIN_XGL_HDD_H
#define INCLUDE_MAIN_XGL_HDD_H

/* Functions of src/main/xgl_hdd.c that other files call. */

/* xglHddActivate: with this bit the new state is set without xglCdArcCheck. */
#define HDD_ACTIVATE_NO_ARC_CHECK 0x100

/* The header of the card data image: the begin and end of the transferred
 * payload (carddata.new). */
struct HddTransferInfo {
    int unmodeled_00;
    int begin;
    int end;
};

struct HddSaveImage;

/* The save request: xglHddMcCheck/xglHddMcCreate read it through
 * `transfer`, which file.c fills with its card data buffer. */
struct HddCheckState {
    int saveNumber; /* the save number (-1 for none) */
    union {
        unsigned char *bytes;         /* file.c: the card data buffer it hands in */
        unsigned char **files;        /* yajima_test: its table of card file buffers */
        struct HddTransferInfo *info; /* xgl_hdd: the begin/end transfer header */
        struct HddSaveImage *image;   /* xgl_hdd: the whole saved image, header first */
    } transfer;
    int dataSize;
};

struct HddExistRequest {
    int saveNumber;
    unsigned char *found;
};

struct HddLoadRequest {
    int saveNumber;
    void *data;
    int size;
};

struct HddSaveRequest {
    int saveNumber;
    const void *data;
    int size;
};

/* The progress callback of xglHddInstall: a stage (0 or more) or a failure (negative
 * HDD_INSTALL_FAIL_*), an offset and the param xglHddInstall was given. A nonzero return is the
 * caller's request to stop. */
typedef int HddInstallCallback(int stage, int offset, void *param);

int x2_xglHddActivate(int state);
int x2_xglHddCheck2(void);
void x2_xglHddErrorScreen(void);
int x2_xglHddInstall(HddInstallCallback *callback, void *param);
int x2_xglHddUninstall(void);
int x2_xglHddMount(void);
int x2_xglHddCheck(void);
int x2_xglHddMcExist(struct HddExistRequest *request);
int x2_xglHddMcLoad(void *save);
int x2_xglHddMcSave(const struct HddSaveRequest *save);
int x2_xglHddMcCreate(struct HddCheckState *state);

#endif /* INCLUDE_MAIN_XGL_HDD_H */
