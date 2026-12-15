/* SPDX-License-Identifier: BSD-3-Clause */
/* Copyright (c) 2026, OpenGRADD contributors */
/* Copyright (c) 2026, Banana Video contributors */
/*
 * Hardware-independent GRADD core: HWEntry dispatch, per-process bookkeeping,
 * mandatory commands, BV_SIMULATE policy (SPEC 5, 6, 7, 8).
 * A backend (see bv.h, chosen at INIT) supplies probe / modes / setmode.
 *
 * RING-0 RULES. VMAN calls a GRADD from ring 0 (interrupt-time pointer and drawing work),
 * in the context of any process, on a stack that is not flat (measured with the logging
 * filter, FINDINGS.md). So on every path that can be reached at ring 0:
 *   - no Dos* call and no other operating-system call;
 *   - no address of a stack variable is passed anywhere (a pointer to a local is used
 *     through DS, which is wrong when SS differs) - state lives in static data;
 *   - only code and data that INIT has pinned with VHLockMem (SPEC 10.1) are touched.
 * Commands that need the operating system (INIT, INITPROC, TERMPROC, SETMODE's start-up
 * note) are ring-3 only; at ring 0 INITPROC fails and TERMPROC does nothing.
 */
#define INCL_DOSFILEMGR
#define INCL_DOSMISC
#include <os2.h>
#include "bv.h"
#include "bv_vman.h"
#include "bv_shadow.h"
#ifdef BV_HWPTR
#include "bv_gen9.h"
#include "bv_hwptr.h"
#include "bv_scale.h"
static BV_U32 initPid, pointerStarted;
#endif
static BV_U32 rotation;           /* 0, 90 or 270: how the picture is turned now (BANANAHW only) */
static BV_U32 bootRotation;       /* SET BANANA_ROTATE: turned for the whole session */
static BV_U32 portraitDir;        /* SET BANANA_PORTRAIT=90|270: one more mode, the screen turned */
static BV_U32 pictureW, pictureH; /* not 0: the picture size in use (BANANAHW only) */
static BV_U32 sizes;              /* picture sizes on offer; 0: only the firmware's mode */
#define BV_SIZES 8
static BV_U32 sizeW[BV_SIZES], sizeH[BV_SIZES];
#ifdef BV_HWPTR
#endif

#define BV_MAXPROC 64
#define BV_MARGIN  0x10000UL     /* extra mapped bytes after the largest frame */

typedef struct {
    BV_U32 pid;          /* 0 = free slot */
    BV_U8 *ring3;        /* framebuffer as seen by this process */
    BV_U8 *ring0;
} BV_Proc;

static struct {
    BV_U32 inited;
    BV_U32 baseGid;
    BV_U32 classCount;
    BV_U32 mode;         /* current mode id, 0 = none */
    BV_U32 locked;       /* INIT pinned code and data (once) */
    BV_ENTRY_FN chained;
} g;

BV_U32 bv_core_pid(void);                 /* bv_proc.c */

static const BV_Backend *be;              /* chosen at INIT, ring 3 */
static BV_Proc procs[BV_MAXPROC];
static BV_U32 procVictim;
static const BV_ModeInfo *modeList;      /* set by be->modes(); static: no stack address */

/* Current privilege level: 0 = ring 0. */
extern BV_U32 bv_core_cs(void);
#pragma aux bv_core_cs = "mov eax,cs" value [eax] modify exact [eax];
#define AT_RING0() ((bv_core_cs() & 3) == 0)

/* ---- optional start-up note: SET BANANA_LOG=path (ring 3, INIT/INITPROC/SETMODE only) ---- */
static char nbuf[200];
static int  nlen;

static int n_begin(const char *what)
{
    if (AT_RING0()) return 0;
    nlen = 0;
    while (*what && nlen < 120) nbuf[nlen++] = *what++;
    return 1;
}

static void n_str(const char *s)
{
    while (*s && nlen < 190) nbuf[nlen++] = *s++;
}

static void n_hex(BV_U32 v)
{
    int i;
    for (i = 7; i >= 0 && nlen < 190; i--)
        nbuf[nlen++] = "0123456789ABCDEF"[(v >> (i * 4)) & 15];
}

