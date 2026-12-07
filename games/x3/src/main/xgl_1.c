#include "common.h"
#include "main/xgl_dma.h"
#include "shared.h"
#include "gs.h"
#include "main/mcSaveImage.h"
/* The DMAC takes scratchpad addresses (0x7000xxxx) as an offset with the SPR flag in bit 31. */
#define DMA_SPR_ADDRESS_HIGH 0x7000U
#define DMA_SPR_OFFSET_MASK 0x3fffU
#define DMA_SPR_FLAG 0x80000000U
#define DMA_CHCR_STR 0x100
/* D_ENABLEW bit 16 (CPND): holds all DMA transfers while a channel register is written. */
#define D_ENABLE_HOLD 0x10000
#define D_ENABLEW ((volatile u32 *)0x1000f590)
#define D3_CHCR ((volatile u32 *)0x1000b000)
#define D3_MADR ((volatile u32 *)0x1000b010)
#define D3_QWC ((volatile u32 *)0x1000b020)

extern int DIntr(void);
extern int EIntr(void);

/* DMAC channel 4 feeds the IPU (memory to IPU input); its control register takes the transfer mode and start bit. */
#define D4_CHCR ((volatile u32 *)0x1000b400)

extern void xglMcSdkInit(void);
extern void x3_xglMcReset(void);

/* Memory-card start-up (not part of the movie decoder in this file): the SDK init (sceMcInit), the request reset
 * (xglMcReset), then the clear of gSaveImage. */
void x3_xglMcInitial(void) {
    xglMcSdkInit();
    x3_xglMcReset();
    memset(&x3_gSaveImage, 0, sizeof(x3_gSaveImage));
}

/* Starts a DMA from the IPU output (DMAC channel 3) into memory; count is in quadwords. */
int x3_myDmaDirectFromIPU(u32 destAddress, u32 qwordCount) {
    if ((destAddress >> 16) != DMA_SPR_ADDRESS_HIGH)
        *D3_MADR = destAddress;
    else
        *D3_MADR = (destAddress & DMA_SPR_OFFSET_MASK) + DMA_SPR_FLAG;
    *D3_QWC = qwordCount;

    DIntr();
    *D_ENABLEW = *D_ENABLEW | D_ENABLE_HOLD;
    *D3_CHCR = DMA_CHCR_STR;
    *D_ENABLEW = *D_ENABLEW & ~D_ENABLE_HOLD;
    return EIntr();
}

/* Starts or stops the IPU input transfer by writing D4_CHCR with the DMA interrupts held off.
 * Static in this file, as in XS1's xgl_1.c: checkdma's delay-slot filling depends on the
 * definition being in the same translation unit. */
void x3_setD4_CHCR(u32 chcrValue) {
    DIntr();
    *D_ENABLEW = *D_ENABLEW | D_ENABLE_HOLD;
    *D4_CHCR = chcrValue;
    *D_ENABLEW = *D_ENABLEW & ~D_ENABLE_HOLD;
    EIntr();
}

/* DMA tag IDs (bits 28..30 of the tag word): CNT for a count tag, REF for a reference tag.
 * DMA_TAG_ID_CLEAR_MASK clears the ID bits, turning a REF tag into REFE. */
#define DMA_TAG_ID_CNT 0x10000000U
#define DMA_TAG_ID_REF 0x30000000U
#define DMA_TAG_ID_CLEAR_MASK 0x0fffffff

/* DMA tag as the strip packets write it: the tag word, the address and the upper quadword. */
typedef struct XglDmaRefTag {
    unsigned int tag;
    unsigned int address;
    u64 upperQword;
} XglDmaRefTag;

