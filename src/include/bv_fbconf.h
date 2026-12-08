/* SPDX-License-Identifier: BSD-3-Clause */
/* Copyright (c) 2026, OpenGRADD contributors */
/* Copyright (c) 2026, Banana Video contributors */
#ifndef BV_FBCONF_H
#define BV_FBCONF_H
#include "bv.h"

/*
 * Static framebuffer description from configuration (SPEC 11):
 *
 *     BANANA_FB=phys,width,height,bpp,stride[,format]
 *
 * phys     physical address of the framebuffer (decimal or 0x hex), not 0
 * width    pixels, 1..16384          height   lines, 1..16384
 * bpp      15, 16, 24 or 32 (8 needs palette support, which this backend does not have)
 * stride   bytes per scan line, at least width * bytes per pixel, at most 262144
 * format   optional 4-character pixel-format code; default by bpp: 15 R555, 16 R565,
 *          24 BGR3, 32 RGB4. Which code is right for 24 and 32 bpp is open (SPEC T7).
 * Spaces around fields are allowed. Anything else is rejected.
 */
#define BV_FB_ENVNAME "BANANA_FB"
#define BV_FB_MODEID  1

/* Parser results. */
#define BV_FBE_OK      0
#define BV_FBE_MISSING 1   /* NULL or empty string */
#define BV_FBE_SYNTAX  2   /* wrong number of fields or not a number */
#define BV_FBE_PHYS    3
#define BV_FBE_SIZE    4   /* width or height */
#define BV_FBE_BPP     5
#define BV_FBE_STRIDE  6
#define BV_FBE_FORMAT  7   /* not a known code, or does not fit bpp */
#define BV_FBE_RANGE   8   /* framebuffer would end above 4 GB */

/* Parse `text` into *mode. On any error *mode is left unchanged. */
int bv_fb_parse(const char *text, BV_ModeInfo *mode);

#endif
