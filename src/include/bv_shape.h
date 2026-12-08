/* SPDX-License-Identifier: BSD-3-Clause */
/* Copyright (c) 2026, Banana Video contributors */
#ifndef BV_SHAPE_H
#define BV_SHAPE_H
#include "bv.h"

/*
 * A pointer picture as SETPTR delivers it (HWSETPTRIN), and its rendering for a 64x64 ARGB cursor.
 * Layout as recorded on the target: 1-bit AND and XOR masks, rows top to bottom, most significant
 * bit leftmost; the hot spot is counted from the top left.
 */
#define BV_SHAPE_SIDE   64
#define BV_SHAPE_MASK   (BV_SHAPE_SIDE * BV_SHAPE_SIDE / 8)

typedef struct {
    BV_U32 width, height;               /* up to 64; larger pictures are cut */
    BV_U32 stride;                      /* bytes of one mask row */
    long hotX, hotY;
    BV_U32 hasColor;                    /* color[] holds 32-bit pixels, width per row */
    BV_U8 andMask[BV_SHAPE_MASK], xorMask[BV_SHAPE_MASK];
    BV_U32 color[BV_SHAPE_SIDE * BV_SHAPE_SIDE];
} BV_Shape;

/* Copy the picture out of an HWSETPTRIN. Returns 0 if it cannot be used. Memory copies only. */
int bv_shape_take(BV_Shape *s, const void *pin);

/* Render into BV_SHAPE_SIDE x BV_SHAPE_SIDE ARGB pixels. Screen-inverting pixels (the text
   I-beam) cannot be done by the cursor plane: they become black with a white edge. */
void bv_shape_render(const BV_Shape *s, BV_U32 *argb);

#endif
