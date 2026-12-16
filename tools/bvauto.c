/* SPDX-License-Identifier: BSD-3-Clause */
/* Copyright (c) 2026, Banana Video contributors */
/*
 * bvauto - turns the screen when the tablet is turned (Lenovo Miix 510-12ISK).
 *
 *   bvauto [/watch] [/swap] [/log file] [/dll file] [/resman file] [/land WxH] [/port WxH]
 *
 *   /watch   only print what the sensor says, change nothing
 *   /swap    portrait the other way round (use it if the picture stands on its head)
 *   /log     write what happens into a file
 *   /dll     MIIXACC.DLL (default C:\MIIXACC\MIIXACC.DLL; GPL, loaded at run time, not part of this package)
 *   /resman  ResMan/2 (default C:\RESMAN\RESMAN.EXE); it must be a build that accepts the language
 *            number 6 = "no question" (see tools\resman-noask.patch), because nobody is there to press Yes
 *   /land, /port  the two screen sizes (default 1920x1200 and 1200x1920)
 *
 * The tablet turned 0 / 90 / 180 / 270 degrees clockwise (MIIXACC.DLL) gives:
 *   0   landscape, right way up         180  landscape, upside down (half turn by the driver)
 *   90, 270  portrait (ResMan/2 switches the size), one of them with the half turn
 * Needs BANANAHW with SET BANANA_PORTRAIT=90 and SET BANANA_LIST=1.
 */
#define INCL_DOS
#define INCL_DOSERRORS
#define INCL_DOSDEVIOCTL
#define INCL_WIN
#include <os2.h>
#include <process.h>
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "bv_bright.h"

static FILE *logf;

static void say(const char *what, long a, long b)
{
    char t[16];
    ULONG ms = 0;

    DosQuerySysInfo(QSV_MS_COUNT, QSV_MS_COUNT, &ms, sizeof ms);
    sprintf(t, "%lu", ms / 1000UL);
    printf("%s s: %s %ld %ld\n", t, what, a, b);
    fflush(stdout);
    if (logf) { fprintf(logf, "%s s: %s %ld %ld\n", t, what, a, b); fflush(logf); }
}

static void size_of(const char *s, long *w, long *h)
{
    *w = atol(s);
    while (*s && *s != 'x' && *s != 'X') s++;
    *h = *s ? atol(s + 1) : 0;
}

static BV_Bright *bright_block(void)
{
    static PVOID mem;

    if (!mem && (DosGetNamedSharedMem(&mem, (PSZ)BV_BRIGHT_NAME, PAG_READ | PAG_WRITE) != 0 || !mem)) {
        mem = 0;
        return 0;
    }
    if (((BV_Bright *)mem)->magic != BV_BRIGHT_MAGIC) return 0;
    return (BV_Bright *)mem;
}

/* ask ResMan/2 for a size and wait until the desktop has it */
static int set_size(const char *resman, long w, long h)
{
    char a[16], b[16];
    int i, rc;

    if (WinQuerySysValue(HWND_DESKTOP, SV_CXSCREEN) == w && WinQuerySysValue(HWND_DESKTOP, SV_CYSCREEN) == h) return 1;
    sprintf(a, "%ld", w);
    sprintf(b, "%ld", h);
    say("resman size", w, h);
    {
        char args[160], fail[64];
        RESULTCODES res;
        ULONG arc;

        sprintf(args, "RESMAN.EXE%c/ksm-set %s %s 6%c", 0, a, b, 0);     /* the program name, then its arguments */
        args[strlen("RESMAN.EXE") + 1 + strlen(args + strlen("RESMAN.EXE") + 1) + 1] = 0;
        arc = DosExecPgm(fail, sizeof fail, EXEC_SYNC, (PSZ)args, 0, &res, (PSZ)resman);
        rc = arc ? -1 : (int)res.codeResult;
        errno = (int)arc;
    }
    if (rc != 0) {
        say("resman refused: 2 bad call, 3 consent not given, 4 a request is waiting, -1 not started; answer", rc, errno);
        return 0;
    }
    for (i = 0; i < 200; i++) {              /* up to 40 s */
        if (WinQuerySysValue(HWND_DESKTOP, SV_CXSCREEN) == w && WinQuerySysValue(HWND_DESKTOP, SV_CYSCREEN) == h) {
            DosSleep(1500);                  /* let the desktop settle */
            return 1;
        }
        DosSleep(200);
    }
    say("the size did not arrive", WinQuerySysValue(HWND_DESKTOP, SV_CXSCREEN), WinQuerySysValue(HWND_DESKTOP, SV_CYSCREEN));
    return 0;
}