static void n_end(void)
{
    PSZ name = 0;
    HFILE h;
    ULONG act = 0, wr = 0, pos = 0;

    nbuf[nlen++] = '\r';
    nbuf[nlen++] = '\n';
    if (DosScanEnv("BANANA_LOG", &name) != 0 || !name || !*name) return;
    if (DosOpen(name, &h, &act, 0, 0, 0x11, 0x4041, 0) != 0) return;   /* write-through */
    DosSetFilePtr(h, 0, 2 /* FILE_END */, &pos);
    DosWrite(h, nbuf, (ULONG)nlen, &wr);
    DosClose(h);
}

#ifdef BV_HWPTR
/* Ring 3. Turning needs the screen copy, and a screen without padding at the end of its lines. */
static BV_U32 wanted_turn(const char *name, const BV_ModeInfo *m)
{
    PSZ s = 0;
    BV_U32 v = 0;

    if (DosScanEnv("BANANA_SHADOW", &s) != 0 || !s || !*s || *s == '0') return 0;
    if (DosScanEnv((PSZ)name, &s) != 0 || !s) return 0;
    while (*s >= '0' && *s <= '9' && v < 1000) v = v * 10 + (*s++ - '0');
    if (m->bpp != 32 || m->bytesPerLine != m->width * 4) return 0;
    return (v == 90 || v == 270) ? v : 0;
}
#endif

/* the detected mode, with the picture size that will really be used */
static void screen_mode(BV_ModeInfo *m)
{
    if (!pictureW) return;
    m->width = pictureW;
    m->height = pictureH;
    m->bytesPerLine = pictureW * 4;
    m->apertureSize = m->totalVram = (pictureW * 4 * pictureH + 0xFFF) & ~0xFFFUL;
}

/* what ArcaOS is told about a mode */
static void upright(BV_ModeInfo *m)
{
    BV_U32 w;

    screen_mode(m);
    w = m->width;
    if (!bootRotation) return;
    m->width = m->height;
    m->height = w;
    m->bytesPerLine = m->width * 4;
}

/* ---- per-process slots ---- */
static BV_Proc *proc_find(BV_U32 pid, int create)
{
    int i, freeSlot = -1;
    for (i = 0; i < BV_MAXPROC; i++) {
        if (procs[i].pid == pid) return &procs[i];
        if (procs[i].pid == 0 && freeSlot < 0) freeSlot = i;
    }
    if (create && freeSlot < 0) {
        /* Table full: the system never sends TERMPROC for the processes that ended (ArcaMiix run 4:
           the 33rd INITPROC failed and the system hung). Recycle slots round-robin; an evicted
           process simply maps again if it calls INITPROC again. */
        freeSlot = (int)(procVictim++ % BV_MAXPROC);
    }
    if (create && freeSlot >= 0) {
        procs[freeSlot].pid = pid;
        procs[freeSlot].ring3 = procs[freeSlot].ring0 = 0;
        return &procs[freeSlot];
    }
    return 0;
}

/* Bytes of framebuffer to map: largest visible frame plus margin, capped. */
static BV_U32 map_length(const BV_ModeInfo *m, BV_U32 n)
{
    BV_U32 i, big = 0, len, cap = m[0].totalVram;

    for (i = 0; i < n; i++) {
        BV_U32 f = m[i].bytesPerLine * m[i].height;
        if (f > big) big = f;
    }
    if (sizes) {                         /* picture sizes of our own: the first is the largest */
        big = sizeW[0] * 4 * sizeH[0];
        cap = (big + 0xFFF) & ~0xFFFUL;
    }
    len = big + BV_MARGIN;
    if (cap && len > cap) len = cap;
#ifdef BV_HWPTR
    if (bv_gen9_mmio && !bv_gen9_surface && len < BV_CUR_MAP_BYTES) len = BV_CUR_MAP_BYTES;
#endif
    return len;
}

/* Pin this module's code and data once (SPEC 10.1). A failure is noted, not fatal: the
 * helper's result was seen to be odd in the real chain and the data lock "may fail". */
