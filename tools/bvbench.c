/* SPDX-License-Identifier: BSD-3-Clause */
/* Copyright (c) 2026, Banana Video contributors */
/*
 * bvbench - how fast does the desktop draw? Opens a screen-sized window, times fills, bitmap
 * copies, scrolling and text through ordinary PM/GPI calls, appends the results to a file and
 * closes itself (about 30 seconds). Works with any video driver, so drivers can be compared.
 *   bvbench result-file [label]
 * Do not use the machine while it runs; a window on top of it makes the numbers wrong.
 */
#define INCL_WIN
#define INCL_GPI
#define INCL_DEV
#define INCL_DOSMISC
#include <os2.h>
#include <stdio.h>
#include <string.h>

#ifndef PVIS_VISIBLE
#define PVIS_VISIBLE 2L
#endif
#define RUN_SECONDS 2.0
#define PASSES 3

static HAB hab;
static const char *outName = "bvbench.log", *label = "";
/* seconds from the millisecond counter. Not DosTmrQueryTime: on the target it was wrong by a
   large factor when other things used the timer hardware. */
static double now(void)
{
    ULONG t = 0;
    DosQuerySysInfo(QSV_MS_COUNT, QSV_MS_COUNT, &t, sizeof t);
    return t / 1000.0;
}

static void bench(HWND hwnd)
{
    LONG cx = WinQuerySysValue(HWND_DESKTOP, SV_CXSCREEN);
    LONG cy = WinQuerySysValue(HWND_DESKTOP, SV_CYSCREEN);
    LONG bits = 0, y;
    HPS hps = WinGetPS(hwnd), hpsMem;
    HDC hdcMem;
    SIZEL size;
    BITMAPINFOHEADER2 bmp;
    HBITMAP hbm;
    RECTL rcl, box, r;
    POINTL blit[3], scroll[3], p;
    FILE *f = fopen(outName, "a");
    static const char text[] = "The quick brown fox jumps over the lazy dog 0123456789 0123456789";
    int test, pass, i, seen = 0;

    if (!f) return;
    DevQueryCaps(GpiQueryDevice(hps), CAPS_COLOR_BITCOUNT, 1, &bits);
    GpiCreateLogColorTable(hps, 0, LCOLF_RGB, 0, 0, NULL);
    GpiQueryClipBox(hps, &box);
    for (i = 0; i < 400; i++) {            /* 20 x 20 sample points: how much is uncovered? */
        p.x = (i % 20) * cx / 20 + cx / 40; p.y = (i / 20) * cy / 20 + cy / 40;
        if (GpiPtVisible(hps, &p) == PVIS_VISIBLE) seen++;
    }
    fprintf(f, "== %s: screen %ldx%ld, %ld bpp, visible box %ldx%ld, uncovered %d%%, active=%s\n", label, cx, cy, bits,
            box.xRight - box.xLeft, box.yTop - box.yBottom, seen / 4,
            WinQueryActiveWindow(HWND_DESKTOP) == hwnd ? "yes" : "NO");

    /* a bitmap in system memory with a pattern, as the source of the copy test */
    size.cx = cx; size.cy = cy;
    hdcMem = DevOpenDC(hab, OD_MEMORY, "*", 0, NULL, NULLHANDLE);
    hpsMem = GpiCreatePS(hab, hdcMem, &size, PU_PELS | GPIT_MICRO | GPIA_ASSOC);
    memset(&bmp, 0, sizeof bmp);
    bmp.cbFix = sizeof bmp; bmp.cx = cx; bmp.cy = cy; bmp.cPlanes = 1; bmp.cBitCount = (USHORT)bits;
    hbm = GpiCreateBitmap(hpsMem, &bmp, 0, NULL, NULL);
    GpiSetBitmap(hpsMem, hbm);
    GpiCreateLogColorTable(hpsMem, 0, LCOLF_RGB, 0, 0, NULL);
    for (y = 0; y < cy; y += 8) {
        r.xLeft = 0; r.xRight = cx; r.yBottom = y; r.yTop = y + 8;
        WinFillRect(hpsMem, &r, (y / 8 & 1) ? 0x305080L : 0x80B0E0L);
    }

    rcl.xLeft = rcl.yBottom = 0; rcl.xRight = cx; rcl.yTop = cy;
    blit[0].x = 0; blit[0].y = 0; blit[1].x = cx; blit[1].y = cy; blit[2].x = 0; blit[2].y = 0;
    scroll[0].x = 0; scroll[0].y = 0; scroll[1].x = cx; scroll[1].y = cy - 16; scroll[2].x = 0; scroll[2].y = 16;

    for (test = 0; test < 4; test++) {
        static const char *names[] = { "fill screen", "copy memory to screen", "scroll screen by 16 lines", "text" };
        fprintf(f, "%-26s", names[test]);
        if (test == 2) GpiBitBlt(hps, hpsMem, 3, blit, ROP_SRCCOPY, BBO_IGNORE);
        for (pass = 0; pass < PASSES; pass++) {
            double t0 = now(), t;
            long n = 0, bad = 0;
            do {
                switch (test) {
                case 0: if (!WinFillRect(hps, &rcl, (n & 1) ? 0x204060L : 0x406080L)) bad++; break;
                case 1: if (GpiBitBlt(hps, hpsMem, 3, blit, ROP_SRCCOPY, BBO_IGNORE) == GPI_ERROR) bad++; break;
                case 2: if (GpiBitBlt(hps, hps, 3, scroll, ROP_SRCCOPY, BBO_IGNORE) == GPI_ERROR) bad++; break;
                default:
                    GpiSetColor(hps, (n & 1) ? 0xFFFFFFL : 0xFFFF80L);
                    GpiSetBackColor(hps, 0x000040L);
                    GpiSetBackMix(hps, BM_OVERPAINT);
                    for (i = 0; i < 20; i++) {
                        p.x = 20; p.y = 20 + i * 20;
                        if (GpiCharStringAt(hps, &p, sizeof text - 1, (PSZ)text) == GPI_ERROR) bad++;
                    }
                    break;
                }
                n++;
                t = now() - t0;
            } while (t < RUN_SECONDS);
            if (test == 3)
                fprintf(f, " %8.0f lines/s", n * 20 / t);
            else
                fprintf(f, " %8.1f MB/s", n * (double)cx * (test == 2 ? cy - 16 : cy) * (bits / 8) / t / 1048576.0);
            if (bad) fprintf(f, " (%ld FAILED)", bad);
        }
        fprintf(f, "\n");
        fflush(f);
    }
    fclose(f);
    GpiSetBitmap(hpsMem, NULLHANDLE);
    GpiDeleteBitmap(hbm);
    GpiDestroyPS(hpsMem);
    DevCloseDC(hdcMem);
    WinReleasePS(hps);
}

