/* SPDX-License-Identifier: BSD-3-Clause */
/* Copyright (c) 2026, Banana Video contributors */
/*
 * bvrange - tell the mouse driver the new screen size after a live size switch.
 *
 *   bvrange W H [/parm]
 *
 * At start PM sends MOUSE$ (category 7) 51h with a 12-byte mode record, 5Dh, and 6Ch with a rectangle
 * (seen with a tracing mouse driver on a test VM):
 *   51h  parameter packet, 12 bytes, words: length 12, type 2, colour 2, text columns 80, text rows 25, hres, vres
 *   5Dh  no packets
 *   6Ch  data packet, 8 bytes, words: 0, 0, W-1, H-1
 * A live switch with ResMan/2 does not send them again, so absolute pointing devices (touch, pen)
 * keep scaling to the old size. This sends them once more.
 *
 *   /6c     send only 6Ch (the first experiment)
 *   /parm   send the 6Ch rectangle as the parameter packet instead of the data packet
 */
#define INCL_DOS
#define INCL_DOSERRORS
#define INCL_DOSDEVIOCTL
#include <os2.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

int main(int argc, char **argv)
{
    HFILE h;
    ULONG action, plen = 0, dlen = 0, rc;
    USHORT rect[4];
    int asParm = 0, only6c = 0;
    long w = 0, hgt = 0;
    int i;

    for (i = 1; i < argc; i++) {
        if (!stricmp(argv[i], "/parm")) asParm = 1;
        else if (!stricmp(argv[i], "/6c")) only6c = 1;
        else if (!w) w = atol(argv[i]);
        else if (!hgt) hgt = atol(argv[i]);
    }
    if (w < 100 || hgt < 100) {
        printf("usage: bvrange W H [/6c] [/parm]\n");
        return 2;
    }
    rect[0] = 0;
    rect[1] = 0;
    rect[2] = (USHORT)(w - 1);
    rect[3] = (USHORT)(hgt - 1);
    rc = DosOpen((PSZ)"MOUSE$", &h, &action, 0, 0, OPEN_ACTION_OPEN_IF_EXISTS,
                 OPEN_ACCESS_READWRITE | OPEN_SHARE_DENYNONE, NULL);
    if (rc) {
        printf("cannot open MOUSE$: %lu\n", rc);
        return 3;
    }
    if (!only6c) {
        USHORT mode[6];
        ULONG rc51, rc5d;

        mode[0] = 12;
        ((UCHAR *)mode)[2] = 2;                        /* graphics */
        ((UCHAR *)mode)[3] = 2;                        /* colour, as PM sends it */
        mode[2] = 80;
        mode[3] = 25;
        mode[4] = (USHORT)w;
        mode[5] = (USHORT)hgt;
        plen = sizeof mode; dlen = 0;
        rc51 = DosDevIOCtl(h, 7, 0x51, mode, sizeof mode, &plen, NULL, 0, &dlen);
        plen = 0; dlen = 0;
        rc5d = DosDevIOCtl(h, 7, 0x5D, NULL, 0, &plen, NULL, 0, &dlen);
        printf("MOUSE$ 7/51 %ldx%ld: rc=%lu; 7/5D: rc=%lu\n", w, hgt, rc51, rc5d);
    }
    plen = 0; dlen = 0;
    if (asParm) {
        plen = sizeof rect;
        rc = DosDevIOCtl(h, 7, 0x6C, rect, sizeof rect, &plen, NULL, 0, &dlen);
    } else {
        dlen = sizeof rect;
        rc = DosDevIOCtl(h, 7, 0x6C, NULL, 0, &plen, rect, sizeof rect, &dlen);
    }
    printf("MOUSE$ 7/6C %s 0,0,%ld,%ld: rc=%lu\n", asParm ? "parm" : "data", w - 1, hgt - 1, rc);
    DosClose(h);
    return rc ? 1 : 0;
}
