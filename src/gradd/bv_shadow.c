/* SPDX-License-Identifier: BSD-3-Clause */
/* Copyright (c) 2026, Banana Video contributors */
/*
 * Shadow framebuffer: allocation and the copying thread. Ring 3 only; nothing here is on the
 * path that HWEntry takes at ring 0.
 *
 * The shadow comes from VHAllocMem (valid in all processes). The thread lives in the first client
 * process; if it stops beating (that process ended), the next INITPROC starts another one.
 */
#define INCL_DOSPROCESS
#define INCL_DOSMEMMGR
#define INCL_DOSFILEMGR
#define INCL_DOSMISC
#define INCL_DOSDEVICES
#define INCL_DOSDEVIOCTL
#include <os2.h>
#include "bv.h"
#include "bv_vman.h"
#include "bv_shadow.h"

#define MARGIN      0x10000UL
#define STALE_MS    3000UL
#define NOTE_MS     10000UL
#define NOTE_COUNT  30          /* statistics lines in BANANA_LOG: the first five minutes */
#define FAST_MS     12          /* plus the 4 ms a pass takes on the target: about 60 a second */
#define IDLE_MS     32          /* shortly after the last change: clocks and meters on a desktop
                                   change a few times a second and must not keep it fast */
#define IDLE_AFTER  50UL

#define MAXRECTS    32

static BV_U8 *shadow;           /* shared memory, same address everywhere */
static BV_U32 *ref;             /* what the screen holds; shared too */
static BV_U32 pending, rects[MAXRECTS][4];   /* announced direct drawing */
static BV_U32 lineDwords, lines;      /* of the picture ArcaOS draws */
static BV_U32 turn, screenDwords, room;
static BV_U32 interval;         /* ms; 0 = feature off */
static volatile BV_U32 beat, resend, hold, inSync;
static BV_U32 failed;

static ULONG ms_now(void)
{
    ULONG t = 0;
    DosQuerySysInfo(QSV_MS_COUNT, QSV_MS_COUNT, &t, sizeof t);
    return t;
}

/* one line in BANANA_LOG: text and up to three hex values */
void bv_note3(const char *what, BV_U32 a, BV_U32 b, BV_U32 c)
{
    PSZ name = 0;
    char buf[160];
    int n = 0, i, k;
    BV_U32 v[3];
    HFILE h;
    ULONG act, wr, pos;

    if (DosScanEnv("BANANA_LOG", &name) != 0 || !name || !*name) return;
    v[0] = a; v[1] = b; v[2] = c;
    while (*what && n < 100) buf[n++] = *what++;
    for (k = 0; k < 3; k++) {
        buf[n++] = ' ';
        for (i = 7; i >= 0; i--) buf[n++] = "0123456789ABCDEF"[(v[k] >> (i * 4)) & 15];
    }
    buf[n++] = '\r'; buf[n++] = '\n';
    if (DosOpen(name, &h, &act, 0, 0, 0x11, 0x4041, 0) != 0) return;
    DosSetFilePtr(h, 0, 2 /* FILE_END */, &pos);
    DosWrite(h, buf, (ULONG)n, &wr);
    DosClose(h);
}

static BV_U32 wanted(void)
{
    PSZ s = 0;
    BV_U32 v = 0;

    if (DosScanEnv("BANANA_SHADOW", &s) != 0 || !s) return 0;
    while (*s >= '0' && *s <= '9' && v < 1000) v = v * 10 + (*s++ - '0');
    if (v == 1) return 1;      /* automatic */
    return (v >= 5 && v <= 200) ? v : 0;
}

void bv_wait_ms(BV_U32 *timer, BV_U32 ms)
{
    ULONG wait = ms, len = sizeof wait, act;
    HFILE h = 0;

    if (*timer == 0) {                      /* first call: handle + 2, or 1 if there is none */
        if (DosOpen((PSZ)"TIMER0$", &h, &act, 0, 0, 0x01, 0x42, 0) == 0) *timer = (BV_U32)h + 2;
        else *timer = 1;
    }
    if (*timer > 1 && DosDevIOCtl((HFILE)(*timer - 2), 0x80, 5, &wait, sizeof wait, &len, 0, 0, 0) == 0)
        return;
    DosSleep(ms);
}

static void APIENTRY flush_thread(ULONG arg)
{
    BV_U32 *screen = (BV_U32 *)arg;
    BV_U32 seen = resend - 1;           /* first pass sends everything */
    BV_U32 passes = 0, busy = 0, kb = 0, notes = 0, sent;
    ULONG last = ms_now(), now, lastChange = ms_now();
    BV_U32 timer = 0;

    DosSetPriority(PRTYS_THREAD, PRTYC_FOREGROUNDSERVER, 0, 0);
    for (;;) {
        int full = (seen != resend);
        seen = resend;
        beat = ms_now();
        inSync = 1;
        if (hold) {                     /* the picture is being turned or resized: wait */
            inSync = 0;
            seen = resend - 1;
            sent = 0;
        } else {
            if (turn)
                sent = bv_shadow_sync_turned((const BV_U32 *)shadow, ref, screen, lineDwords, lines,
                                             screenDwords, turn, full);
            else
                sent = bv_shadow_sync((const BV_U32 *)shadow, ref, screen, lineDwords, lines, full);
            inSync = 0;
        }
        passes++;
        now = ms_now();
        if (sent) { busy++; kb += (sent + 1023) >> 10; lastChange = now; }
        if (notes < NOTE_COUNT && now - last >= NOTE_MS) {
            bv_note3("shadow passes busy KB", passes, busy, kb);
            passes = busy = kb = 0;
            last = now;
            notes++;
        }
        if (interval > 1) bv_wait_ms(&timer, interval);      /* a fixed interval was asked for */
        else bv_wait_ms(&timer, now - lastChange < IDLE_AFTER ? FAST_MS : IDLE_MS);
    }
}

