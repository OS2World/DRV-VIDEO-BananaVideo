/* SPDX-License-Identifier: BSD-3-Clause */
/* Copyright (c) 2026, Banana Video contributors */
/* Arithmetic of the scaled mode (see bv_scale.h). No C library, no system calls. The phase
   calculation follows skl_scaler_calc_phase of the MIT i915 file skl_scaler.c. */
#include "bv_scale.h"

static const char *number(const char *s, BV_U32 *v)
{
    *v = 0;
    while (*s >= '0' && *s <= '9' && *v < 100000UL) *v = *v * 10 + (*s++ - '0');
    return s;
}

int bv_fit_parse(const char *s, BV_U32 panelW, BV_U32 panelH, BV_U32 *w, BV_U32 *h)
{
    if (!s) return 0;
    s = number(s, w);
    if (*s != 'x' && *s != 'X') return 0;
    s = number(s + 1, h);
    if (*s) return 0;
    if (*w < 640 || *h < 400 || *w > panelW || *h > panelH || (*w == panelW && *h == panelH)) return 0;
    if ((*w & 15) || *w * 5 < panelW * 2 || *h * 5 < panelH * 2) return 0;
    return 1;
}

void bv_fit_window(BV_U32 w, BV_U32 h, BV_U32 panelW, BV_U32 panelH,
                   BV_U32 *x, BV_U32 *y, BV_U32 *ww, BV_U32 *wh)
{
    if (panelW * h <= panelH * w) {             /* the picture is the wider shape: bars above, below */
        *ww = panelW;
        *wh = (h * panelW / w) & ~1UL;
    } else {                                    /* bars left and right */
        *wh = panelH;
        *ww = (w * panelH / h) & ~1UL;
    }
    *x = (panelW - *ww) / 2;
    *y = (panelH - *wh) / 2;
}

BV_U32 bv_fit_phase(BV_U32 src, BV_U32 dst)
{
    long phase = -0x8000L + (long)(((src << 16) / dst) / 2);
    BV_U32 trip = 0;

    if (phase < 0) phase += 0x10000L;
    else trip = 1;
    return (((BV_U32)phase >> 2) & 0xFFFEUL) | trip;
}

BV_U32 bv_fit_list(BV_U32 panelW, BV_U32 panelH, BV_U32 *w, BV_U32 *h, BV_U32 room)
{
    static const BV_U32 sizes[][2] = { { 1920, 1080 }, { 1680, 1050 }, { 1440, 900 }, { 1280, 800 }, { 1024, 768 } };
    BV_U32 i, n = 0, x, y;
    char text[16];

    if (!room) return 0;
    w[0] = panelW;
    h[0] = panelH;
    n = 1;
    for (i = 0; i < sizeof sizes / sizeof sizes[0] && n < room; i++) {
        char *p = text + sizeof text - 1;
        BV_U32 v;
        /* the same rules as for a chosen size: write it as text and ask the parser */
        *p = 0;
        for (v = sizes[i][1]; v; v /= 10) *--p = (char)('0' + v % 10);
        *--p = 'x';
        for (v = sizes[i][0]; v; v /= 10) *--p = (char)('0' + v % 10);
        if (bv_fit_parse(p, panelW, panelH, &x, &y)) { w[n] = x; h[n] = y; n++; }
    }
    return n;
}
