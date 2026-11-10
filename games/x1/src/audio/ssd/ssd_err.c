#include "ssd/ssd_err.h"
#include "ssd/ssd_init.h"

unsigned int x1_SsdGetCheckSum(const int *data);

int x1_SsdGetFuncErrorCode(void) {
    return x1_SsdWork.errors.function_code;
}

void x1_SsdResetFuncErrorCode(void) {
    x1_SsdWork.errors.function_code = 0;
    x1_SsdWork.errors.warning_code = 0;
}

/* Always returns 0: the music data checksum is not computed. */
int x1_SsdCheckSumMusicData(const void *data) {
    return 0;
}

/* Returns SSD_ERROR_BAD_SIGNATURE or SSD_ERROR_BAD_CHECKSUM for bad data, else 0. */
int x1_SsdCheckData(const void *data, int signature) {
    const int *words = data;

    if (words[0] != signature)
        return SSD_ERROR_BAD_SIGNATURE;
    if (x1_SsdGetCheckSum(words) != 0)
        return SSD_ERROR_BAD_CHECKSUM;
    return 0;
}

/* Sums the words of a block whose byte count is data[2], rounded up to whole words. */
unsigned int x1_SsdGetCheckSum(const int *data) {
    int words_remaining = (data[2] + 3) >> 2;
    unsigned int checksum = 0;

    do {
        checksum += *data++;
    } while (--words_remaining != 0);
    return checksum;
}

/* Records a function error code and detail, prints them and sets the error flag. */
void x1_SsdErrorProc(int code, int detail) {
    x1_SsdWork.errors.function_code = code;
    x1_SsdWork.errors.detail = detail;
    printf("Ssd function error : %d,0x%08x\n", code, detail);
    x1_SsdWork.flags |= SSD_FLAG_ERROR;
}

/* Records a warning code and detail and prints them. */
void x1_SsdWarringProc(int code, int detail) {
    x1_SsdWork.errors.warning_code = code;
    x1_SsdWork.errors.detail = detail;
    printf("Ssd function warning : %d,0x%08x\n", code, detail);
}

/* Records a sequence error code and detail and sets the error flag, without printing. */
void x1_SsdSeqErrorProc(int code, int detail) {
    x1_SsdWork.errors.sequence_code = code;
    x1_SsdWork.errors.detail = detail;
    x1_SsdWork.flags |= SSD_FLAG_ERROR;
}
