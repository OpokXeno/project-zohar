/* Definitions of external data that the recovered sources declare but never define.
 * In the original program they were placed by the link. Each one is defined here with the
 * type of the module that owns it, as its file is ported. */
#include "shared.h"
#include "main/xgl_pad.h"

/* The two controller records, owned by the pad module (src/main/xgl_pad.c). Other files
 * declare their own views of the same records. */
XglPadRecord x1_PadData[2];