/* Start a copying thread in the calling process. Returns 1 on success. */
static int start_thread(BV_U8 *vram)
{
    TID tid;

    beat = ms_now();
    return DosCreateThread(&tid, flush_thread, (ULONG)vram, 0, 16384) == 0;
}

BV_U8 *bv_shadow_attach(BV_U8 *vram, BV_U32 stride, BV_U32 width, BV_U32 height, BV_U32 rotation,
                        BV_U32 reserve)
{
    BV_U8 *mem;
    BV_U32 len, i;

    if (shadow) {
        if (ms_now() - beat > STALE_MS) {
            bv_note3("shadow thread restarted, beat now", beat, ms_now(), 0);
            start_thread(vram);
        }
        return shadow;
    }
    if (failed) return 0;
    interval = wanted();
    if (!interval || !vram || !stride || (stride & 3) || !height) return 0;

    len = stride * height;
    room = reserve > len ? reserve : len;
    mem = (BV_U8 *)bv_VHAllocMem(room + MARGIN);
    if (mem) ref = (BV_U32 *)bv_VHAllocMem(room);
    if (!mem || !ref) {
        if (mem) bv_VHFreeMem(mem);
        failed = 1;
        bv_note3("shadow: no memory, drawing directly; bytes", len, 0, 0);
        return 0;
    }
    turn = rotation;
    screenDwords = stride / 4;
    if (turn) {                  /* an upright picture: start black, the screen is sideways */
        for (i = 0; i < len / 4; i++) ((BV_U32 *)mem)[i] = 0;
        lineDwords = height;
        lines = width;
    } else {
        for (i = 0; i < len / 4; i++) ((BV_U32 *)mem)[i] = ((volatile BV_U32 *)vram)[i];
        lineDwords = stride / 4;
        lines = height;
    }
    shadow = mem;
    if (!start_thread(vram)) {
        shadow = 0;
        failed = 1;
        bv_VHFreeMem(mem);
        bv_VHFreeMem(ref);
        ref = 0;
        bv_note3("shadow: no thread, drawing directly", 0, 0, 0);
        return 0;
    }
    i = bv_VHLockMem(mem, room, 1);      /* the software renderer may touch it at interrupt time */
    bv_note3("shadow at, bytes, lock rc", (BV_U32)mem, len, i);
    return shadow;
}

void bv_shadow_size(BV_U32 stride, BV_U32 height)
{
    if (!shadow || turn || stride * height > room || (stride & 3)) return;
    if (stride / 4 == lineDwords && height == lines) return;
    lines = 0;                   /* the copying thread sees nothing while the numbers change */
    lineDwords = stride / 4;
    screenDwords = stride / 4;
    lines = height;
    resend++;
}

void bv_shadow_turn(BV_U32 rotation, BV_U32 width, BV_U32 height)
{
    BV_U32 i, tries;

    if (!shadow || !width || !height || width * height * 4 > room) return;
    hold = 1;                    /* the copying thread leaves the picture alone while it changes */
    for (tries = 0; inSync && tries < 50; tries++) DosSleep(1);
    for (i = 0; i < width * height; i++) ((volatile BV_U32 *)shadow)[i] = 0;
    lines = 0;
    turn = rotation;
    screenDwords = width;
    lineDwords = rotation ? height : width;
    lines = rotation ? width : height;
    resend++;
    hold = 0;
}

/* one rectangle of the screen now holds somebody else's pixels */
static void forget(const BV_U32 *r)
{
    /* RECTL: xLeft, yBottom, xRight, yTop, counted from the top left of the screen */
    long x0 = (long)r[0], x1 = (long)r[2], y0 = (long)r[3], y1 = (long)r[1], x, y, t;

    if (x0 > x1) { t = x0; x0 = x1; x1 = t; }
    if (y0 > y1) { t = y0; y0 = y1; y1 = t; }
    if (x0 < 0) x0 = 0;
    if (y0 < 0) y0 = 0;
    if (x1 > (long)lineDwords) x1 = (long)lineDwords;
    if (y1 > (long)lines) y1 = (long)lines;
    for (y = y0; y < y1; y++) {
        volatile BV_U32 *to = (volatile BV_U32 *)shadow + y * lineDwords;
        BV_U32 *seen = ref + y * lineDwords;
        for (x = x0; x < x1; x++) to[x] = BV_SHADOW_FOREIGN;   /* shadow first, see bv_sync.c */
        for (x = x0; x < x1; x++) seen[x] = BV_SHADOW_FOREIGN;
    }
}

void bv_shadow_direct(const void *pin)
{
    const BV_U32 *p = (const BV_U32 *)pin, *r;      /* length, flags, count, rectangles */
    BV_U32 i, k;

    if (!shadow || !ref) return;
    if (p[1] & 1) {                                  /* REQUEST_HW: acquire */
        pending = 0;
        r = (const BV_U32 *)p[3];
        if (!r) return;
        for (i = 0; i < p[2] && i < MAXRECTS; i++)
            for (k = 0; k < 4; k++) rects[i][k] = r[i * 4 + k];
        pending = i;
    } else {                                         /* release: the drawing is done */
        for (i = 0; i < pending; i++) forget(rects[i]);
        pending = 0;
    }
}

void bv_shadow_resend(void)
{
    resend++;
}