/* GIF tag fields (64-bit view of the tag's low doubleword). */
#define GIF_TAG_EOP 0x8000
#define GIF_TAG_NREG_1 0x1000000000000000
#define GIF_TAG_FLG_IMAGE 0x0800000000000000
/* transMode values: which GS buffer a decoded strip is uploaded to, or memory only. */
#define MOVIE_TRANS_BUFFER_0 0
#define MOVIE_TRANS_BUFFER_1 1
#define MOVIE_TRANS_BITBLTBUF 2
/* A strip is one 16-pixel-high row of macroblocks, each macroblock 16x16 RGBA32 pixels. */
#define MOVIE_MACROBLOCK 16
#define MOVIE_MACROBLOCK_BYTES 0x400
#define MOVIE_MACROBLOCK_QWORDS 0x40
/* GIF packets of the strip upload: A+D settings, then one IMAGE tag per macroblock. */
#define MOVIE_GIF_TAG_AD_2 (GIF_TAG_NREG_1 | GIF_TAG_EOP | 2)
#define MOVIE_GIF_TAG_IMAGE_BLOCK (GIF_TAG_FLG_IMAGE | GIF_TAG_EOP | MOVIE_MACROBLOCK_QWORDS)
#define MOVIE_BITBLTBUF_DBW_512 0x8000000000000
#define MOVIE_TRXREG_MACROBLOCK GS_SET_TRXREG(MOVIE_MACROBLOCK, MOVIE_MACROBLOCK)
/* EE scratchpad RAM; the two strip packet buffers live in it. */
#define SCRATCHPAD_BASE 0x70000000
#define MOVIE_PACKET_ADDRESS_0 (SCRATCHPAD_BASE + 0x40)
#define MOVIE_PACKET_ADDRESS_1 (SCRATCHPAD_BASE + 0x1000)
/* Partial view of the movie work record: only the fields the movie code reads and writes. Offsets are the X3 build's.
 */
/* "ipum" */
#define MOVIE_SIGNATURE_IPUM 0x6d757069

/* Header at the start of a movie source. */
typedef struct XglMovieSourceHeader {
    unsigned int signature; /* +0x00 */
    unsigned char unmodeled_04[4];
    unsigned short width;      /* +0x08 */
    unsigned short height;     /* +0x0a */
    unsigned short frameCount; /* +0x0c */
    unsigned char unmodeled_0e[2];
} XglMovieSourceHeader;

#define MOVIE_DMA_QWORD 16
#define DMA_CHCR_DIR 0x1
#define DMA_CHCR_MOD_CHAIN 0x4
#define MOVIE_D4_CHCR_CHAIN_START (DMA_CHCR_STR | DMA_CHCR_MOD_CHAIN | DMA_CHCR_DIR)
#define MOVIE_D4_CHCR_CHAIN_STOP (DMA_CHCR_MOD_CHAIN | DMA_CHCR_DIR)

typedef struct XglMovieWork {
    unsigned char unmodeled_00[0x3c];
    short width;        /* +0x3c */
    short height;       /* +0x3e */
    short frameCount;   /* +0x40 */
    short currentFrame; /* +0x42 */
    int stripQwords;    /* +0x44: quadwords per strip row */
    int imageQwords;    /* +0x48: quadwords of one decoded frame */
    unsigned char unmodeled_4c[0x40];
    XglMovieSourceHeader *movieSourceHeader; /* +0x8c */
    int movieSourceBytes;                    /* +0x90 */
    unsigned char unmodeled_94;
    unsigned char streamOpen; /* +0x95 */
    unsigned char loop;       /* +0x96 */
    unsigned char unmodeled_97[4];
    unsigned char bitPosition; /* +0x9b */
    unsigned int dmaControl;   /* +0x9c */
    unsigned int dmaAddress;   /* +0xa0 */
    unsigned int dmaQwords;    /* +0xa4 */
    XglDmaRefTag *dmaTag;      /* +0xa8 */
    unsigned char unmodeled_ac[4];
    unsigned int imageAddress[2];    /* +0xb0: the two decoded frame buffers, as DMA addresses */
    x3_u64 *packetAddress[2]; /* +0xb8 */
    unsigned long long bitbltbuf;    /* +0xc0 */
    unsigned char activeBuffer;      /* +0xc8 */
    unsigned char transMode;         /* +0xc9 */
    unsigned char ipuThresholdHigh;  /* +0xca */
    unsigned char ipuThresholdLow;   /* +0xcb */
    unsigned char *decodeBuffer;     /* +0xcc: memory-mode decode buffer; 0 uses the scratchpad */
} XglMovieWork;