static void pin_image(void)
{
    BV_U32 cs, cl, ds, dl, rc1, rc2;

    if (g.locked) return;
    g.locked = 1;
    rc1 = bv_lock_image((const void *)bv_core_entry, 0, &cs, &cl);
    rc2 = bv_lock_image((const void *)&g, 1, &ds, &dl);
    if (n_begin("lock code=")) {
        n_hex(cs); n_str("+"); n_hex(cl); n_str(" rc="); n_hex(rc1);
        n_str(" data="); n_hex(ds); n_str("+"); n_hex(dl); n_str(" rc="); n_hex(rc2);
        n_end();
    }
}

static BV_U32 do_init(BV_U32 gid, void *pin, void *pout)
{
    BV_InitOut *o = (BV_InitOut *)pout;

    if (AT_RING0()) return BV_ERROR;          /* INIT needs the operating system */
    if (!o) return BV_ERR_BAD_PARAM;
    if (pin) g.chained = ((BV_InitIn *)pin)->chained;   /* primary: ignored */
    o->length = sizeof(BV_InitOut);
    o->classCount = 0;
    g.inited = 0;
    be = bv_select_backend();
    if (!be) {
        if (n_begin("INIT gid=")) { n_hex(gid); n_str(" no usable backend -> BV_ERROR"); n_end(); }
        return BV_ERROR;
    }
    g.baseGid = gid;
    g.classCount = 1;                 /* Base Function only */
    g.mode = 0;
    g.inited = 1;
#ifdef BV_HWPTR
    initPid = bv_core_pid();
#endif
    pin_image();
    o->classCount = g.classCount;
#ifdef BV_HWPTR
    rotation = bootRotation = portraitDir = 0;
    pictureW = pictureH = 0;
    sizes = 0;
    if (be->modes(&modeList)) {
        BV_ModeInfo real = modeList[0];
        PSZ turnWanted = 0;
        /* the screen copy is needed for rotation, and a chosen size excludes it */
        int turning = DosScanEnv("BANANA_ROTATE", &turnWanted) == 0 && turnWanted != 0;

        /* SET BANANA_LIST=1 offers several sizes to ArcaOS. Off by default: the Screen settings page
           of the test machine shows only the one in use, which then cannot be changed there. */
        PSZ listWanted = 0;
        int many = !turning && DosScanEnv("BANANA_LIST", &listWanted) == 0 && listWanted != 0;

        if (bv_gen9_mmio && !bv_gen9_surface)
            sizes = bv_scale_init((volatile BV_U32 *)bv_gen9_mmio, &modeList[0], many, !turning,
                                  sizeW, sizeH);
        if (sizes) {
            pictureW = sizeW[0];
            pictureH = sizeH[0];
        }
        screen_mode(&real);
        rotation = bootRotation = wanted_turn("BANANA_ROTATE", &real);
        /* a portrait mode next to the sizes: ArcaOS switches to it like to any other size */
        if (!rotation && many && sizes >= 1 && sizes < BV_SIZES)
            portraitDir = wanted_turn("BANANA_PORTRAIT", &real);
    }
    if (rotation && n_begin("rotation=")) { n_hex(rotation); n_end(); }
    if (portraitDir && n_begin("portrait mode, turn=")) { n_hex(portraitDir); n_end(); }
#endif
    if (n_begin("INIT gid=")) { n_hex(gid); n_str(" ok, classes=1"); n_end(); }
    if (be->modes(&modeList) && n_begin("backend ")) {
        n_str(be->name); n_str(" phys="); n_hex(modeList[0].vramPhys);
        n_str(" width="); n_hex(modeList[0].width); n_str(" height="); n_hex(modeList[0].height);
        n_str(" stride="); n_hex(modeList[0].bytesPerLine); n_end();
    }
    return BV_OK;
}

