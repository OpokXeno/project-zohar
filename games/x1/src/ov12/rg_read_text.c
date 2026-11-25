/*
 * OV12 original TU 36: 0x00a21c58..0x00a22668 (23 functions)
 */
#include "common.h"
#include "ov12/assert_prog.h"
#include "ov12/rg_error.h"
#include "ov12/rg_filesys.h"
#include "ov12/rg_heap.h"
#include "ov12/rg_read_text.h"
#include "ov12/xrg_filesys_mode.h"

/* Mode for XrgFileSysPushMode: allocate from the RgHeap. */
#define XRG_FILESYS_MODE_HEAP 1

static int _InitReader(RgReadText *pReader, const char *pszName);
static int _IsEOF(RgReadText *pReader);
static char *_SkipWhiteSpace(RgReadText *pReader);
static void _GetString(RgReadText *pReader, char *pszOut, unsigned int nCapacity);
static float _GetFloat(RgReadText *pReader);
static int x1__GetInt(RgReadText *pReader);
static int _GetBool(RgReadText *pReader);

/* Defined at the end of this file: the data directory and the message of the
 * token-capacity assertion. */
extern const char x1_readTextDirectory[];
extern const char x1_readTextAssertCapacityPositive[];

const char x1_readTextAssertReaderNotNil[] = "pReader != NIL";
const char x1_readTextSourcePath[] = "../rg_read_text.euc.c";
const char x1_readTextCurrentOutOfRangeFormat[] = "pCur - pReader->m_pszBuf = %d\npReader->m_nSize = %d\n";
const char x1_readTextAssertCursorNotNil[] = "pCur != NIL";
const char x1_readTextTrueToken[] = "true";
const char x1_readTextOnToken[] = "on";
const char x1_readTextAssertUngetTokenNotNil[] = "pszUngetToken != NIL";
const char x1_readTextDelimiterNotFoundError[0x18] = "not find delimiter";
const char x1_readTextQuestionMarkString[8] = "?";

/* Opens the named file from the data directory into the reader. Returns 0 when it cannot be read. */
static int _InitReader(RgReadText *pReader, const char *pszName) {
    RgFileSysData *pFile;
    unsigned int nSize;
    char *pBuf;

    if (pReader == 0) {
        x1_assert_prog(x1_readTextAssertReaderNotNil, x1_readTextSourcePath, 40);
    }
    x1_XrgFileSysPushMode(XRG_FILESYS_MODE_HEAP);
    pFile = x1_RgFileSysRead(x1_InstanceOfRgFileSys(), pszName, x1_readTextDirectory);
    pReader->m_pFile = pFile;
    x1_XrgFileSysPopMode();
    if (pFile == 0) {
        return 0;
    }
    nSize = pFile->size;
    pBuf = pFile->data;
    pReader->m_pszDelim = 0;
    pReader->m_bUngetPending = RG_UNGET_CLEAR;
    pReader->m_pszBuf = pBuf;
    pReader->m_pszCur = pBuf;
    pReader->m_nSize = nSize;
    return 1;
}

static void _DisposeReader(RgReadText *pReader) {
    RgFileSysData *pFile;

    if (pReader == 0) {
        x1_assert_prog(x1_readTextAssertReaderNotNil, x1_readTextSourcePath, 83);
    }
    pFile = pReader->m_pFile;
    if (pFile != 0) {
        x1_DisposeRgFileSysData_sub(pFile, x1_readTextSourcePath, 85);
    }
}

static int _IsCurOnEOF(RgReadText *pReader, char *pCur) {
    return (unsigned int)(pCur - pReader->m_pszBuf) >= pReader->m_nSize;
}

static int _IsWhiteSpace(unsigned char ch) {
    int isWhiteSpace;

    isWhiteSpace = 0;
    if (ch == ' ' || ch == '\r' || ch == '\n' || ch == '\t') {
        isWhiteSpace = 1;
    }
    return isWhiteSpace;
}

/*
 * Skips white space and '#' comment lines from the cursor. Returns the start of the next
 * token, or 0 at the end of the buffer or at a '%' paragraph delimiter, which is recorded.
 */
static char *_SkipWhiteSpace(RgReadText *pReader) {
    char *pCur;

    pCur = pReader->m_pszCur;
    if (pCur == 0) {
        return 0;
    }
    for (;;) {
        if ((unsigned char)pCur[0] == '#') {
            while (!_IsCurOnEOF(pReader, pCur) && (unsigned char)pCur[0] != '\n') {
                ++pCur;
            }
        }
        while (!_IsCurOnEOF(pReader, pCur) && _IsWhiteSpace((unsigned char)pCur[0])) {
            ++pCur;
        }
        if ((unsigned char)pCur[0] != '#') {
            break;
        }
    }
    if (_IsCurOnEOF(pReader, pCur) || (unsigned char)pCur[0] == '%') {
        if ((unsigned char)pCur[0] == '%') {
            pReader->m_pszDelim = pCur;
        }
        pCur = 0;
    }
    pReader->m_pszCur = pCur;
    return pCur;
}

