#include "common.h"
#include "main/xgl_mc.h"
#include "shared.h"
#include "main/xgl_mc_request.h"
#include "engine/zgs_card.h"
#include "x2_detectors.h"

/* The modes a card file is opened in. */
#define MC_OPEN_READ ZGS_CARD_OPEN_READ
#define MC_OPEN_WRITE_CREATE ZGS_CARD_OPEN_WRITE_CREATE

int x2_xglMcEasyLoad(const char *path, void *buffer, int size) {
    int card_type;
    int result;
    int descriptor;
    int read_result;

    zgs_card_get_info(ZGS_CARD_PORT, 0, 0, &card_type);
    zgs_card_sync(&result);
    if (card_type == 0) {
        return -1;
    }
    if (result < -1) {
        return result;
    }

    zgs_card_open(ZGS_CARD_PORT, path, MC_OPEN_READ);
    zgs_card_sync(&result);
    descriptor = result;
    if (descriptor < 0) {
        /* A save that is not there is not an error (the game asks to learn which slots are used). */
        if (descriptor != ZGS_CARD_NOT_FOUND) {
            x2_detect_save_read_failed(path, size);
        }
        return descriptor;
    }

    zgs_card_read(descriptor, buffer, size);
    zgs_card_sync(&result);
    read_result = result;
    if (read_result < 0) {
        x2_detect_save_read_failed(path, size);
        return read_result;
    }

    zgs_card_close(descriptor);
    zgs_card_sync(&result);
    if (result < 0) {
        x2_detect_save_read_failed(path, size);
        return result;
    }
    return read_result;
}

int x2_xglMcEasySave(const char *path, const void *buffer, int size) {
    int card_type;
    int result;
    int descriptor;

    zgs_card_get_info(ZGS_CARD_PORT, 0, 0, &card_type);
    zgs_card_sync(&result);
    if (result < -1 || card_type == 0) {
        return -1;
    }

    zgs_card_open(ZGS_CARD_PORT, path, MC_OPEN_WRITE_CREATE);
    zgs_card_sync(&result);
    descriptor = result;
    if (descriptor < 0) {
        return -1;
    }

    zgs_card_write(descriptor, buffer, size);
    zgs_card_sync(&result);
    if (result < 0) {
        return -1;
    }

    zgs_card_close(descriptor);
    zgs_card_sync(&result);
    return result >= 0 ? 0 : -1;
}

/* Memory-card init: the card (x2_xglMcCardInit), the request reset (xglMcReset), then the save buffer clear. Called from
 * InitializeSystem. */
void x2_xglMcInitial(void) {
    x2_xglMcCardInit();
    x2_xglMcReset();
    memset(&x2_SaveData, 0, sizeof(x2_SaveData));
}