static BV_U32 do_initproc(void *pout)
{
    BV_InitProcOut *o = (BV_InitProcOut *)pout;
    BV_U32 n, rc;
    BV_Proc *p;
    BV_U8 *sh;
    BV_ModeInfo seen;               /* the mode as ArcaOS sees it, if smaller */

    if (AT_RING0()) return BV_ERROR;          /* needs process id and mapping: ring 3 only */
    if (!o) return BV_ERR_BAD_PARAM;
    n = be->modes(&modeList);
    if (n == 0) return BV_ERROR;
    p = proc_find(bv_core_pid(), 1);
    if (!p) return BV_ERR_NO_MEMORY;
    if (!p->ring3) {
        /* mappings are per process: map here, once per process */
        if (!bv_vman_load()) return BV_ERROR;
        rc = bv_VHMapVRAM(modeList[0].vramPhys, map_length(modeList, n), &p->ring3, &p->ring0);
        if (rc != 0 || !p->ring3) {
            p->ring3 = p->ring0 = 0;
            if (n_begin("INITPROC map failed rc=")) { n_hex(rc); n_end(); }
            return BV_ERROR;
        }
        if (n_begin("INITPROC pid=")) {
            n_hex(p->pid); n_str(" phys="); n_hex(modeList[0].vramPhys);
            n_str(" ring3="); n_hex((BV_U32)p->ring3); n_str(" ring0="); n_hex((BV_U32)p->ring0);
            n_end();
        }
        bv_trace_start();
    }
    seen = modeList[0];
    screen_mode(&seen);
#ifdef BV_HWPTR
    /* the register mapping was made by INIT: use it only in that same process */
    if (!pointerStarted && p->pid == initPid) bv_scale_show(1);
    if (!pointerStarted) bv_note3("hwptr: init pid, this pid, registers", initPid, p->pid, (BV_U32)bv_gen9_mmio);
    if (!pointerStarted && bv_gen9_mmio && !bv_gen9_surface && p->pid == initPid) {
        pointerStarted = 1;
        bv_hwptr_start((volatile BV_U32 *)bv_gen9_mmio, p->ring3, seen.width, seen.height, rotation);
    }
#endif
    o->length = sizeof(BV_InitProcOut);
    o->vramVirt = (BV_U32)p->ring3;
    sh = bv_shadow_attach(p->ring3, seen.bytesPerLine, seen.width, seen.height, rotation,
                          sizes ? sizeW[0] * 4 * sizeH[0] : 0);
    if (sh) o->vramVirt = (BV_U32)sh;          /* SET BANANA_SHADOW */
    else if (rotation) return BV_ERROR;        /* the real screen is not what was announced */
    return BV_OK;
}

static BV_U32 do_termproc(void)
{
    BV_Proc *p;

    if (AT_RING0()) return BV_OK;             /* nothing to release without the OS */
    p = proc_find(bv_core_pid(), 0);
    /* No unmap helper exists (SPEC 10.1); just forget the slot. */
    if (p) { p->pid = 0; p->ring3 = p->ring0 = 0; }
    return BV_OK;
}

static BV_U32 do_querycaps(BV_U32 gid, void *pout)
{
    static const char cls[] = BV_BASE_FUNCTION_NAME;
    BV_Caps *c = (BV_Caps *)pout;

    if (!c) return BV_ERR_BAD_PARAM;
    if (gid - g.baseGid >= g.classCount) return BV_ERROR;
    c->length = sizeof(BV_Caps);
    c->className = cls;
    c->flags = 0;                      /* no hardware acceleration advertised */
    return BV_OK;
}

