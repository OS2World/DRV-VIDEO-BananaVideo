/* SPDX-License-Identifier: BSD-3-Clause */
/* Copyright (c) 2026, OpenGRADD contributors */
/* Copyright (c) 2026, Banana Video contributors */
/* Parser for the BANANA_FB setting (see bv_fbconf.h). No C library, no system calls. */
#include "bv_fbconf.h"

#define PAGE 0x1000UL

static const char *skip_blank(const char *p)
{
    while (*p == ' ' || *p == '\t') p++;
    return p;
}

/* Unsigned 32-bit number, decimal or 0x hex. Returns the new position, or 0 on error. */
static const char *number(const char *p, BV_U32 *out)
{
    BV_U32 v = 0, base = 10, d;
    int digits = 0;

    p = skip_blank(p);
    if (p[0] == '0' && (p[1] == 'x' || p[1] == 'X')) { base = 16; p += 2; }
    for (;;) {
        if (*p >= '0' && *p <= '9') d = (BV_U32)(*p - '0');
        else if (base == 16 && *p >= 'a' && *p <= 'f') d = (BV_U32)(*p - 'a' + 10);
        else if (base == 16 && *p >= 'A' && *p <= 'F') d = (BV_U32)(*p - 'A' + 10);
        else break;
        if (v > (0xFFFFFFFFUL - d) / base) return 0;       /* does not fit 32 bits */
        v = v * base + d;
        digits++;
        p++;
    }
    if (!digits) return 0;
    *out = v;
    return skip_blank(p);
}

/* Known codes and the depth each one belongs to. */
static int format_fits(BV_U32 code, BV_U32 bpp)
{
    if (code == BV_PF_R555) return bpp == 15;
    if (code == BV_PF_R565) return bpp == 16;
    if (code == BV_PF_RGB3 || code == BV_PF_BGR3) return bpp == 24;
    if (code == BV_PF_RGB4 || code == BV_PF_BGR4) return bpp == 32;
    return 0;
}

int bv_fb_parse(const char *text, BV_ModeInfo *mode)
{
    BV_U32 f[5];                       /* phys, width, height, bpp, stride */
    BV_U32 fmt = 0, bytes, size;
    const char *p = text;
    int i;

    if (!p || !*skip_blank(p)) return BV_FBE_MISSING;
    for (i = 0; i < 5; i++) {
        if (i) {
            if (*p != ',') return BV_FBE_SYNTAX;
            p++;
        }
        p = number(p, &f[i]);
        if (!p) return BV_FBE_SYNTAX;
    }
    if (*p == ',') {
        p = skip_blank(p + 1);
        if (!p[0] || !p[1] || !p[2] || !p[3]) return BV_FBE_FORMAT;
        fmt = BV_FOURCC(p[0], p[1], p[2], p[3]);
        p = skip_blank(p + 4);
    }
    if (*p) return BV_FBE_SYNTAX;

    if (f[0] == 0) return BV_FBE_PHYS;
    if (f[1] < 1 || f[1] > 16384 || f[2] < 1 || f[2] > 16384) return BV_FBE_SIZE;
    if (f[3] == 15 || f[3] == 16) bytes = 2;
    else if (f[3] == 24) bytes = 3;
    else if (f[3] == 32) bytes = 4;
    else return BV_FBE_BPP;
    if (f[4] < f[1] * bytes || f[4] > 262144UL) return BV_FBE_STRIDE;
    if (!fmt)
        fmt = f[3] == 15 ? BV_PF_R555 : f[3] == 16 ? BV_PF_R565 :
              f[3] == 24 ? BV_PF_BGR3 : BV_PF_RGB4;
    if (!format_fits(fmt, f[3])) return BV_FBE_FORMAT;

    /* stride <= 2^18 and height <= 2^14, but the product can reach 2^32: check first */
    if (f[4] > (0xFFFFFFFFUL - (PAGE - 1)) / f[2]) return BV_FBE_RANGE;
    size = (f[4] * f[2] + PAGE - 1) & ~(PAGE - 1);
    if (size - 1 > 0xFFFFFFFFUL - f[0]) return BV_FBE_RANGE;

    mode->length       = sizeof(BV_ModeInfo);
    mode->modeId       = BV_FB_MODEID;
    mode->bpp          = f[3];
    mode->width        = f[1];
    mode->height       = f[2];
    mode->refreshHz    = 0;                       /* unknown */
    mode->vramPhys     = f[0];
    mode->apertureSize = size;
    mode->bytesPerLine = f[4];
    mode->pixelFormat  = fmt;
    mode->totalVram    = size;                    /* only what the setting describes */
    mode->colors       = f[3] == 15 ? 0x8000UL : f[3] == 16 ? 0x10000UL : 0x1000000UL;
    return BV_FBE_OK;
}