static void _SetCurrent(RgReadText *pReader, char *pCur) {
    unsigned int nSize;
    unsigned int nOffset;

    nSize = pReader->m_nSize;
    nOffset = pCur - pReader->m_pszBuf;
    if (nSize + 1 < nOffset) {
        x1_RgError(x1_readTextCurrentOutOfRangeFormat, x1_readTextSourcePath, 141, nOffset, nSize);
    }
    pReader->m_pszCur = pCur;
}

static int _IsEOF(RgReadText *pReader) {
    if (pReader->m_bUngetPending != 0) {
        return 0;
    }
    return _SkipWhiteSpace(pReader) == 0;
}

/*
 * Copies the next white-space-delimited token into pszOut, turning '@' into a space.
 * A pending ungotten token is returned first.
 */
static void _GetString(RgReadText *pReader, char *pszOut, unsigned int nCapacity) {
    unsigned char *pCur;

    if (pReader->m_bUngetPending != 0) {
        strcpy(pszOut, pReader->m_szUngetToken);
        pReader->m_bUngetPending = RG_UNGET_CLEAR;
    } else {
        pCur = (unsigned char *)_SkipWhiteSpace(pReader);
        if (pCur == 0) {
            x1_assert_prog(x1_readTextAssertCursorNotNil, x1_readTextSourcePath, 171);
        }
        while (!_IsWhiteSpace(*pCur)) {
            if (nCapacity == 0) {
                x1_assert_prog(x1_readTextAssertCapacityPositive, x1_readTextSourcePath, 173);
            }
            if (*pCur == '@') {
                *pszOut = ' ';
            } else {
                *pszOut = *pCur;
            }
            pszOut++;
            do {
            } while (0);
            pCur++;
            _SetCurrent(pReader, (char *)pCur);
            nCapacity--;
        }
        *pszOut = 0;
    }
}

static float _GetFloat(RgReadText *pReader) {
    char szToken[RG_READ_TEXT_TOKEN_MAX];
    char *pCur;

    pCur = _SkipWhiteSpace(pReader);
    if (pCur == 0) {
        x1_assert_prog(x1_readTextAssertCursorNotNil, x1_readTextSourcePath, 198);
    }
    _GetString(pReader, szToken, RG_READ_TEXT_TOKEN_MAX - 1);
    return ZGS_DOUBLE_TO_FLOAT(atof(szToken));
}

int x1__GetInt(RgReadText *pReader) {
    char szToken[RG_READ_TEXT_TOKEN_MAX];
    char *pCur;

    pCur = _SkipWhiteSpace(pReader);
    if (pCur == 0) {
        x1_assert_prog(x1_readTextAssertCursorNotNil, x1_readTextSourcePath, 208);
    }
    _GetString(pReader, szToken, RG_READ_TEXT_TOKEN_MAX - 1);
    return atoi(szToken);
}

/* Reads a token as a flag: "true" and "on" give 1, any other token gives 0. */
static int _GetBool(RgReadText *pReader) {
    char szToken[RG_READ_TEXT_TOKEN_MAX];
    char *pCur;

    pCur = _SkipWhiteSpace(pReader);
    if (pCur == 0) {
        x1_assert_prog(x1_readTextAssertCursorNotNil, x1_readTextSourcePath, 218);
    }
    _GetString(pReader, szToken, RG_READ_TEXT_TOKEN_MAX - 1);
    if (strcmp(szToken, x1_readTextTrueToken) == 0 || strcmp(szToken, x1_readTextOnToken) == 0) {
        return 1;
    }
    return 0;
}

/* Creates a reader over the named file. Returns 0 when the file cannot be opened. */
RgReadText *x1_CreateRgReadText(const char *pszName) {
    RgReadText *pReader;

    pReader = x1_RgHeapAlloc(x1_InstanceOfRgHeap(), sizeof(RgReadText), x1_readTextSourcePath, 233);
    if (pReader == 0) {
        x1_assert_prog(x1_readTextAssertReaderNotNil, x1_readTextSourcePath, 234);
    }
    if (_InitReader(pReader, pszName) == 0) {
        x1_RgHeapFree(x1_InstanceOfRgHeap(), pReader, x1_readTextSourcePath, 236);
        pReader = 0;
    }
    return pReader;
}

void x1_DisposeRgReadText(RgReadText *pReader) {
    if (pReader == 0) {
        x1_assert_prog(x1_readTextAssertReaderNotNil, x1_readTextSourcePath, 244);
    }
    _DisposeReader(pReader);
    x1_RgHeapFree(x1_InstanceOfRgHeap(), pReader, x1_readTextSourcePath, 246);
}