static BV_U32 do_querymodes(void *pin, void *pout)
{
    BV_U32 n, sel, i;
    BV_ModeInfo *out;

    if (!pout) return BV_ERR_BAD_PARAM;
    /* The selector arrives as a POINTER to a ULONG (measured, FINDINGS.md T3). The spec's
     * defensive rule is kept: a real pointer is never 1 or 2. */
    if ((BV_U32)pin == BV_QM_COUNT || (BV_U32)pin == BV_QM_DATA)
        sel = (BV_U32)pin;
    else if (pin)
        sel = *(BV_U32 *)pin;
    else
        return BV_ERR_BAD_PARAM;

    n = be->modes(&modeList);
#ifdef BV_HWPTR
    if (n && sizes) {                /* our own list, made from the detected mode */
        BV_U32 total = sizes + (portraitDir ? 1 : 0);
        if (sel == BV_QM_COUNT) {
            *(BV_U32 *)pout = total;
            return BV_OK;
        }
        if (sel != BV_QM_DATA) return BV_ERR_BAD_PARAM;
        out = (BV_ModeInfo *)pout;
        for (i = 0; i < total; i++) {
            BV_U32 keepW = pictureW, keepH = pictureH, w;
            out[i] = modeList[0];
            out[i].length = sizeof(BV_ModeInfo);
            out[i].modeId = i + 1;
            out[i].refreshHz = 60;           /* the panel's own rate; the settings page may skip 0 */
            if (i < sizes) {
                pictureW = sizeW[i];
                pictureH = sizeH[i];
                upright(&out[i]);
            } else {                         /* the portrait mode: the largest size, turned */
                pictureW = sizeW[0];
                pictureH = sizeH[0];
                screen_mode(&out[i]);
                w = out[i].width;
                out[i].width = out[i].height;
                out[i].height = w;
                out[i].bytesPerLine = out[i].width * 4;
            }
            pictureW = keepW;
            pictureH = keepH;
        }
        return BV_OK;
    }
#endif
    if (sel == BV_QM_COUNT) {
        *(BV_U32 *)pout = n;
        return BV_OK;
    }
    if (sel == BV_QM_DATA) {
        out = (BV_ModeInfo *)pout;
        for (i = 0; i < n; i++) {
            out[i] = modeList[i];
            out[i].length = sizeof(BV_ModeInfo);
            upright(&out[i]);
        }
        return BV_OK;
    }
    return BV_ERR_BAD_PARAM;
}

static BV_U32 do_setmode(void *pin)
{
    BV_U32 n, id, i, rc;

    if (!pin) return BV_ERR_BAD_PARAM;
    id = *(BV_U32 *)pin;
    n = be->modes(&modeList);
#ifdef BV_HWPTR
    if (n && sizes) {
        BV_U32 turnTo = bootRotation;
        i = (id & 0x7FFFFFFFUL) - 1;           /* bit 31: "linear buffer" marker of callers */
        if (i >= sizes + (portraitDir ? 1 : 0)) return BV_ERR_BAD_PARAM;
        if (i < sizes) {
            pictureW = sizeW[i];
            pictureH = sizeH[i];
        } else {                               /* portrait: the whole screen, turned */
            pictureW = sizeW[0];
            pictureH = sizeH[0];
            turnTo = portraitDir;
        }
        g.mode = id;
        bv_scale_select(pictureW, pictureH);   /* the thread with the registers follows */
        if (!bootRotation && (rotation || turnTo)) {   /* into or out of portrait */
            rotation = turnTo;
            bv_hwptr_turn(turnTo, pictureW, pictureH);
            bv_shadow_turn(turnTo, pictureW, pictureH);
        } else {                               /* the plain size change, as tested with ResMan/2 */
            bv_shadow_size(pictureW * 4, pictureH);
            bv_hwptr_size(pictureW, pictureH);
        }
        bv_shadow_resend();
        bv_hwptr_event(BV_EVENT_FOREGROUND);
        if (n_begin("SETMODE id=")) { n_hex(id); n_str(" size="); n_hex((pictureW << 16) | pictureH); n_str(" turn="); n_hex(turnTo); n_end(); }
        return BV_OK;
    }
#endif
    for (i = 0; i < n; i++)
        if (modeList[i].modeId == id) {
            rc = be->setmode(id);
            if (rc == BV_OK) g.mode = id;
            bv_shadow_resend();
#ifdef BV_HWPTR
            bv_hwptr_event(BV_EVENT_FOREGROUND);
#endif
            if (n_begin("SETMODE id=")) { n_hex(id); n_str(" rc="); n_hex(rc); n_end(); }
            return rc;
        }
    return BV_ERR_BAD_PARAM;
}