extern void cacheWritebackRange(void *start, void *end);

/* Partial view of sRender (the render state): the frame and second page bases the movie strips upload to. */
typedef struct XglRenderBases {
    unsigned char unmodeled_00[0x18];
    unsigned short flip_base; /* +0x18 */
    unsigned char unmodeled_1a[2];
    unsigned short secondFrameBase; /* +0x1c */
} XglRenderBases;

extern XglRenderBases sRender;

/*
 * Builds the GS upload packet for one 16-line strip at row y: an A+D setting block, then one
 * image block per macroblock with its TRXPOS and TRXDIR, closed by a REF tag. Returns the next free packet.
 */
x3_u64 *x3_make_gstrans(XglMovieWork *movie, int stripY) {
    int width = movie->width;
    x3_u64 *packet = movie->packetAddress[movie->activeBuffer];
    unsigned int macroblockAddress = movie->imageAddress[movie->activeBuffer];
    XglDmaRefTag *refTag;
    int x;

    packet[0] = DMA_TAG_ID_CNT | 3;
    packet[2] = MOVIE_GIF_TAG_AD_2;
    packet[3] = GIF_AD;
    packet[1] = 0;
    switch (movie->transMode) {
    case MOVIE_TRANS_BUFFER_0:
    default: packet[4] = ((x3_u64)sRender.flip_base << 37) | MOVIE_BITBLTBUF_DBW_512; break;
    case MOVIE_TRANS_BUFFER_1:
        packet[4] = ((x3_u64)sRender.secondFrameBase << 37) | MOVIE_BITBLTBUF_DBW_512;
        break;
    case MOVIE_TRANS_BITBLTBUF: packet[4] = movie->bitbltbuf; break;
    }
    packet[5] = GS_BITBLTBUF;
    packet[6] = MOVIE_TRXREG_MACROBLOCK;
    packet[7] = GS_TRXREG;
    packet += 8;
    for (x = 0; x < width; x += MOVIE_MACROBLOCK) {
        packet[1] = 0;
        packet[4] = ((x3_u64)x << 32) | ((x3_u64)stripY << 48);
        packet[0] = DMA_TAG_ID_CNT | 4;
        packet[2] = MOVIE_GIF_TAG_AD_2;
        packet[3] = GIF_AD;
        packet[5] = GS_TRXPOS;
        packet[6] = 0;
        packet[7] = GS_TRXDIR;
        packet[8] = MOVIE_GIF_TAG_IMAGE_BLOCK;
        packet[9] = 0;
        packet += 10;
        refTag = (XglDmaRefTag *)packet;
        refTag->address = macroblockAddress;
        macroblockAddress += MOVIE_MACROBLOCK_BYTES;
        refTag->tag = DMA_TAG_ID_REF | MOVIE_MACROBLOCK_QWORDS;
        refTag->upperQword = 0;
        packet += 2;
    }
    ((XglDmaRefTag *)packet)[-1].tag &= DMA_TAG_ID_CLEAR_MASK;
    return packet;
}

int x3_xglMovieIpuReset(void);

/*
 * Opens a movie whose source is in memory: sets the chain DMA when name is null, then checks the
 * "ipum" header and takes the size, frame count and strip sizes. A bad signature shuts the IPU down.
 * This build has no branch that opens a movie by stream name.
 */
int x3_xglMovieOpen(XglMovieWork *movie, const char *streamName) {
    XglMovieSourceHeader *movieHeader;

    if (streamName == 0) {
        movie->dmaControl = MOVIE_D4_CHCR_CHAIN_START;
        movie->dmaAddress = (unsigned int)(movie->movieSourceHeader + 1);
        movie->dmaQwords = (movie->movieSourceBytes - 1) / MOVIE_DMA_QWORD;
        movie->streamOpen = 0;
        movie->dmaTag = 0;
        movie->bitPosition = 0;
    }
    movieHeader = movie->movieSourceHeader;
    if (movieHeader->signature != MOVIE_SIGNATURE_IPUM) {
        x3_xglMovieIpuReset();
        return 1;
    }
    movie->width = movieHeader->width;
    movie->stripQwords = (movie->width >> 4) << 6;
    movie->height = movieHeader->height;
    movie->imageQwords = (movie->height >> 4) * movie->stripQwords;
    movie->frameCount = movieHeader->frameCount;
    movie->currentFrame = 0;
    movie->activeBuffer = 0;
    cacheWritebackRange(movie, movie + 1);
    return 0;
}

