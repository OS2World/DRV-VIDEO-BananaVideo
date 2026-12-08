/* SPDX-License-Identifier: BSD-3-Clause */
/* Copyright (c) 2026, Banana Video contributors */
/*
 * bvbright - panel brightness, screen off and half turn, through the BANANAHW driver (bv_bright.h).
 *   bvbright          show the brightness
 *   bvbright 60       set 60 percent (10 to 100)
 *   bvbright up|down  10 percent brighter or dimmer
 *   bvbright test     40 percent for 5 seconds, then back to what it was
 *   bvbright off      screen off for 10 seconds (moving the mouse ends it sooner)
 *   bvbright flip     turn the picture upside down, or back
 * Touches no hardware itself.
 */
#define INCL_DOSPROCESS
#define INCL_DOSMEMMGR
#include <os2.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "bv_bright.h"

/* returns 1 when the driver has taken the request */
static int ask(BV_Bright *b, BV_U32 want)
{
    int i;

    b->request = want;
    for (i = 0; i < 60 && b->request; i++) DosSleep(32);
    if (b->request) { printf("the driver does not answer\n"); return 0; }
    printf("brightness %lu%%\n", b->current);
    fflush(stdout);
    return 1;
}

int main(int argc, char **argv)
{
    PVOID mem = 0;
    BV_Bright *b;
    BV_U32 before;
    int test = 0, want = 0, step = 0, off = 0, flip = 0, i;

    if (argc > 1) {
        if (!strcmp(argv[1], "test")) test = 1;
        else if (!strcmp(argv[1], "off")) off = 1;
        else if (!strcmp(argv[1], "flip")) flip = 1;
        else if (!strcmp(argv[1], "up")) step = 10;
        else if (!strcmp(argv[1], "down")) step = -10;
        else {
            want = atoi(argv[1]);
            if (want < BV_BRIGHT_LOWEST || want > 100) {
                printf("use: bvbright [%d..100 | up | down | off | flip | test]\n", BV_BRIGHT_LOWEST);
                return 2;
            }
        }
    }
    if (DosGetNamedSharedMem(&mem, (PSZ)BV_BRIGHT_NAME, PAG_READ | PAG_WRITE) != 0 ||
        ((BV_Bright *)mem)->magic != BV_BRIGHT_MAGIC) {
        printf("brightness is not available: the BANANAHW driver does not offer it\n");
        return 1;
    }
    b = (BV_Bright *)mem;
    before = b->current;
    if (flip) {
        b->flip = 1;
        for (i = 0; i < 60 && b->flip; i++) DosSleep(32);
        if (b->flip) {
            b->flip = 0;
            printf("this driver cannot turn the picture\n");
            return 1;
        }
        printf("turned\n");
        return 0;
    }
    if (off) {
        b->power = BV_POWER_OFF;
        DosSleep(10000);
        b->power = BV_POWER_ON;
        printf("screen was off\n");
        return 0;
    }
    if (test) {
        printf("was %lu%%\n", before);
        if (!ask(b, 40)) return 1;
        DosSleep(5000);
        return ask(b, before) ? 0 : 1;
    }
    if (step) {
        want = (int)before + step;
        if (want < BV_BRIGHT_LOWEST) want = BV_BRIGHT_LOWEST;
        if (want > 100) want = 100;
    }
    if (want) return ask(b, (BV_U32)want) ? 0 : 1;
    printf("brightness %lu%%\n", before);
    return 0;
}
