/* SPDX-License-Identifier: BSD-3-Clause */
/* Copyright (c) 2026, Banana Video contributors */
#ifndef BV_SCALE_H
#define BV_SCALE_H
#include "bv.h"

/*
 * The size of the picture (BANANAHW only). The panel keeps its own timing; what changes is the
 * size of the picture fed into the pipe, and the Gen9 pipe scaler that stretches it.
 *   - Normally the panel's own size, also when the firmware started with a smaller, stretched
 *     picture (seen on the test machine: 640x480 on a 1920x1200 panel).
 *   - SET BANANA_MODE=widthxheight: a smaller desktop, stretched.
 */

/* Pure functions (bv_fit.c). */
/* "1280x800" to numbers; 0 if the text is not that or the size is not offered for this panel:
   at least 640x400, no larger than the panel, smaller in one direction, width a multiple of 16
   (the plane stride counts 64-byte units), and no side below 40 % of the panel's. */
int bv_fit_parse(const char *s, BV_U32 panelW, BV_U32 panelH, BV_U32 *w, BV_U32 *h);
/* The sizes offered to ArcaOS: the panel's own first, then the usual smaller ones that pass the
   rules above. Returns how many were stored (at most room). */
BV_U32 bv_fit_list(BV_U32 panelW, BV_U32 panelH, BV_U32 *w, BV_U32 *h, BV_U32 room);
/* Largest rectangle of the picture's shape inside the panel, centred. */
void bv_fit_window(BV_U32 w, BV_U32 h, BV_U32 panelW, BV_U32 panelH,
                   BV_U32 *x, BV_U32 *y, BV_U32 *ww, BV_U32 *wh);
/* The scaler's start phase register value for stretching src pixels to dst. */
BV_U32 bv_fit_phase(BV_U32 src, BV_U32 dst);

/* Driver side (bv_scale.c): ring 3, in the process that holds the register mapping. */
#define BV_SCALE_MODES 8
/* firmware: the detected picture. Returns the number of picture sizes on offer, stored in w[] and
   h[] (screens with no padding at the end of their lines), or 0: leave everything as it is.
   many: offer the whole list; otherwise only the panel's own size. BANANA_MODE overrides both
   with the one size it names. */
BV_U32 bv_scale_init(volatile BV_U32 *mmio, const BV_ModeInfo *firmware, int many, int mayChoose,
                     BV_U32 w[BV_SCALE_MODES], BV_U32 h[BV_SCALE_MODES]);
/* Choose the size to show, from any process: numbers only, the registers follow at the next
   bv_scale_show. */
void bv_scale_select(BV_U32 w, BV_U32 h);
/* In the process with the register mapping: show the chosen size, or give the screen back to the
   firmware's setting (full-screen sessions draw with that). Writes only when something changed. */
void bv_scale_show(int ours);

#endif