/* IPU registers: the command port, the control register (RESET bit) and the sync timeout. */
#define IPU_CMD ((volatile u32 *)0x10002000)
#define IPU_CTRL ((volatile u32 *)0x10002010)
#define IPU_CTRL_RESET 0x40000000
#define IPU_CMD_BCLR 0
#define IPU_SYNC_TIMEOUT 512

extern int sceIpuSync(int id, int timeout);

/* Writes D3_CHCR (the IPU output channel) the same way as setD4_CHCR. Inline: the original has this block in its
 * callers. */
static inline void setD3_CHCR(u32 chcrValue) {
    DIntr();
    *D_ENABLEW = *D_ENABLEW | D_ENABLE_HOLD;
    *D3_CHCR = chcrValue;
    *D_ENABLEW = *D_ENABLEW & ~D_ENABLE_HOLD;
    EIntr();
}

/* IPU and DMAC channel 4 registers the movie decode uses beyond the ones above. */
#define IPU_BP ((volatile u32 *)0x10002020)
#define D4_MADR ((volatile u32 *)0x1000b410)
#define D4_QWC ((volatile u32 *)0x1000b420)
#define D4_TADR ((volatile u32 *)0x1000b430)
/* IPU commands (IPU_CMD bits 28..31) and their fields. */
#define IPU_CMD_IDEC 0x10000000
#define IPU_CMD_FDEC 0x40000000
#define IPU_CMD_SETTH 0x90000000
#define IPU_IDEC_QSC_1 0x10000 /* quantiser step code 1 */
#define IPU_IDEC_DTD_SHIFT 24
#define IPU_CMD_FDEC_BITS(n) (IPU_CMD_FDEC | (n))
/* IPU_BP: the bit position in the current quadword and the quadwords still in the input FIFO. */
#define IPU_BP_QWORDS(bp) ((((bp) >> 16) & 3) + (((bp) >> 8) & 0xf))
#define IPU_BP_BITS(bp) ((bp) & 0x7f)
#define MOVIE_POLL_LIMIT 0xFFFFFF
#define MOVIE_TRANS_MEMORY 0xff
#define MOVIE_DMA_MAX_QWORDS 0xffff
#define XGL_DMA_CHANNEL_GIF 2
typedef unsigned int MovieQuadword __attribute__((mode(TI)));
int sceGsSyncPath(int mode, int timeout);
int x3_xglMovieRewind(XglMovieWork *movie);

/* Printed when the IPU does not answer in time; 7 zero bytes pad the string to the next object. */
const char x3_gMovieIpuTimeoutFormat[24] = "ipu time out:%d\n";

/* Decodes the next frame of the movie and uploads it to the GS (through the DMA chain, or from the
 * scratchpad or decode buffer when transMode is MOVIE_TRANS_MEMORY). Returns 1 when the movie has ended, -1 on an
 * IPU sync failure, else 0. */
