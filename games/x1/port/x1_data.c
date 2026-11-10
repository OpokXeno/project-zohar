/* Data of the game that needs a home outside the file that held it: data that the recovered
 * sources declare but never define (the original link placed it), and data whose defining
 * file is deleted by the port. Each item has the type of the module that owns it. */
#include "shared.h"
#include "main/xgl_pad.h"

/* The two controller records, owned by the pad module (src/main/xgl_pad.c). They were
 * defined in the file of the packet transfer code, which the port deletes. Other files
 * declare their own views of the same records. */
XglPadRecord x1_PadData[2];
