/* SPDX-License-Identifier: BSD-3-Clause */
/* Copyright (c) 2026, OpenGRADD contributors */
/* Copyright (c) 2026, Banana Video contributors */
#ifndef BV_H
#define BV_H

/* Own fixed-size types (32-bit flat model, Open Watcom). */
typedef unsigned long BV_U32;
typedef unsigned char BV_U8;
typedef unsigned short BV_U16;

/* The single entry point uses the system linkage (SPEC 2). */
#define BV_API __syscall
typedef BV_U32 (BV_API *BV_ENTRY_FN)(BV_U32 gid, BV_U32 command, void *pin, void *pout);

/* Return codes (SPEC 2). */
#define BV_OK                0
#define BV_SIMULATE          1
#define BV_UNSUPPORTED       2
#define BV_ERROR             3
#define BV_ERR_IN_BACKGROUND 4
#define BV_ERR_NO_HANDLE     5
#define BV_ERR_NOT_FOUND     6
#define BV_ERR_BAD_PARAM     7
#define BV_ERR_NO_MEMORY     8
#define BV_DISABLED          9
#define BV_ENABLED           10

/* Command ids (SPEC 5). */
#define BV_CMD_INIT        0
#define BV_CMD_INITPROC    1
#define BV_CMD_TERM        2
#define BV_CMD_TERMPROC    3
#define BV_CMD_QUERYCAPS   4
#define BV_CMD_QUERYMODES  5
#define BV_CMD_SETMODE     6
#define BV_CMD_PALETTE     7
#define BV_CMD_BITBLT      8
#define BV_CMD_LINE        9
#define BV_CMD_MOVEPTR     10
#define BV_CMD_SETPTR      11
#define BV_CMD_SHOWPTR     12
#define BV_CMD_VRAM        13
#define BV_CMD_REQUESTHW   14
#define BV_CMD_EVENT       15
#define BV_CMD_EXTENSION   16
#define BV_CMD_BANK        17
#define BV_CMD_TEXT        18
#define BV_CMD_USERCAPS    19
#define BV_CMD_POLYGON     20
#define BV_CMD_COUNT       21

/* QUERYMODES selectors, PALETTE flags, EVENT ids (SPEC 6, 7). */
#define BV_QM_COUNT   1
#define BV_QM_DATA    2
#define BV_PAL_READ   1
#define BV_PAL_WRITE  2
#define BV_EV_FOREGROUND 1
#define BV_EV_BACKGROUND 2
#define BV_EV_CHAININFO  3

/* Structures (SPEC 9). Only 32-bit fields: no padding. */
typedef struct { BV_U32 length; BV_ENTRY_FN chained; } BV_InitIn;      /* 8  */
typedef struct { BV_U32 length; BV_U32 classCount; } BV_InitOut;       /* 8  */
typedef struct { BV_U32 length; BV_U32 vramVirt; } BV_InitProcOut;     /* 8  */
typedef struct { BV_U32 length; const char *className; BV_U32 flags; } BV_Caps; /* 12 */

typedef struct {
    BV_U32 length;        /*  0 sizeof = 48 */
    BV_U32 modeId;        /*  4 */
    BV_U32 bpp;           /*  8 */
    BV_U32 width;         /* 12 */
    BV_U32 height;        /* 16 */
    BV_U32 refreshHz;     /* 20 */
    BV_U32 vramPhys;      /* 24 */
    BV_U32 apertureSize;  /* 28 */
    BV_U32 bytesPerLine;  /* 32 */
    BV_U32 pixelFormat;   /* 36 */
    BV_U32 totalVram;     /* 40 */
    BV_U32 colors;        /* 44 */
} BV_ModeInfo;

typedef struct { BV_U32 length, flags, start, count; void *entries; } BV_PaletteInfo; /* 20 */
typedef struct { BV_U32 length, event; void *data; } BV_EventIn;                      /* 12 */
typedef struct { BV_U32 length, flags, rectCount; void *rects; } BV_ReqIn;            /* 16 */
/* Post-mortem call trace, filled by the core with plain stores (ring-0 safe), written to a file by
   bv_proc.c when BANANA_TRACE is set. ent = (sequence << 8) | command; rc = 0xFFFFFFFF until it returned. */
typedef struct { BV_U32 n, cnt[24], ent[32], rc[32]; } BV_Trace;
extern BV_Trace bv_trace;
void bv_trace_start(void);

typedef struct BV_MemInfo {
    BV_U32 physAddr, length, virtAddr;
    struct BV_MemInfo *next;
} BV_MemInfo;                                                                          /* 16 */

/* Pixel-format four-character codes, first character in the lowest byte. */
#define BV_FOURCC(a,b,c,d) ((BV_U32)(unsigned char)(a) | ((BV_U32)(unsigned char)(b) << 8) | \
                            ((BV_U32)(unsigned char)(c) << 16) | ((BV_U32)(unsigned char)(d) << 24))
#define BV_PF_LUT8 BV_FOURCC('L','U','T','8')
#define BV_PF_R565 BV_FOURCC('R','5','6','5')
#define BV_PF_R555 BV_FOURCC('R','5','5','5')
#define BV_PF_RGB3 BV_FOURCC('R','G','B','3')
#define BV_PF_BGR3 BV_FOURCC('B','G','R','3')
#define BV_PF_RGB4 BV_FOURCC('R','G','B','4')
#define BV_PF_BGR4 BV_FOURCC('B','G','R','4')

#define BV_BASE_FUNCTION_NAME "Base Function"

/* ---- backend interface (SPEC 11): a hardware family implements these ---- */
typedef struct {
    const char *name;
    /* hardware discovery; return 1 if present (and fill internal state), else 0 */
    int    (*probe)(void);
    /* fixed mode list; returns count, *list stays valid and unchanged */
    BV_U32 (*modes)(const BV_ModeInfo **list);
    /* put hardware into the mode; BV_OK or an BV_ERR_* code */
    BV_U32 (*setmode)(BV_U32 modeId);
    /* optional (NULL if the backend has no palettised mode) */
    BV_U32 (*palette)(BV_PaletteInfo *pi);
} BV_Backend;

/* The compiled-in backends, and the choice made at INIT (bdm_select.c).
   BANANA_FB set: the configured framebuffer, and nothing else. Not set: detect.
   NULL = no usable backend, INIT fails. */
extern const BV_Backend bv_backend_fb;
extern const BV_Backend bv_backend_gen9;
const BV_Backend *bv_select_backend(void);

/* ---- core ---- */
BV_U32 BV_API bv_core_entry(BV_U32 gid, BV_U32 command, void *pin, void *pout);
const char *bv_cmd_name(BV_U32 command);

/* Current process id (0 if unknown). */
BV_U32 bv_pid(void);
BV_U32 bv_tid(void);

#endif