/* tell the mouse driver the new size, as PM does at start (MOUSE$ 7/51 with a mode record, 7/5D, 7/6C with
   the rectangle); a live ResMan/2 switch does not, so touch and pen would keep scaling to the old size */
static void tell_mouse(long w, long h)
{
    HFILE hf;
    ULONG action, plen, dlen, rc51, rc5d, rc6c;
    USHORT mode[6], rect[4];

    if (DosOpen((PSZ)"MOUSE$", &hf, &action, 0, 0, OPEN_ACTION_OPEN_IF_EXISTS,
                OPEN_ACCESS_READWRITE | OPEN_SHARE_DENYNONE, NULL)) { say("MOUSE$ not opened", 0, 0); return; }
    mode[0] = 12;
    ((UCHAR *)mode)[2] = 2;
    ((UCHAR *)mode)[3] = 2;
    mode[2] = 80;
    mode[3] = 25;
    mode[4] = (USHORT)w;
    mode[5] = (USHORT)h;
    rect[0] = 0; rect[1] = 0; rect[2] = (USHORT)(w - 1); rect[3] = (USHORT)(h - 1);
    plen = sizeof mode; dlen = 0;
    rc51 = DosDevIOCtl(hf, 7, 0x51, mode, sizeof mode, &plen, NULL, 0, &dlen);
    plen = 0; dlen = 0;
    rc5d = DosDevIOCtl(hf, 7, 0x5D, NULL, 0, &plen, NULL, 0, &dlen);
    plen = 0; dlen = sizeof rect;
    rc6c = DosDevIOCtl(hf, 7, 0x6C, NULL, 0, &plen, rect, sizeof rect, &dlen);
    DosClose(hf);
    say("mouse range told, answers 51/5D/6C", (long)(rc51 | rc5d << 8), (long)rc6c);
}

/* tell the touch screen and pen driver (I2CTP.SYS 0.0.11 or later, device I2CTP$) how the picture is turned:
   n * 90 degrees = how far the tablet is turned clockwise (category 0xB6, function 0x10 + n, no packet).
   An older driver or none: the call is refused, nothing else happens. */
static void tell_touch(int n)
{
    HFILE hf;
    ULONG action, rc;

    if (DosOpen((PSZ)"I2CTP$", &hf, &action, 0, 0, OPEN_ACTION_OPEN_IF_EXISTS,
                OPEN_ACCESS_READWRITE | OPEN_SHARE_DENYNONE, NULL)) { say("I2CTP$ not opened", 0, 0); return; }
    rc = DosDevIOCtl(hf, 0xB6, 0x10 + n, NULL, 0, NULL, NULL, 0, NULL);
    DosClose(hf);
    say("touch turned (quarters), answer", n, (long)rc);
}

static int set_flip(int upsideDown)
{
    BV_Bright *b = bright_block();
    int i;

    for (i = 0; !b && i < 60; i++) {         /* at boot the driver may not have made its block yet: wait up to 30 s */
        DosSleep(500);
        b = bright_block();
    }
    if (!b) { say("the driver offers no turning", 0, 0); return 0; }
    if ((b->flipped != 0) == (upsideDown != 0)) return 1;
    say("half turn", upsideDown, 0);
    b->flip = upsideDown ? 3 : 2;
    for (i = 0; i < 60 && (b->flip || (b->flipped != 0) != (upsideDown != 0)); i++) DosSleep(32);
    return (b->flipped != 0) == (upsideDown != 0);
}

static HMODULE hmod;
static ULONG (_System *pOpen)(void);
static VOID (_System *pClose)(void);
static LONG (_System *pOrient)(void);
static PSZ (_System *pErr)(void);