int x1_RgReadTextIsEOF(RgReadText *pReader) {
    if (pReader == 0) {
        x1_assert_prog(x1_readTextAssertReaderNotNil, x1_readTextSourcePath, 256);
    }
    return _IsEOF(pReader);
}

int x1_RgReadTextIsOnDelimitor(RgReadText *pReader) {
    if (pReader == 0) {
        x1_assert_prog(x1_readTextAssertReaderNotNil, x1_readTextSourcePath, 264);
    }
    return pReader->m_pszDelim != 0;
}

/* Stores a token to be returned by the next get call instead of reading the file. */
void x1_RgReadTextUnget(RgReadText *pReader, char *pszUngetToken) {
    if (pReader == 0) {
        x1_assert_prog(x1_readTextAssertReaderNotNil, x1_readTextSourcePath, 279);
    }
    if (pszUngetToken == 0) {
        x1_assert_prog(x1_readTextAssertUngetTokenNotNil, x1_readTextSourcePath, 280);
    }
    if (strlen(pszUngetToken) != 0) {
        pReader->m_bUngetPending = RG_UNGET_SET;
        strncpy(pReader->m_szUngetToken, pszUngetToken, RG_READ_TEXT_TOKEN_MAX);
        pszUngetToken[RG_READ_TEXT_TOKEN_MAX] = 0;
    }
}

void x1_RgReadTextRewind(RgReadText *pReader) {
    if (pReader == 0) {
        x1_assert_prog(x1_readTextAssertReaderNotNil, x1_readTextSourcePath, 294);
    }
    pReader->m_bUngetPending = RG_UNGET_CLEAR;
    pReader->m_pszDelim = 0;
    pReader->m_pszCur = pReader->m_pszBuf;
}

void x1_RgReadTextGetString(RgReadText *pReader, char *pszOut) {
    if (pReader == 0) {
        x1_assert_prog(x1_readTextAssertReaderNotNil, x1_readTextSourcePath, 306);
    }
    _GetString(pReader, pszOut, RG_READ_TEXT_TOKEN_MAX);
}

float x1_RgReadTextGetFloat(RgReadText *pReader) {
    if (pReader == 0) {
        x1_assert_prog(x1_readTextAssertReaderNotNil, x1_readTextSourcePath, 313);
    }
    return _GetFloat(pReader);
}

int x1_RgReadTextGetInt(RgReadText *pReader) {
    if (pReader == 0) {
        x1_assert_prog(x1_readTextAssertReaderNotNil, x1_readTextSourcePath, 320);
    }
    return x1__GetInt(pReader);
}

int x1_RgReadTextGetBool(RgReadText *pReader) {
    if (pReader == 0) {
        x1_assert_prog(x1_readTextAssertReaderNotNil, x1_readTextSourcePath, 327);
    }
    return _GetBool(pReader);
}

/* Moves the cursor past the current '%' paragraph delimiter. Raises an error when there is none. */
void x1_RgReadTextNextParagraph(RgReadText *pReader) {
    if (pReader == 0) {
        x1_assert_prog(x1_readTextAssertReaderNotNil, x1_readTextSourcePath, 340);
    }
    if (pReader->m_pszDelim == 0) {
        x1_RgError(x1_readTextDelimiterNotFoundError, x1_readTextSourcePath, 344);
    }
    pReader->m_pszCur = pReader->m_pszDelim + 1;
    pReader->m_pszDelim = 0;
}

/*
 * Reads tokens until pszTag is found (and pszSubTag, when given, is the token after it).
 * A paragraph delimiter reached on the way is stepped over. Returns 1 when found, 0 at
 * the end of the file.
 */
int x1_RgReadTextFindParagraph(RgReadText *pReader, const char *pszTag, const char *pszSubTag) {
    char szToken[256];

    if (pReader == 0) {
        x1_assert_prog(x1_readTextAssertReaderNotNil, x1_readTextSourcePath, 357);
    }
    for (;;) {
        if (x1_RgReadTextIsEOF(pReader)) {
            if (!x1_RgReadTextIsOnDelimitor(pReader)) {
                return 0;
            }
            x1_RgReadTextNextParagraph(pReader);
        }
        x1_RgReadTextGetString(pReader, szToken);
        if (strcmp(szToken, pszTag) == 0) {
            if (pszSubTag == 0) {
                return 1;
            }
            x1_RgReadTextGetString(pReader, szToken);
            if (strcmp(szToken, pszSubTag) == 0) {
                return 1;
            }
        }
    }
}

const char x1_readTextDirectory[16] = "data\\nisimori\\";

const char x1_readTextAssertCapacityPositive[16] = "nCapa > 0";