static MRESULT EXPENTRY wndproc(HWND hwnd, ULONG msg, MPARAM mp1, MPARAM mp2)
{
    switch (msg) {
    case WM_PAINT: {
        RECTL r;
        HPS hps = WinBeginPaint(hwnd, NULLHANDLE, &r);
        WinFillRect(hps, &r, CLR_BLACK);
        WinEndPaint(hps);
        return 0;
    }
    case WM_TIMER:
        WinStopTimer(hab, hwnd, 1);
        WinSetWindowPos(hwnd, HWND_TOP, 0, 0, 0, 0, SWP_ZORDER | SWP_SHOW);
        bench(hwnd);
        WinPostMsg(hwnd, WM_QUIT, 0, 0);
        return 0;
    }
    return WinDefWindowProc(hwnd, msg, mp1, mp2);
}

int main(int argc, char **argv)
{
    HMQ hmq;
    HWND hwnd;
    QMSG q;

    if (argc > 1) outName = argv[1];
    if (argc > 2) label = argv[2];
    hab = WinInitialize(0);
    hmq = WinCreateMsgQueue(hab, 0);
    WinRegisterClass(hab, (PSZ)"BVBench", wndproc, 0, 0);
    hwnd = WinCreateWindow(HWND_DESKTOP, (PSZ)"BVBench", (PSZ)"bvbench", 0, 0, 0,
                           WinQuerySysValue(HWND_DESKTOP, SV_CXSCREEN),
                           WinQuerySysValue(HWND_DESKTOP, SV_CYSCREEN),
                           NULLHANDLE, HWND_TOP, 1, NULL, NULL);
    WinSetWindowPos(hwnd, HWND_TOP, 0, 0, 0, 0, SWP_SHOW | SWP_ZORDER | SWP_ACTIVATE);
    WinSetActiveWindow(HWND_DESKTOP, hwnd);
    WinStartTimer(hab, hwnd, 1, 3000);
    while (WinGetMsg(hab, &q, NULLHANDLE, 0, 0))
        WinDispatchMsg(hab, &q);
    WinDestroyWindow(hwnd);
    WinDestroyMsgQueue(hmq);
    WinTerminate(hab);
    return 0;
}
