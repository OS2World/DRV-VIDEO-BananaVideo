/* SPDX-License-Identifier: BSD-3-Clause */
/* Copyright (c) 2026, Banana Video contributors */
/* Decode of the Gen9 plane registers (see bv_gen9.h). No C library, no system calls. */
#include "bv_gen9.h"

#define PAGE 0x1000UL

int bv_gen9_decode(const BV_Gen9Regs *r, BV_U32 bar2lo, BV_U32 bar2hi, BV_ModeInfo *mode)
{
    BV_U32 w, h, stride, surf, base, phys, size;

    if (!(r->planeCtl & 0x80000000UL)) return BV_G9E_DISABLED;
    if ((r->planeCtl >> 10) & 7) return BV_G9E_TILED;                    /* 0 = linear */
    if (((r->planeCtl >> 24) & 15) != 4) return BV_G9E_FORMAT;           /* 4 = XRGB8888 */
    if ((r->planeCtl & 3) || r->planeOffset) return BV_G9E_ROTATED;

    w = (r->planeSize & 0xFFFF) + 1;
    h = (r->planeSize >> 16) + 1;
    if (w != (r->pipeSrc >> 16) + 1 || h != (r->pipeSrc & 0xFFFF) + 1) return BV_G9E_SIZE;
    if (w < 640 || w > 8192 || h < 400 || h > 8192) return BV_G9E_SIZE;

    stride = (r->planeStride & 0xFFF) * 64UL;                            /* 64-byte units when linear */
    if (stride < w * 4) return BV_G9E_STRIDE;
    size = (stride * h + PAGE - 1) & ~(PAGE - 1);                        /* <= 4095*64*8192: fits */

    /* memory BAR, and nothing above 4 GB: VHMapVRAM takes a 32-bit address */
    if ((bar2lo & 1) || bar2hi) return BV_G9E_APERTURE;
    base = bar2lo & ~0xFUL;
    surf = r->planeSurf & ~(PAGE - 1);
    if (!base || surf >= BV_G9_APERTURE_LIMIT || size > BV_G9_APERTURE_LIMIT - surf) return BV_G9E_APERTURE;
    phys = base + surf;
    if (phys < base || size - 1 > 0xFFFFFFFFUL - phys) return BV_G9E_APERTURE;

    mode->length       = sizeof(BV_ModeInfo);
    mode->modeId       = 1;
    mode->bpp          = 32;
    mode->width        = w;
    mode->height       = h;
    mode->refreshHz    = 0;
    mode->vramPhys     = phys;
    mode->apertureSize = size;
    mode->bytesPerLine = stride;
    /* default order is blue-green-red in memory (BGR4); bit 20 swaps red and blue */
    mode->pixelFormat  = (r->planeCtl & 0x00100000UL) ? BV_PF_RGB4 : BV_PF_BGR4;
    mode->totalVram    = size;
    mode->colors       = 0x1000000UL;
    return BV_G9E_OK;
}
