#include "common.h"
#include "x2_host.h"
#include "main/cfeFileControl.h"
#include "main/xgl_debug_file.h"
#include "main/assert_fail.h"



/* pFileTemp: the text buffer the log lines are appended to. */
extern char *x2_cfeFileTemp;

/* The assert texts "pFileTemp" and "size < MAX_OF_FILESIZE", and the source file name. */
#define MAX_OF_FILESIZE 0x60000

/* Closes a descriptor: a thin wrapper over x2_host_close. */
void x2_cfeFileClose(int fd) {
    x2_host_close(fd);
}

/* Returns the pFileTemp buffer (cfeFileTemp). */
char *x2_cfeFileTempGet(void) {
    return x2_cfeFileTemp;
}

extern int x2_cfeFileLogIndent;
void x2_cfeFileLogIndentSet(int indent);

/* Sets pFileTemp to buffer, clears size bytes of it and resets the log indent to 0. */
void x2_cfeFileTempInit(char *buffer, int size) {
    x2_cfeFileTemp = buffer;
    memset(buffer, 0, size);
    x2_cfeFileLogIndentSet(0);
}

/* Sets the log indent level. */
void x2_cfeFileLogIndentSet(int indent) {
    x2_cfeFileLogIndent = indent;
}

/* Adds `delta` to the log indent level (cfeFileLogIndent), never below 0. */
void x2_cfeFileLogIndentAdd(int delta) {
    int total;

    total = x2_cfeFileLogIndent + delta;
    x2_cfeFileLogIndent = total;
    if (total < 0) {
        x2_cfeFileLogIndent = 0;
    }
}

/* The indent string the log repeats per level. */
extern const char *x2_cfeFileLogIndentStr;

/* Appends `count` copies of the indent string cfeFileLogIndentStr to pFileTemp. */
void x2_cfeFileLogWriteIndent(int count) {
    int remaining;

    if (count > 0) {
        remaining = count;
        do {
            remaining -= 1;
            strcat(x2_cfeFileTemp, x2_cfeFileLogIndentStr);
        } while (remaining != 0);
    }
}

/* The line cfeFileLogf formats before it appends it (the original used the 16 KiB scratchpad). */
static char cfeFileLogLine[0x4000];

/* Log line: formats into cfeFileLogLine, appends the indent, then the text to pFileTemp.
   Does nothing when pFileTemp is null. */
void x2_cfeFileLogf(const char *format, ...) {
    va_list args;

    va_start(args, format);
    if (x2_cfeFileTemp != 0) {
        vsprintf(cfeFileLogLine, format, args);
        x2_cfeFileLogWriteIndent(x2_cfeFileLogIndent);
        strcat(x2_cfeFileTemp, cfeFileLogLine);
    }
    va_end(args);
}

/* Writes the NUL-terminated pFileTemp text to the file `name`. */
int x2_cfeFileTempWrite(const char *name) {
    if (x2_cfeFileTemp == 0) {
        x2_assertFailed("pFileTemp", "../cfeFileControl.euc.c", 140);
    }
    return x2_xglDebFileWrite(name, x2_cfeFileTemp, strlen(x2_cfeFileTemp) + 1);
}

/* Reads the file `name` into pFileTemp, stores the buffer in *buffer and returns the size. */
int x2_cfeFileTempRead(const char *name, char **buffer) {
    int size;

    if (x2_cfeFileTemp == 0) {
        x2_assertFailed("pFileTemp", "../cfeFileControl.euc.c", 151);
    }
    size = x2_xglDebFileRead(name, x2_cfeFileTemp);
    if (!(size < MAX_OF_FILESIZE)) {
        x2_assertFailed("size < MAX_OF_FILESIZE", "../cfeFileControl.euc.c", 154);
    }
    *buffer = x2_cfeFileTemp;
    return size;
}

/* Opens a block in the log: writes "{" at the current indent, then indents one level. */
void x2_cfeFileLogBlockBegin(void) {
    x2_cfeFileLogf("{\n");
    x2_cfeFileLogIndentAdd(1);
}

/* Closes a block in the log: unindents one level, then writes "}" at that indent. */
void x2_cfeFileLogBlockEnd(void) {
    x2_cfeFileLogIndentAdd(-1);
    x2_cfeFileLogf("}\n");
}

/* Data items of this file: the log indent counter, the indent string pointer (to the "\t" string of main/cfe_init.c's
 * rodata) and the pFileTemp buffer pointer. */
int x2_cfeFileLogIndent = 0;
extern const char x2_cfeFileLogIndentTab[];
const char *x2_cfeFileLogIndentStr = x2_cfeFileLogIndentTab;
char *x2_cfeFileTemp = 0;