int x3_xglMoviePlay(XglMovieWork *movie) {
    int strip;
    int retry;
    unsigned int header;
    int pitch;
    int x;
    int row;
    MovieQuadword *source;
    MovieQuadword *destination;
    unsigned int decodeAddress;

    if (movie->loop == 0 && movie->currentFrame >= movie->frameCount) {
        return 1;
    }
    if ((*D4_CHCR & DMA_CHCR_STR) == 0) {
        *IPU_CTRL = IPU_CTRL_RESET;
        if (sceIpuSync(0, IPU_SYNC_TIMEOUT) < 0) {
            return -1;
        }
        *IPU_CMD = IPU_CMD_SETTH | (movie->ipuThresholdHigh << 16) | movie->ipuThresholdLow;
        if (sceIpuSync(0, IPU_SYNC_TIMEOUT) < 0) {
            return -1;
        }
        *IPU_CMD = IPU_CMD_BCLR | movie->bitPosition;
        if (sceIpuSync(0, IPU_SYNC_TIMEOUT) < 0) {
            return -1;
        }
        *D4_MADR = movie->dmaAddress;
        if (movie->dmaQwords > MOVIE_DMA_MAX_QWORDS) {
            *D4_QWC = MOVIE_DMA_MAX_QWORDS;
        } else {
            *D4_QWC = movie->dmaQwords;
        }
        *D4_TADR = (unsigned int)movie->dmaTag;
        x3_setD4_CHCR(movie->dmaControl);
    }
    if (movie->transMode != MOVIE_TRANS_MEMORY) {
        sceGsSyncPath(0, 0);
        for (strip = 0; strip < movie->height; strip += MOVIE_MACROBLOCK) {
            x3_myDmaDirectFromIPU((u32)movie->imageAddress[movie->activeBuffer], movie->stripQwords);
            if (strip == 0) {
                *IPU_CMD = IPU_CMD_FDEC;
                if (sceIpuSync(0, IPU_SYNC_TIMEOUT) < 0) {
                    return -1;
                }
                header = *IPU_CMD >> 24;
                *IPU_CMD = IPU_CMD_FDEC_BITS(8);
                if (sceIpuSync(0, IPU_SYNC_TIMEOUT) < 0) {
                    return -1;
                }
                /* The picture header byte: its bit 2 is IDEC's DTD flag, the others go to the
                 * decode fields of IPU_CTRL (bits 16..23). */
                *IPU_CTRL = (header & 0xfb) << 16;
                *IPU_CMD = (((header & 4) >> 2) << IPU_IDEC_DTD_SHIFT) | (IPU_CMD_IDEC | IPU_IDEC_QSC_1);
            }
            x3_make_gstrans(movie, strip);
            for (retry = 0; retry <= MOVIE_POLL_LIMIT; retry++) {
                if ((*D3_CHCR & DMA_CHCR_STR) == 0) {
                    break;
                }
            }
            x3_xglDmaDirectSrcChain(XGL_DMA_CHANNEL_GIF, (u32)movie->packetAddress[movie->activeBuffer]);
            movie->activeBuffer ^= 1;
        }
        sceGsSyncPath(0, 0);
    } else {
        decodeAddress = SCRATCHPAD_BASE;
        if (movie->decodeBuffer != 0) {
            decodeAddress = (unsigned int)movie->decodeBuffer;
        }
        for (strip = 0; strip < movie->height; strip += MOVIE_MACROBLOCK) {
            x3_myDmaDirectFromIPU(decodeAddress, movie->stripQwords);
            if (strip == 0) {
                *IPU_CMD = IPU_CMD_FDEC;
                if (sceIpuSync(0, IPU_SYNC_TIMEOUT) < 0) {
                    return -1;
                }
                header = *IPU_CMD >> 24;
                *IPU_CMD = IPU_CMD_FDEC_BITS(8);
                if (sceIpuSync(0, IPU_SYNC_TIMEOUT) < 0) {
                    return -1;
                }
                /* The picture header byte: its bit 2 is IDEC's DTD flag, the others go to the
                 * decode fields of IPU_CTRL (bits 16..23). */
                *IPU_CTRL = (header & 0xfb) << 16;
                *IPU_CMD = (((header & 4) >> 2) << IPU_IDEC_DTD_SHIFT) | (IPU_CMD_IDEC | IPU_IDEC_QSC_1);
            }
            for (retry = 0; retry <= MOVIE_POLL_LIMIT; retry++) {
                if ((*D3_CHCR & DMA_CHCR_STR) == 0) {
                    break;
                }
            }
            if (retry > MOVIE_POLL_LIMIT) {
                printf(x3_gMovieIpuTimeoutFormat, strip);
            }
            pitch = movie->width / 4;
            source = (MovieQuadword *)decodeAddress;
            destination = (MovieQuadword *)(movie->imageAddress[movie->activeBuffer] + movie->width * strip * 4);
            for (x = 0; x < movie->width; x += MOVIE_MACROBLOCK) {
                for (row = MOVIE_MACROBLOCK - 1; row >= 0; row--) {
                    destination[0] = source[0];
                    destination[1] = source[1];
                    destination[2] = source[2];
                    destination[3] = source[3];
                    source += 4;
                    destination += pitch;
                }
                destination = destination - pitch * MOVIE_MACROBLOCK + 4;
            }
        }
        movie->activeBuffer ^= 1;
    }
    if (sceIpuSync(0, IPU_SYNC_TIMEOUT) < 0) {
        return -1;
    }
    *IPU_CMD = IPU_CMD_FDEC_BITS(32);
    if (sceIpuSync(0, IPU_SYNC_TIMEOUT) < 0) {
        return -1;
    }
    movie->currentFrame++;
    if (movie->currentFrame >= movie->frameCount) {
        if (movie->loop == 0) {
            movie->currentFrame = movie->frameCount;
            x3_setD4_CHCR(MOVIE_D4_CHCR_CHAIN_STOP);
            setD3_CHCR(0);
        } else {
            x3_xglMovieRewind(movie);
        }
        return 1;
    }
    if (movie->streamOpen == 0) {
        unsigned int bitstream;
        unsigned int consumed;

        movie->dmaControl = *D4_CHCR;
        x3_setD4_CHCR(MOVIE_D4_CHCR_CHAIN_STOP);
        bitstream = *IPU_BP;
        consumed = *D4_MADR - movie->dmaAddress - IPU_BP_QWORDS(bitstream) * MOVIE_DMA_QWORD;
        movie->dmaAddress += consumed;
        movie->dmaQwords -= consumed / MOVIE_DMA_QWORD;
        movie->dmaTag = (XglDmaRefTag *)*D4_TADR;
        movie->bitPosition = IPU_BP_BITS(bitstream);
    }
    return 0;
}