static BV_U32 core_dispatch(BV_U32 gid, BV_U32 command, void *pin, void *pout)
{
    if (command >= BV_CMD_COUNT)
        return BV_UNSUPPORTED;                       /* SPEC 5 */

    if (command == BV_CMD_INIT)
        return do_init(gid, pin, pout);

    if (!g.inited || gid - g.baseGid >= g.classCount)
        return BV_ERROR;                             /* not a gid we were given */

    switch (command) {
    case BV_CMD_INITPROC:   return do_initproc(pout);
    case BV_CMD_TERM:       g.inited = 0; return BV_OK;
    case BV_CMD_TERMPROC:   return do_termproc();
    case BV_CMD_QUERYCAPS:  return do_querycaps(gid, pout);
    case BV_CMD_QUERYMODES: return do_querymodes(pin, pout);
    case BV_CMD_SETMODE:    return do_setmode(pin);
    case BV_CMD_PALETTE:
        if (be->palette && pin) return be->palette((BV_PaletteInfo *)pin);
        return BV_UNSUPPORTED;
    case BV_CMD_EVENT:      return BV_OK;            /* nothing to do (T5 open) */
    case BV_CMD_REQUESTHW:  return BV_OK;            /* normally answered by the fast path */

    case BV_CMD_BITBLT: case BV_CMD_LINE: case BV_CMD_MOVEPTR: case BV_CMD_SETPTR:
    case BV_CMD_SHOWPTR: case BV_CMD_BANK: case BV_CMD_TEXT: case BV_CMD_POLYGON:
        return BV_SIMULATE;                          /* software renderer draws */

    default:                /* VRAM, EXTENSION, USERCAPS */
        return BV_UNSUPPORTED;
    }
}

/* Entry point: records every call in bv_trace (plain stores only: no calls, no stack addresses). */
BV_U32 BV_API bv_core_entry(BV_U32 gid, BV_U32 command, void *pin, void *pout)
{
    BV_U32 i, rc;

    /* Stateless answers first. These commands (pointer moves, drawing) arrive from interrupt and
       arbitrary-process context at ring 0, where this DLL's data page may not be mapped: ArcaMiix
       runs 1 and 3 trapped (page fault, CR2 in our data object) on MOVEPTR. So no data (no trace,
       no gid check) is touched for them. Masks: SIMULATE for 8-12,17,18,20; UNSUPPORTED for 13,16,19; OK for REQUESTHW (14). */
#ifdef BV_HWPTR
    /* Hardware pointer build: claim MOVEPTR, SETPTR and SHOWPTR, so the software renderer draws
       no pointer. No data of this DLL is touched; pout is the caller's. */
    if (command >= BV_CMD_MOVEPTR && command <= BV_CMD_SHOWPTR) {
        if (command == BV_CMD_SETPTR) {
            if (pout) ((BV_U32 *)pout)[1] = 1;                    /* HWSETPTROUT: visible */
            if (!AT_RING0() && pin) bv_hwptr_shape(pin);         /* the picture */
        }
        return BV_OK;
    }
#endif
#ifdef BV_HWPTR
    /* Session switches: remember them, but only at ring 3 where our data is reachable. */
    if (command == BV_CMD_EVENT) {
        if (!AT_RING0() && pin) bv_hwptr_event(((BV_U32 *)pin)[1]);   /* HWEVENTIN.ulEvent */
        return BV_OK;
    }
#endif
#ifndef BV_NOFAST   /* BV_NOFAST: experiment build that touches its data on every call (see FINDINGS) */
    if (command < 21) {
        if ((0x161F00UL >> command) & 1) return BV_SIMULATE;
        if ((0x092000UL >> command) & 1) return BV_UNSUPPORTED;
        /* A program asks to write the screen itself (DIVE): there is no accelerator to hand
           over, so grant it. With UNSUPPORTED, DIVE blits drew nothing on the target. */
        if (command == BV_CMD_REQUESTHW) {
            /* direct drawing announced or finished; ring 0 is the software pointer: nothing to do */
            if (!AT_RING0() && pin) {
                /* turned screen: a program that names screen rectangles would draw sideways
                   garbage on the real screen, so refuse it (it then draws nothing) */
                if (rotation && (((BV_U32 *)pin)[1] & 1) && ((BV_U32 *)pin)[2]) return BV_UNSUPPORTED;
                bv_shadow_direct(pin);
            }
            return BV_OK;
        }
        if (command == BV_CMD_EVENT) return BV_OK;
    } else
        return BV_UNSUPPORTED;
#endif
    i = bv_trace.n++;
    if (command < 24) bv_trace.cnt[command]++;
    bv_trace.ent[i & 31] = (i << 8) | (command & 0xFF);
    bv_trace.rc[i & 31] = 0xFFFFFFFFUL;
    rc = core_dispatch(gid, command, pin, pout);
    bv_trace.rc[i & 31] = rc;
    return rc;
}
