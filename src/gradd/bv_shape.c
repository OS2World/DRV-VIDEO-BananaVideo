/* SPDX-License-Identifier: BSD-3-Clause */
/* Copyright (c) 2026, Banana Video contributors */
/* Pointer pictures (see bv_shape.h). No C library, no system calls. */
#include "bv_shape.h"

#define BLACK  0xFF000000UL
#define WHITE  0xFFFFFFFFUL

int bv_shape_take(BV_Shape *s, const void *pin)
{
    /* HWSETPTRIN: length, AND, XOR, colour bits, bpp, width, height, hot x, hot y */
    const BV_U32 *p = (const BV_U32 *)pin;
    const BV_U8 *a = (const BV_U8 *)p[1], *x = (const BV_U8 *)p[2];
    const BV_U32 *c = (const BV_U32 *)p[3];
    BV_U32 w = p[5], h = p[6], stride, rows, cols, i, row;

    if (!a || !x || !w || !h || w > 256 || h > 256) return 0;
    stride = ((w + 31) / 32) * 4;
    if (p[2] > p[1] && p[2] - p[1] == h * ((w + 7) / 8)) stride = (w + 7) / 8;
    rows = h < BV_SHAPE_SIDE ? h : BV_SHAPE_SIDE;
    cols = w < BV_SHAPE_SIDE ? w : BV_SHAPE_SIDE;
    s->width = cols;
    s->height = rows;
    s->stride = (cols + 31) / 32 * 4;
    if (s->stride > stride) s->stride = stride;
    s->hotX = (long)p[7];
    s->hotY = (long)p[8];
    for (row = 0; row < rows; row++)
        for (i = 0; i < s->stride; i++) {
            s->andMask[row * s->stride + i] = a[row * stride + i];
            s->xorMask[row * s->stride + i] = x[row * stride + i];
        }
    s->hasColor = (c && p[4] == 32) ? 1 : 0;
    if (s->hasColor)
        for (row = 0; row < rows; row++)
            for (i = 0; i < cols; i++) s->color[row * cols + i] = c[row * w + i];
    return 1;
}

static int mask_bit(const BV_U8 *m, BV_U32 stride, BV_U32 x, BV_U32 y)
{
    return (m[y * stride + x / 8] >> (7 - (x & 7))) & 1;
}

/* 1 where the picture inverts the screen */
static int inverts(const BV_Shape *s, long x, long y)
{
    if (x < 0 || y < 0 || x >= (long)s->width || y >= (long)s->height) return 0;
    return !s->hasColor && mask_bit(s->andMask, s->stride, x, y) && mask_bit(s->xorMask, s->stride, x, y);
}

void bv_shape_render(const BV_Shape *s, BV_U32 *argb)
{
    long x, y, dx, dy;
    BV_U32 v, c;
    int a, o;

    for (y = 0; y < BV_SHAPE_SIDE; y++)
        for (x = 0; x < BV_SHAPE_SIDE; x++) {
            v = 0;                                          /* transparent */
            if (x < (long)s->width && y < (long)s->height) {
                a = mask_bit(s->andMask, s->stride, x, y);
                o = mask_bit(s->xorMask, s->stride, x, y);
                if (s->hasColor) {
                    c = s->color[y * s->width + x] & 0x00FFFFFFUL;
                    if (!a || c) v = 0xFF000000UL | c;
                } else if (!a)
                    v = o ? WHITE : BLACK;
                else if (o)
                    v = BLACK;                              /* inverting pixel */
            }
            if (!v)                                         /* white edge around inverting pixels */
                for (dy = -1; dy <= 1; dy++)
                    for (dx = -1; dx <= 1; dx++)
                        if (inverts(s, x + dx, y + dy)) v = WHITE;
            argb[y * BV_SHAPE_SIDE + x] = v;
        }
}
