/* SPDX-License-Identifier: BSD-3-Clause */
/* Copyright (c) 2026, Banana Video contributors */
#ifndef BV_GEN9_H
#define BV_GEN9_H
#include "bv.h"

/*
 * Reading the framebuffer that the firmware left running on an Intel Gen9 GPU: pipe A, plane 1.
 * Register offsets and bit fields are those of the MIT-licensed Linux i915 driver
 * (intel_display_regs.h, skl_universal_plane_regs.h, commit 05441d6); see NOTICE.
 */
#define BV_G9_PIPESRC_A      0x6001CUL
#define BV_G9_PLANE_CTL      0x70180UL
#define BV_G9_PLANE_STRIDE   0x70188UL
#define BV_G9_PLANE_SIZE     0x70190UL
#define BV_G9_PLANE_SURF     0x7019CUL
#define BV_G9_PLANE_OFFSET   0x701A4UL
#define BV_G9_MAP_BYTES      0xD0000UL    /* register window mapped from BAR0, backlight included */
#define BV_G9_APERTURE_LIMIT 0x10000000UL /* a surface must start in the first 256 MB */

typedef struct {
    BV_U32 pipeSrc, planeCtl, planeStride, planeSize, planeSurf, planeOffset;
} BV_Gen9Regs;

/* Results of bv_gen9_decode. */
#define BV_G9E_OK        0
#define BV_G9E_DISABLED  1   /* plane 1 of pipe A is off */
#define BV_G9E_TILED     2   /* not a linear surface */
#define BV_G9E_FORMAT    3   /* not 32-bit 8:8:8 */
#define BV_G9E_ROTATED   4   /* rotated, or panned with a plane offset */
#define BV_G9E_SIZE      5   /* plane does not cover the pipe */
#define BV_G9E_STRIDE    6
#define BV_G9E_APERTURE  7   /* aperture BAR or surface address unusable */

/* Pure function: no hardware, no system calls. *mode is changed only on BV_G9E_OK.
   bar2lo/bar2hi are the raw aperture BAR dwords from PCI configuration space. */
int bv_gen9_decode(const BV_Gen9Regs *r, BV_U32 bar2lo, BV_U32 bar2hi, BV_ModeInfo *mode);

/* Find a supported Gen9 GPU, read its registers and decode them. Ring 3 only; reads only.
   Returns BV_G9E_OK, one of the codes above, or a BV_G9D_* code. regs may be NULL. */
#define BV_G9D_NODEVICE  20  /* no supported Intel display controller */
#define BV_G9D_PCI       21  /* configuration read failed or memory decoding is off */
#define BV_G9D_MAP       22  /* the register window could not be mapped */
int bv_gen9_detect(BV_ModeInfo *mode, BV_Gen9Regs *regs);

extern BV_U8 *bv_gen9_mmio;      /* set by bv_gen9_detect; 0 = not detected */
extern BV_U32 bv_gen9_surface;

#endif
