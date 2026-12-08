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