/* load the sensor DLL and open the sensor (once; MIIXACC.DLL of I2CSEN 0.1.1 or later, with I2CSEN.SYS 0x0101) */
static int load_sensor(const char *dll)
{
    CHAR fail[64];

    if (DosLoadModule(fail, sizeof fail, (PSZ)dll, &hmod)) { say("cannot load the sensor DLL", 0, 0); printf("%s\n", dll); return 0; }
    if (DosQueryProcAddr(hmod, 0, (PSZ)"AccelOpen", (PFN *)&pOpen) || DosQueryProcAddr(hmod, 0, (PSZ)"AccelClose", (PFN *)&pClose) ||
        DosQueryProcAddr(hmod, 0, (PSZ)"AccelOrientation", (PFN *)&pOrient) ||
        DosQueryProcAddr(hmod, 0, (PSZ)"AccelLastError", (PFN *)&pErr)) {
        say("the sensor DLL lacks its functions", 0, 0);
        return 0;
    }
    if (pOpen()) { say("AccelOpen failed", 0, 0); printf("%s\n", pErr()); return 0; }
    return 1;
}

int main(int argc, char **argv)
{
    const char *dll = "C:\\MIIXACC\\MIIXACC.DLL", *resman = "C:\\RESMAN\\RESMAN.EXE";
    long bad = 0, lw = 1920, lh = 1200, pw = 1200, ph = 1920, r, last = -2, want = -2, same = 0;
    int watch = 0, swap = 0, i;

    for (i = 1; i < argc; i++) {
        if (!stricmp(argv[i], "/watch")) watch = 1;
        else if (!stricmp(argv[i], "/swap")) swap = 1;
        else if (!stricmp(argv[i], "/log") && i + 1 < argc) logf = fopen(argv[++i], "a");
        else if (!stricmp(argv[i], "/dll") && i + 1 < argc) dll = argv[++i];
        else if (!stricmp(argv[i], "/resman") && i + 1 < argc) resman = argv[++i];
        else if (!stricmp(argv[i], "/land") && i + 1 < argc) size_of(argv[++i], &lw, &lh);
        else if (!stricmp(argv[i], "/port") && i + 1 < argc) size_of(argv[++i], &pw, &ph);
        else { printf("use: bvauto [/watch] [/swap] [/log file] [/dll file] [/resman file] [/land WxH] [/port WxH]\n"); return 1; }
    }
    if (!load_sensor(dll)) return 1;
    say("bvauto started, watch", watch, swap);
    for (;;) {
        r = pOrient();
        if (r < 0) {                             /* an error: keep the last orientation; after a while try to open it again */
            if (++bad == 20) {
                say("the sensor gives errors, opening it again", r, 0);
                if (logf) { fprintf(logf, "%s\n", pErr()); fflush(logf); }
                pClose();
                DosSleep(1000);
                if (pOpen()) say("cannot open the sensor again", 0, 0);
                bad = 0;
            }
        } else {
            bad = 0;
            r /= 90;                             /* the DLL answers 0, 90, 180, 270 */
            if (r == last) same++; else { last = r; same = 1; }
            if (same == 4 && r != want) {        /* about a second of the same answer */
                say("tablet turned (quarters clockwise)", r, 0);
                want = r;
                if (!watch) {
                    int ok;
                    int portrait = (r == 1 || r == 3);
                    int down = portrait ? ((r == 3) != (swap != 0)) : (r == 2);
                    if (portrait) {
                        ok = set_size(resman, pw, ph);
                        if (ok) { tell_mouse(pw, ph); tell_touch(swap ? 4 - (int)r : (int)r); set_flip(down); }
                    } else {
                        ok = set_size(resman, lw, lh);
                        if (ok) { tell_mouse(lw, lh); tell_touch((int)r); set_flip(down); }
                    }
                    if (!ok) {                   /* ResMan was busy or the size did not arrive: try again in a few seconds */
                        say("will try again", 0, 0);
                        want = -2;
                        same = 0;
                        DosSleep(5000);
                    }
                }
            }
        }
        DosSleep(250);
    }
}
