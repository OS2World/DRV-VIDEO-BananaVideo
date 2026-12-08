/* SPDX-License-Identifier: BSD-3-Clause */
/* Copyright (c) 2026, Banana Video contributors */
/* The copy step of the shadow framebuffer (see bv_shadow.h). No C library, no system calls. */
#include "bv_shadow.h"

BV_U32 bv_shadow_sync(const BV_U32 *shadow, BV_U32 *ref, BV_U32 *screen,
                      BV_U32 lineDwords, BV_U32 lines, int full)
{
    /* volatile: other programs draw into the shadow while this runs */
    const volatile BV_U32 *src = shadow;
    BV_U32 y, i, first, last, sent = 0;

    for (y = 0; y < lines; y++, src += lineDwords, ref += lineDwords, screen += lineDwords) {
        first = 0;
        last = lineDwords;
        if (!full) {
            while (first < lineDwords && src[first] == ref[first]) first++;
            if (first == lineDwords) continue;
            /* bounded by first: the difference may have vanished again meanwhile */
            while (last > first && src[last - 1] == ref[last - 1]) last--;
        }
        /* One reading of the shadow goes to ref and from there to the screen, so a pixel drawn
           meanwhile differs from ref and is sent on the next pass. */
        for (i = first; i < last; i++) ref[i] = src[i];
        for (i = first; i < last; i++)
            if (ref[i] != BV_SHADOW_FOREIGN) screen[i] = ref[i];
        sent += last - first;
    }
    return sent * 4;
}

BV_U32 bv_shadow_sync_turned(const BV_U32 *shadow, BV_U32 *ref, BV_U32 *screen, BV_U32 width,
                             BV_U32 height, BV_U32 screenDwords, BV_U32 rotation, int full)
{
    const volatile BV_U32 *src = shadow;
    BV_U32 y, x, i, k, rows, first, last, lo, hi, sent = 0, v;

    for (y = 0; y < height; y += BV_TURN_BAND) {
        rows = height - y < BV_TURN_BAND ? height - y : BV_TURN_BAND;
        lo = width;
        hi = 0;
        /* as in bv_shadow_sync: bring ref up to date line by line, noting the changed columns */
        for (k = 0; k < rows; k++) {
            const volatile BV_U32 *s = src + (y + k) * width;
            BV_U32 *r = ref + (y + k) * width;

            first = 0;
            last = width;
            if (!full) {
                while (first < width && s[first] == r[first]) first++;
                if (first == width) continue;
                while (last > first && s[last - 1] == r[last - 1]) last--;
            }
            for (i = first; i < last; i++) r[i] = s[i];
            if (first < lo) lo = first;
            if (last > hi) hi = last;
        }
        /* each changed column of the band becomes one short run along a line of the screen */
        for (x = lo; x < hi; x++) {
            BV_U32 *to = screen + (rotation == 90 ? (width - 1 - x) * screenDwords + y
                                                  : x * screenDwords + (height - y - rows));
            const BV_U32 *from = ref + (rotation == 90 ? y : y + rows - 1) * width + x;
            long step = rotation == 90 ? (long)width : -(long)width;

            for (k = 0; k < rows; k++, from += step) {
                v = *from;
                if (v != BV_SHADOW_FOREIGN) to[k] = v;
            }
            sent += rows;
        }
    }
    return sent * 4;
}