/* Path prefix of the movie files; moviePlayer.c points gMoviePathPrefix here. */
const char x3_gMoviePathPrefixText[8] = "mov\\";

/* Rewinds the movie to its first frame: stops the DMA channels and, when the chain DMA is in use (streamOpen 0),
 * restarts it from the header; then syncs the cache of the work record. Returns 0. */
int x3_xglMovieRewind(XglMovieWork *movie) {
    movie->currentFrame = 0;
    x3_setD4_CHCR(MOVIE_D4_CHCR_CHAIN_STOP);
    setD3_CHCR(0);
    if (movie->streamOpen == 0) {
        movie->dmaControl = MOVIE_D4_CHCR_CHAIN_START;
        movie->dmaAddress = (unsigned int)(movie->movieSourceHeader + 1);
        movie->dmaQwords = (movie->movieSourceBytes - 1) / MOVIE_DMA_QWORD;
        movie->dmaTag = 0;
        movie->bitPosition = 0;
    }
    cacheWritebackRange(movie, movie + 1);
    return 0;
}

/* Resets the IPU: stops DMAC channel 4, pulses the IPU reset bit, then clears the command port. Returns -1 when
 * sceIpuSync reports a failure before or after the write to IPU_CMD, else 0. */
int x3_xglMovieIpuReset(void) {
    x3_setD4_CHCR(0);
    *IPU_CTRL = IPU_CTRL_RESET;
    if (sceIpuSync(0, IPU_SYNC_TIMEOUT) < 0) {
        return -1;
    }
    *IPU_CMD = IPU_CMD_BCLR;
    return (sceIpuSync(0, IPU_SYNC_TIMEOUT) >= 0) ? 0 : -1;
}

/* Sets the default packet addresses and transfer thresholds of a movie work record. */
void x3_xglMovieInfoInit(XglMovieWork *movie) {
    movie->packetAddress[0] = (x3_u64 *)MOVIE_PACKET_ADDRESS_0;
    movie->packetAddress[1] = (x3_u64 *)MOVIE_PACKET_ADDRESS_1;
    /* -1: currentFrame -1, transMode 0xFF */
    movie->transMode = movie->currentFrame = -1;
    movie->loop = 0;
    movie->ipuThresholdHigh = 0;
    movie->ipuThresholdLow = 0;
    movie->decodeBuffer = 0;
}
